#ifndef MUSE_LINK_H
#define MUSE_LINK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MUSE_STATUS_IDLE = 0,
    MUSE_STATUS_SIGNING_IN,
    MUSE_STATUS_CONNECTING,
    MUSE_STATUS_READY,
    MUSE_STATUS_THINKING,
    MUSE_STATUS_ERROR,
} muse_status_t;

// One entry of the chat list (GET /api/session/list). id is the session_id;
// the main chat has is_main = 1. Side chats are threads (is_thread on the wire).
#define MUSE_CHAT_ID_MAX 64
#define MUSE_MAX_CHATS 40
typedef struct {
    char id[MUSE_CHAT_ID_MAX];
    char title[96];
    int is_main;
    int unread;
    int pinned;
    int64_t updated_at_ms;
} muse_chat_info_t;

typedef struct {
    void (*on_status)(int status, const char *detail);
    void (*on_reply_delta)(const char *text);       // assistant text chunk
    void (*on_reply_done)(const char *full_text);   // one assistant message finished
    void (*on_log)(const char *line);               // diagnostic line
    void (*on_heard)(const char *text);             // voice-note transcript
    // Chat list answered: chats[0] is the main chat, then side chats.
    // ok == 0 when the request or its JSON failed.
    void (*on_chats)(const muse_chat_info_t *chats, int count, int ok);
    // History replay after switching chats (or right after connecting):
    // begin, one call per message, then end with the number of messages.
    void (*on_history_begin)(void);
    void (*on_history_msg)(int role, const char *text); // 0 user, 1 Muse
    void (*on_history_end)(int count);
    // The active chat changed (switch, new side chat, or fallback to main).
    void (*on_chat_changed)(const char *session_id, const char *title, int is_side);
    // Current Muse avatar still from the VM's Gadget API: JPEG bytes (256 px
    // square when the identity offers a jpeg rendition) and the identity's
    // updated_ms revision. Called only when the avatar changed.
    void (*on_avatar)(const uint8_t *jpeg, size_t len, int64_t updated_ms);
    void (*on_failure)(const char *reason);
    void (*on_revision)(const char *text, int from_last);
    void (*on_reply_audio)(const uint8_t *mp3, size_t size); // NULL on scoped audio failure
} muse_callbacks_t;

typedef struct {
    unsigned generation;
    int count;
    char label[4][96];
    char message[96], widget[96];
} muse_choices_t;
const muse_choices_t *muse_choices(void);
int muse_select(int index, char *label, size_t cap);

void muse_link_set_callbacks(const muse_callbacks_t *cbs);

// --- cookie storage (sdmc:/paises-muse/cookie.txt) ---
// hatch_sess values are long opaque tokens (observed ~920 chars, URL-encoded
// ":" included), so allow plenty of headroom everywhere a cookie is buffered.
#define MUSE_COOKIE_MAX 2048
// 1 available, 0 absent, -1 invalid device file.
int muse_has_credentials(void);
// Accept only a decrypted, locally confirmed transfer.
int muse_import(const char *json, int gadget, int persist);
int muse_cookie_valid(const char *cookie);
int muse_cookie_load(char *out, size_t cap);   // 1 found, 0 missing
int muse_cookie_save(const char *cookie);      // 0 ok, <0 error

// Web chain (blocking): GET /api/session + POST /api/hatch/token.
// Returns 0 ok; -1 auth rejected (401/403); -2 network/protocol error.
int muse_web_signin(const char *cookie, char *err, size_t err_cap);

// Advance one phase per frame until 0 (subscribing) or a negative error.
// Individual HTTPS, TCP, TLS and upgrade operations are synchronous.
#define MUSE_CONNECT_PENDING 1
// Gateway answered 502/503/504: the Muse VM is suspended. Wake it with
// muse_wake_vm() and retry muse_connect().
#define MUSE_CONNECT_ASLEEP (-3)
int muse_connect(char *err, size_t err_cap);
void muse_disconnect(void);
// Ask Muse to start the suspended VM reached by the last asleep connect:
//   device pairing -> POST https://api.muse.ai/vm/wake (Bearer access token)
//   web cookie     -> POST https://muse.ai/api/hatch/vm/wake (hatch_sess)
// retry_count counts wake requests in the current reconnect cycle (0 first).
// Returns 0 accepted (HTTP 200), -1 refused (4xx), -2 transport/other error.
int muse_wake_vm(int retry_count, char *err, size_t err_cap);
#define MUSE_AUTH_REJECTED (-10)
int muse_forget(void);
int muse_can_send(void);
int muse_busy(void);
void muse_forget_memory(void);


// Pump inbound traffic for up to timeout_ms.
// Returns 0 ok (including timeout), -1 connection lost.
int muse_poll(int timeout_ms);

// Send a chat message on /chat/stream. Returns 0 ok, -1 failure.
int muse_send_chat(const char *text);

// Send a voice note: mono 16-bit PCM recorded at MUSE_VOICE_RATE Hz.
// Posts the WAV as an audio/wav item on /chat/stream; the transcript and the
// reply arrive on the existing /chat/subscribe stream (on_heard / on_reply_*).
// Returns 0 ok, -1 failure.
#define MUSE_VOICE_RATE 16364
int muse_send_voice(const int16_t *pcm, size_t samples);

// Locally abandon the active turn (e.g. after a reply timeout).
void muse_cancel_turn(void);

// --- side chats -------------------------------------------------------------
// The Muse backend keeps "side chats" (threads) next to the main chat. Each
// has its own session_id: /chat/subscribe {"session_id"} follows it,
// /chat/history?session_id=... replays it, and /chat/stream {"session_id"}
// posts into it (a brand-new id creates a new side chat).

// Number of messages requested when a chat is opened.
#define MUSE_HISTORY_LIMIT 20

// Ask for the chat list (async: answered by on_chats).
int muse_list_chats(void);

// Switch the active chat and follow it. session_id NULL/"" selects the main
// chat. History is fetched once the subscription is accepted (on_history_*).
// Returns 0 if the subscribe request was sent, -1 otherwise.
int muse_switch_chat(const char *session_id, const char *title);

// Start a brand-new side chat: generates a session_id locally and clears the
// subscription; the first message sent creates it on the server and then
// subscribes to it. Returns 0 ok, -1 if not connected.
int muse_new_side_chat(void);

// Fetch recent history for the active chat (async: on_history_*).
int muse_fetch_history(int limit);

// Active chat info ("" / "Main chat" / is_side 0 for the main chat).
const char *muse_active_chat_id(void);
const char *muse_active_chat_title(void);
int muse_active_is_side(void);

// --- current Muse avatar (VM Gadget API, ServiceType::Gadget) ----------------
// GET /api/gadget/identity -> avatar.image URL -> GET ...avatar?...&size=256&format=jpeg.
// Async: a changed avatar is delivered through on_avatar. Returns 0 when the
// identity request was sent, -1 when not connected.
int muse_fetch_avatar(void);
// Tell the link which avatar revision is already on disk (0 = none), so a
// reconnect whose identity still reports the same updated_ms skips the image
// download.
void muse_avatar_set_revision(int64_t updated_ms);
// VM id resolved by the last web sign-in ("" before sign-in).
const char *muse_vm_id(void);

int muse_is_connected(void);

#ifdef __cplusplus
}
#endif

#endif
