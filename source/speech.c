// Muse MP3 playback and the original English reader share one DSP channel.
#include <3ds.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include "speech.h"

// The upstream synthesizer assumes allocation always succeeds. Use a bounded
// per-phrase arena and abandon only this phrase if the cap is exceeded.
#define ARENA (2u*1024*1024)
static uint8_t *arena;
static size_t used;
static jmp_buf oom;
static void *reserve_audio(size_t n)
{
    if (!n || n>ARENA-used) longjmp(oom,1);
    void *p=arena+used;
    used+=(n+7)&~(size_t)7;
    return p;
}
#define SPEECH_MALLOC(ctx,size) reserve_audio(size)
#define SPEECH_FREE(ctx,ptr) ((void)0)
#define SPEECH_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunknown-pragmas"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../third_party/speech/speech.h"
#pragma GCC diagnostic pop

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_SIMD
#define MINIMP3_ONLY_MP3
#include "../third_party/minimp3/minimp3.h"

#define AUDIO_CHANNEL 0
#define MP3_SLOTS 3
static mp3dec_t decoder;
static uint8_t *compressed;
static size_t compressed_size, byte_offset;
static ndspWaveBuf mp3_wave[MP3_SLOTS];
static float mp3_level[MP3_SLOTS];
static int mp3_rate, mp3_channels;
static unsigned volume = 75;

static ndspWaveBuf wave;
static int active;
static char words[6000];
static size_t cursor;

void speech_stop(void)
{
    if (active) {
        ndspChnWaveBufClear(0);
        ndspExit();
        active=0;
    }
    if (wave.data_vaddr) linearFree((void*)wave.data_vaddr);
    memset(&wave,0,sizeof wave);
    for (unsigned i = 0; i < MP3_SLOTS; i++)
        if (mp3_wave[i].data_vaddr) linearFree((void *)mp3_wave[i].data_vaddr);
    memset(mp3_wave, 0, sizeof mp3_wave);
    free(compressed);
    compressed = NULL;
    compressed_size = byte_offset = 0;
    mp3_rate = mp3_channels = 0;
    free(arena);
    arena=NULL;
    memset(words,0,sizeof words);
    cursor=0;
}

int speech_active(void) { return active; }

float speech_level(void)
{
    for (unsigned i = 0; i < MP3_SLOTS; i++)
        if (mp3_wave[i].status == NDSP_WBUF_PLAYING) return mp3_level[i];
    return 0.0f;
}

void speech_set_volume(unsigned percent)
{
    volume = percent <= 100 ? percent : 100;
    if (!active) return;
    float mix[12] = {0};
    mix[0] = mix[1] = (float)volume / 100.0f;
    ndspChnSetMix(AUDIO_CHANNEL, mix);
}

static int begin_audio(void)
{
    if (R_FAILED(ndspInit())) return -1;
    active = 1;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(AUDIO_CHANNEL);
    speech_set_volume(volume);
    return 0;
}

static int fill_mp3(unsigned i)
{
    ndspWaveBuf *out = &mp3_wave[i];
    int16_t *pcm = (int16_t *)out->data_vaddr;
    // Give the decoder up to 16 KiB for sync and bound work per UI frame.
    for (unsigned scanned = 0; scanned < 4 && byte_offset < compressed_size; scanned++) {
        size_t remaining = compressed_size - byte_offset;
        int offered = remaining > 16384 ? 16384 : (int)remaining;
        mp3dec_frame_info_t info = {0};
        int samples = mp3dec_decode_frame(&decoder, compressed + byte_offset, offered, pcm, &info);
        if (info.frame_bytes <= 0 || info.frame_bytes > offered) return -1;
        byte_offset += (size_t)info.frame_bytes;
        if (!samples) continue;
        if ((info.channels != 1 && info.channels != 2) || info.hz <= 0) return -1;
        if (!mp3_rate) {
            mp3_rate = info.hz;
            mp3_channels = info.channels;
            ndspChnSetRate(AUDIO_CHANNEL, mp3_rate);
            ndspChnSetFormat(AUDIO_CHANNEL, mp3_channels == 1 ?
                             NDSP_FORMAT_MONO_PCM16 : NDSP_FORMAT_STEREO_PCM16);
        }
        if (info.hz != mp3_rate || info.channels != mp3_channels) return -1;
        unsigned count = (unsigned)(samples * info.channels);
        unsigned peak = 0;
        for (unsigned j = 0; j < count; j++) {
            unsigned sample = (unsigned)abs(pcm[j]);
            if (sample > peak) peak = sample;
        }
        mp3_level[i] = (float)peak / 32768.0f;
        DSP_FlushDataCache(pcm, count * sizeof *pcm);
        memset(out, 0, sizeof *out);
        out->data_vaddr = pcm;
        out->nsamples = (uint32_t)samples;
        ndspChnWaveBufAdd(AUDIO_CHANNEL, out);
        return 1;
    }
    return 0;
}

static void pump_mp3(void)
{
    int pending = 0;
    for (unsigned i = 0; i < MP3_SLOTS; i++) {
        ndspWaveBuf *out = &mp3_wave[i];
        if (out->status == NDSP_WBUF_QUEUED || out->status == NDSP_WBUF_PLAYING) {
            pending = 1;
        } else if (byte_offset < compressed_size) {
            int filled = fill_mp3(i);
            if (filled < 0) byte_offset = compressed_size;
            if (filled > 0) pending = 1;
        }
    }
    if (!pending && byte_offset >= compressed_size) speech_stop();
}

int speech_play_mp3(const uint8_t *data, size_t len)
{
    speech_stop();
    if (!data || !len || len > 512 * 1024 || begin_audio() != 0) return -1;
    compressed = malloc(len);
    if (!compressed) { speech_stop(); return -1; }
    memcpy(compressed, data, len);
    compressed_size = len;
    mp3dec_init(&decoder);
    for (unsigned i = 0; i < MP3_SLOTS; i++) {
        mp3_wave[i].data_vaddr = linearAlloc(MINIMP3_MAX_SAMPLES_PER_FRAME * sizeof(int16_t));
        if (!mp3_wave[i].data_vaddr) { speech_stop(); return -1; }
    }
    pump_mp3();
    return active ? 0 : -1;
}

void speech_pump(void)
{
    if (compressed) { pump_mp3(); return; }
    if (!active || (wave.data_vaddr && wave.status!=NDSP_WBUF_DONE)) return;
    if (wave.data_vaddr) linearFree((void*)wave.data_vaddr);
    memset(&wave,0,sizeof wave);
    while (words[cursor]==' ') cursor++;
    if (!words[cursor]) { speech_stop(); return; }
    char phrase[52]={0};
    size_t n=0;
    while (n<sizeof phrase-1 && words[cursor+n]) n++;
    if (words[cursor+n]) {
        size_t split=n;
        while (split && words[cursor+split]!=' ') split--;
        if (split) n=split;
    }
    memcpy(phrase,words+cursor,n);
    cursor+=n;
    used=0;
    if (setjmp(oom)) { speech_stop(); return; }
    int frames=0;
    short *pcm=speech_gen(&frames,phrase,NULL);
    if (!pcm || frames<=0) { speech_stop(); return; }
    size_t bytes=(size_t)frames*4;
    void *dst=linearAlloc(bytes);
    if (!dst) { speech_stop(); return; }
    memcpy(dst,pcm,bytes);
    DSP_FlushDataCache(dst,bytes);
    wave.data_vaddr=dst;
    wave.nsamples=frames;
    ndspChnWaveBufAdd(0,&wave);
}

int speech_toggle(const char *text)
{
    if (active) { speech_stop(); return 0; }
    if (!text || !*text || begin_audio() != 0) return -1;
    arena=malloc(ARENA);
    if (!arena) { speech_stop(); return -1; }
    for (size_t i=0;text[i] && i<sizeof words-1;i++) {
        unsigned char c=text[i];
        words[i]=(c<128 && (isalpha(c) || strchr(".,!?'",c))) ? c : ' ';
    }
    ndspChnSetRate(0,44100);
    ndspChnSetFormat(0,NDSP_FORMAT_STEREO_PCM16);
    speech_pump();
    return active?1:-1;
}
