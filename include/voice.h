#ifndef MUSE_VOICE_H
#define MUSE_VOICE_H

#include <stddef.h>
#include <stdint.h>

// Push-to-talk microphone capture for the 3DS.
//
// The 3DS microphone is sampled at its 16 kHz setting (16364.479 Hz in
// hardware) as 16-bit mono PCM, the format Muse expects in a voice note.
// Hold L or R to record; on release the take is trimmed and handed back as
// raw PCM for muse_send_voice().
#define VOICE_RATE 16364
#define VOICE_MAX_SECS 30
#define VOICE_MIN_MS 300

// 0 ok, -1 microphone unavailable.
int voice_init(void);
void voice_shutdown(void);

// Begin a new take (stops any previous one). 0 ok, -1 failed.
int voice_record_start(void);

// Drain newly captured samples into the take. level gets a 0..1 smoothed
// level for the UI, ms the captured duration. Returns 1 while under the
// maximum length, 0 once VOICE_MAX_SECS is reached.
int voice_record_pump(float *level, unsigned *ms);

// Stop and finalize. Returns the PCM take (valid until the next start) and
// its sample count, or NULL / 0 when the press was too short to be speech.
const int16_t *voice_record_stop(size_t *samples);

#endif
