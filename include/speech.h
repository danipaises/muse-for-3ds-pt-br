#pragma once
#include <stddef.h>
#include <stdint.h>
int speech_toggle(const char *text);
int speech_play_mp3(const uint8_t *data, size_t len);
int speech_active(void);
float speech_level(void);
void speech_set_volume(unsigned volume);
void speech_stop(void);
void speech_pump(void);
