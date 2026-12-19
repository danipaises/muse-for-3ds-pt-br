#ifndef MUSE_UI_H
#define MUSE_UI_H

#include "muse_link.h"
#include "setup.h"
#include <stddef.h>
#include <stdint.h>

enum { UI_MASCOT_ACCOUNT, UI_MASCOT_SD, UI_MASCOT_DEFAULT, UI_MASCOT_CARTOLA, UI_MASCOT_COUNT };
enum { UI_CONVERSATION, UI_CHARM, UI_CONTINUOUS, UI_MODE_COUNT };
enum {
    UI_SETTING_MODE, UI_SETTING_LANGUAGE, UI_SETTING_VOLUME, UI_SETTING_CAPTIONS,
    UI_SETTING_AVATAR, UI_SETTING_NAME, UI_SETTING_BACKGROUND, UI_SETTING_TALK,
    UI_SETTING_SYNC, UI_SETTING_LOGOUT, UI_SETTING_COUNT
};

typedef struct {
    int status;             // muse_status_t
    char detail[96];
    int connected;
    int signin_active;
    int have_cookie;
    char error[200];
    char last_log[96];
    setup_view setup;
    int recording;          // 1 while L/R is held and the mic is sampling
    float record_level;     // 0..1 recent mic level (for the meter)
    unsigned record_ms;     // how long the current recording has run
    int mode, english, settings, setting_row, volume, captions;
    int mascot, background, talk_keys, continuous;
    int speaking, loading_audio, confirm_logout;
    float speech_level;
    char assistant[48];
    int autorotate;         // 1 when the motion sensor drives the rotation
    int battery_level;      // PTMU charge bars 0..5, -1 when unknown (hidden)
    int battery_charging;   // 1 while the charger is plugged in
} ui_state_t;

const char *ui_text(const char *english);
int ui_setup_tap(const setup_view *view,int px,int py);
void ui_forget(void);
void ui_revision(const char *text,int from_last);
void ui_choices(const muse_choices_t *choices);
int ui_take_choice(void);
int ui_take_speech(void);
const char *ui_reader_text(void);
int ui_reader_open(void);
int ui_choice_current(const muse_choices_t *q);
int ui_init(void);
void ui_shutdown(void);

// Draw both screens for the current state. now_ms drives animations.
void ui_draw(const ui_state_t *st, unsigned now_ms);

// Chat history owned by the UI.
void ui_history_push(int role, const char *text); // role 0 = user, 1 = Muse
// Replace the text of the newest bubble if its role matches (used when a
// voice note's transcript replaces the "Voice note" placeholder), else push.
void ui_history_update_last(int role, const char *text);
void ui_stream_begin(void);
void ui_stream_append(const char *text);
void ui_stream_reset(void);
void ui_history_clear(void);

// Returns 1 if the key was consumed (chat scrolling). Up/down scroll the chat
// (D-pad, Circle Pad or C-Stick; holding repeats) and right jumps back to the
// newest message.
int ui_handle_input(unsigned keys_down, unsigned keys_held, unsigned now_ms);

// Touch-screen input on the bottom screen, in physical screen pixels
// (px 0..319, py 0..239); down/held/up mirror the KEY_TOUCH edges. Dragging
// scrolls the chat; tapping the "Newest" chip jumps back to the latest message;
// tapping the input pill ("A Message") queues a compose request (see
// ui_take_input_tap).
void ui_handle_touch(int down, int held, int up, int px, int py);

// Returns 1 once after the player taps the input pill on the touch screen, so
// the caller can open the composer just like pressing A. The flag is cleared
// by the call.
int ui_take_input_tap(void);
int ui_take_setting_tap(void);
int ui_take_settings_tap(void);

// Returns 1 once after the player taps the "B chats" chip on the input bar, so
// the caller can open the chat picker just like pressing B. Cleared by the call.
int ui_take_chats_tap(void);

// 1 while a finger is held on the "L/R talk" chip of the input bar, so the
// caller can run push-to-talk like holding L or R (send on release).
int ui_touch_talk_held(void);

// Screen rotation for holding the console sideways (L/R under the thumbs):
// 0 = upright, 1 = rotated 90 deg clockwise (console turned clockwise, top
// screen on the right), 2 = rotated 90 deg counter-clockwise. Both screens
// turn together. ui_cycle_rotation() steps 0 -> 1 -> 2 -> 0 and remembers
// the choice in sdmc:/paises-muse/rotation.txt.
void ui_set_rotation(int rot);
int ui_get_rotation(void);
void ui_cycle_rotation(void);

// Transient snackbar above the input bar (e.g. "Auto-rotate on  •  ZL toggles").
// Visible for a couple of seconds from now_ms, then fades out.
void ui_toast(const char *text, unsigned now_ms);

// --- current Muse avatar image ----------------------------------------------
// RGBA pixels (top-down rows, straight alpha). When set, the picture replaces
// the procedural Jolly mascot on the home/empty states and its head crop
// replaces the round header badge. ui_clear_avatar() restores Jolly.
void ui_set_avatar(const uint8_t *rgba, int w, int h);
void ui_clear_avatar(void);
int ui_has_avatar(void);

// --- side chats / chat picker ------------------------------------------------
#define UI_MAX_CHATS 48
typedef struct {
    char id[64];
    char title[96];
    int is_main;
    int is_new;      // "New side chat" action row (id empty)
    int unread;
    int pinned;
    int is_current;
} ui_chat_item_t;

// Active chat: shown on the top screen (SIDE CHAT + title) and as a floating
// chip on the chat. is_new = 1 for a fresh side chat with no messages yet.
void ui_chat_set_active(const char *id, const char *title, int is_side, int is_new);
// History replay in progress for the active chat.
void ui_chat_set_loading(int loading);

// Replace the chat list shown by the picker (main.c supplies the "New side
// chat" and "Main chat" rows, then the side chats). loading = request in
// flight, ok = last request succeeded.
void ui_chats_set(const ui_chat_item_t *items, int count, int loading, int ok);

// Bottom-screen chat picker sheet.
void ui_chat_picker_open(void);
void ui_chat_picker_close(void);
int ui_chat_picker_is_open(void);
// Keys while the picker is open: up/down navigate (hold repeats), A chooses,
// B closes. Returns 1 if the key was consumed.
int ui_chat_picker_input(unsigned keys_down, unsigned keys_held, unsigned now_ms);
// 1 when a chat was chosen (A or tapping a row); fills *out and clears it.
int ui_chat_picker_take(ui_chat_item_t *out);

#endif
