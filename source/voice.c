// voice.c - push-to-talk microphone capture for the 3DS.
//
// mic:u streams 16-bit mono PCM into a 0x1000-aligned shared ring buffer.
// While L or R is held the ring is drained into a take buffer (up to
// VOICE_MAX_SECS); on release the take is trimmed and handed back as raw PCM
// for the Muse voice-note upload.

#include <stdio.h>
#include <string.h>
#include <math.h>

#include <3ds.h>

#include "voice.h"

#define MIC_RING_BYTES 0x90000u // 589,824 bytes = ~18 s at 16364 Hz PCM16
#define TAKE_BYTES ((u32)(VOICE_RATE * VOICE_MAX_SECS * 2 + 4096))
#define TAIL_TRIM_SAMPLES ((size_t)(VOICE_RATE * 80 / 1000)) // release click
#define MIN_SAMPLES ((size_t)(VOICE_RATE * VOICE_MIN_MS / 1000))
#define MAX_SAMPLES ((size_t)(VOICE_RATE * VOICE_MAX_SECS))

// Static buffers: micInit wants a 0x1000-aligned block for the shared-memory
// ring, and a fixed take buffer means recording never depends on the heap
// (the two buffers use ~1.5 MiB of .bss, negligible next to the app's budget).
static u8 s_ring[MIC_RING_BYTES] __attribute__((aligned(0x1000)));
static u8 s_take[TAKE_BYTES] __attribute__((aligned(16)));
static u32 s_ring_size; // micGetSampleDataSize() (ring minus the offset word)
static u32 s_take_len;  // bytes captured this take
static u32 s_read_pos;
static int s_inited;
static float s_level;

int voice_init(void)
{
    if (s_inited)
        return 0;
    memset(s_ring, 0, MIC_RING_BYTES);
    if (R_FAILED(micInit(s_ring, MIC_RING_BYTES)))
        return -1;
    s_ring_size = micGetSampleDataSize();
    if (s_ring_size == 0 || s_ring_size > MIC_RING_BYTES - 4)
        s_ring_size = MIC_RING_BYTES - 4;
    s_inited = 1;
    return 0;
}

void voice_shutdown(void)
{
    if (!s_inited)
        return;
    MICU_StopSampling();
    micExit();
    s_inited = 0;
}

int voice_record_start(void)
{
    if (!s_inited)
        return -1;
    MICU_StopSampling();
    s_take_len = 0;
    s_read_pos = 0;
    s_level = 0.0f;
    // micGetLastSampleOffset() reads the u32 just past the sample data; clear
    // it so a stale offset from the previous take can't be read as new audio.
    *(volatile u32 *)(s_ring + s_ring_size) = 0;
    if (R_FAILED(MICU_StartSampling(MICU_ENCODING_PCM16_SIGNED, MICU_SAMPLE_RATE_16360, 0,
                                    s_ring_size, true)))
        return -1;
    return 0;
}

// Copy everything written to the ring since the last call into the take and
// fold the new samples into the smoothed level.
static void drain(void)
{
    u32 last = micGetLastSampleOffset();
    if (last > s_ring_size)
        last = s_ring_size;
    if (last == s_read_pos)
        return;

    double sumsq = 0.0;
    u32 nsamp = 0;
    u32 guard = s_ring_size; // never loop more than one full ring
    while (s_read_pos != last && s_take_len < TAKE_BYTES && guard > 0) {
        u32 span = (last > s_read_pos) ? (last - s_read_pos) : (s_ring_size - s_read_pos);
        if (span > guard)
            span = guard;
        if (span > TAKE_BYTES - s_take_len)
            span = TAKE_BYTES - s_take_len;
        const u8 *src = s_ring + s_read_pos;
        memcpy(s_take + s_take_len, src, span);
        u32 n = span / 2;
        for (u32 i = 0; i < n; i++) {
            int16_t v = (int16_t)((u16)src[i * 2] | ((u16)src[i * 2 + 1] << 8));
            sumsq += (double)v * (double)v;
        }
        nsamp += n;
        s_take_len += span;
        s_read_pos += span;
        if (s_read_pos >= s_ring_size)
            s_read_pos = 0;
        guard -= span;
    }
    if (nsamp > 0) {
        float rms = (float)sqrt(sumsq / (double)nsamp) / 32768.0f;
        float target = rms * 6.0f; // speech rms ~0.02..0.15 -> 0.12..0.9
        if (target > 1.0f)
            target = 1.0f;
        // fast attack, slower release so the bars stay lively
        if (target > s_level)
            s_level = s_level * 0.4f + target * 0.6f;
        else
            s_level = s_level * 0.8f + target * 0.2f;
    }
}

int voice_record_pump(float *level, unsigned *ms)
{
    if (!s_inited)
        return 0;
    drain();
    size_t samples = s_take_len / 2;
    if (level)
        *level = s_level;
    if (ms)
        *ms = (unsigned)(((unsigned long long)samples * 1000ull) / (unsigned long long)VOICE_RATE);
    return samples < MAX_SAMPLES ? 1 : 0;
}

const int16_t *voice_record_stop(size_t *samples_out)
{
    if (samples_out)
        *samples_out = 0;
    if (!s_inited)
        return NULL;
    drain();
    MICU_StopSampling();
    size_t samples = s_take_len / 2;
    if (samples > MAX_SAMPLES)
        samples = MAX_SAMPLES;
    s_level = 0.0f;
    if (samples < MIN_SAMPLES)
        return NULL; // a tap, not speech
    // People let go on their last syllable and the shoulder button clicks;
    // trim the tail so the note doesn't end on a thump.
    if (samples > MIN_SAMPLES + TAIL_TRIM_SAMPLES)
        samples -= TAIL_TRIM_SAMPLES;
    if (samples_out)
        *samples_out = samples;
    return (const int16_t *)s_take;
}
