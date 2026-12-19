// ui.c - citro2d interface for Muse for 3DS.
//
// Top screen: branded header + status pill; either the SD sign-in card or
// Jolly (Muse's mascot) with connection state.
// Bottom screen: chat bubbles with word-wrapped text, streaming reply,
// typing indicator and an input bar.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <3ds.h>
#include <citro2d.h>

#include "ui.h"
#include "ui_atlas.h"
#include "ui_logo.h"
#include "qrcode.h"
#include "muse_link.h"
#ifdef __3DS__
#include "cartola_atlas_bin.h"
#endif


// Landscape (upright) canvas sizes, and the portrait canvas used when the
// screens are rotated: the UI is then laid out 240 wide and turned onto the
// physical screen with the citro2d view matrix, so 240x400 / 240x320 maps
// 1:1 onto the 400x240 / 320x240 screens (no scaling, pixels stay crisp).
#define TOP_W 400
#define TOP_H 240
#define BOT_W 320
#define BOT_H 240
#define PORT_W 240
#define PORT_TOP_H 400
#define PORT_BOT_H 320

// Screen rotation. ROT_CW: the player turns the console 90 degrees clockwise
// (the top screen ends up on the right, held like a book) so the UI turns the
// other way on the device's own screen and reads upright to them. ROT_CCW is
// the mirror case (console turned counter-clockwise, top screen on the left).
enum { ROT_NONE = 0, ROT_CW = 1, ROT_CCW = 2 };
static int s_rot = ROT_NONE;
static const char *ROT_FILE = "sdmc:/paises-muse/rotation.txt";

static int ui_portrait(void) { return s_rot != ROT_NONE; }
static float top_w(void) { return ui_portrait() ? (float)PORT_W : (float)TOP_W; }
static float top_h(void) { return ui_portrait() ? (float)PORT_TOP_H : (float)TOP_H; }
static float bot_w(void) { return ui_portrait() ? (float)PORT_W : (float)BOT_W; }
static float bot_h(void) { return ui_portrait() ? (float)PORT_BOT_H : (float)BOT_H; }
static float chat_view_h(void) { return bot_h() - 36.0f; }

enum { F_SMALL = 0, F_BODY = 1, F_BOLD = 2, F_HEAD = 3, F_TITLE = 4 };

// Palette: light theme sampled from the Muse app (Muse_FieldTrip.mp4):
//   background #FAFAFA, Muse bubbles #EAEAEC, user bubbles #CEE7FD,
//   white pill cards/inputs #FFFFFF with soft shadows, primary text #0E0F11,
//   placeholder/secondary grays #88898B / #6B6E73.
// Brand blues stay on the exact muse.ai tokens:
//   --hatch-accent #4B93FF, hover #82B4FF, --blue-650 #0064D4,
//   accent gradient #7CC9FF -> #08F, official logo blue #0082FB.
#define COL_BG_TOP C2D_Color32(0xFF, 0xFF, 0xFF, 255)     // top of screen gradient
#define COL_BG_TOP2 C2D_Color32(0xF7, 0xF7, 0xF8, 255)    // bottom of screen gradient
#define COL_BG_BOT C2D_Color32(0xFA, 0xFA, 0xFA, 255)     // #FAFAFA app background
#define COL_SURFACE C2D_Color32(0xFF, 0xFF, 0xFF, 255)    // white pills / cards
#define COL_SURFACE2 C2D_Color32(0xF0, 0xF0, 0xF2, 255)   // neutral chip / badge
#define COL_ACCENT C2D_Color32(0x4B, 0x93, 0xFF, 255)     // #4B93FF hatch accent
#define COL_ACCENT2 C2D_Color32(0x82, 0xB4, 0xFF, 255)    // #82B4FF hatch accent hover
#define COL_ACCENT_DEEP C2D_Color32(0x00, 0x64, 0xD4, 255) // #0064D4 blue-650
#define COL_ACCENT_BRIGHT C2D_Color32(0x7C, 0xC9, 0xFF, 255) // #7CC9FF gradient start
#define COL_ACCENT_END C2D_Color32(0x00, 0x88, 0xFF, 255) // #0088FF gradient end / working
#define COL_LOGO C2D_Color32(0x00, 0x82, 0xFB, 255)       // #0082FB official logo gradient start
#define COL_TEXT C2D_Color32(0x0E, 0x0F, 0x11, 255)       // #0E0F11 primary text
#define COL_DIM C2D_Color32(0x6B, 0x6E, 0x73, 255)        // secondary text
#define COL_DIM2 C2D_Color32(0x88, 0x89, 0x8B, 255)       // #88898B placeholder text
#define COL_GREEN C2D_Color32(0x27, 0xB9, 0x34, 255)      // #27B934 green-450
#define COL_AMBER C2D_Color32(0xF3, 0xB6, 0x28, 255)      // #F3B628 yellow-500
#define COL_RED C2D_Color32(0xFF, 0x69, 0x72, 255)        // #FF6972 red-400 (dot)
#define COL_ERROR C2D_Color32(0xD2, 0x2F, 0x3C, 255)      // readable red for error text
#define COL_LINE C2D_Color32(0xE4, 0xE4, 0xE7, 255)       // hairline
#define COL_WHITE C2D_Color32(0xFF, 0xFF, 0xFF, 255)
#define COL_INK C2D_Color32(0x0E, 0x0F, 0x11, 255)        // QR ink
#define COL_BUBBLE C2D_Color32(0xEA, 0xEA, 0xEC, 255)     // #EAEAEC Muse bubble
#define COL_USER C2D_Color32(0xCE, 0xE7, 0xFD, 255)       // #CEE7FD user bubble
#define COL_SHADOW C2D_Color32(0x00, 0x00, 0x00, 255)     // always use with col_a()

static C3D_Tex s_tex;
static Tex3DS_SubTexture s_sub[UI_GLYPH_COUNT];
static C3D_Tex s_logo_tex;
static Tex3DS_SubTexture s_logo_sub;
static C2D_Image s_logo_img;

// Current Muse avatar (decoded from the VM Gadget API JPEG) and its round
// header badge (head crop with a circular alpha mask).
#define AVATAR_TEX_SIZE 256
#define AVATAR_BADGE_SIZE 64
static C3D_Tex s_avatar_tex;
static Tex3DS_SubTexture s_avatar_sub;
static C2D_Image s_avatar_img;
static int s_avatar_on;
static C3D_Tex s_avatar_badge_tex;
static Tex3DS_SubTexture s_avatar_badge_sub;
static C2D_Image s_avatar_badge_img;
static int s_avatar_badge_on;
static C3D_RenderTarget *s_top;
static C3D_RenderTarget *s_bottom;

// ---------------------------------------------------------------------------
// history
// ---------------------------------------------------------------------------

#define MAX_HIST 60
#define HIST_TEXT 6000

static char s_hist[MAX_HIST][HIST_TEXT];
static int s_hist_role[MAX_HIST];
static int s_hist_n;
static char s_stream[HIST_TEXT];
static size_t s_stream_len;
static int s_stream_on;
static int s_stream_waiting; // thinking, no text yet

typedef struct {
    uint16_t offset[HIST_TEXT+1];
    int count, width;
    float widest;
} line_index;
static line_index cached[MAX_HIST+1], book;
static char reading[HIST_TEXT];
static int anchor, speak, unread, touch_row=-1, moved;
static float hit_top[MAX_HIST], hit_left[MAX_HIST], hit_right[MAX_HIST];
static muse_choices_t choices;
static int selected=-1, pending=-1;
static unsigned choice_generation;
static int choice_height;

static void copy_text(char *out,const char *text)
{
    if (strlen(text)<HIST_TEXT) { strcpy(out,text); return; }
    const char tail[]=" ... [truncated]";
    size_t len=HIST_TEXT-sizeof tail;
    while (((unsigned char)text[len]&192)==128) len--;
    memcpy(out,text,len);
    strcpy(out+len,tail);
}

int ui_take_speech(void) { int v=speak; speak=0; return v; }
int ui_reader_open(void) { return reading[0]!=0; }
const char *ui_reader_text(void) { return reading; }

static int s_ver = 1;
static int s_layout_ver = 0;
static float s_msg_h[MAX_HIST];
static float s_stream_h;
static float s_rec_h;
static float s_total_h;
static float s_scroll_up = 0;
static float s_scroll_max = 0;

// Live push-to-talk recording indicator (mirrored from ui_state_t in ui_draw).
static int s_rec_on;
static float s_rec_level;
static unsigned s_rec_ms;

// Transient snackbar (auto-rotate toggle feedback).
#define TOAST_MS 2400u
static char s_toast[64];
static unsigned s_toast_until;

// ---------------------------------------------------------------------------
// side chats / chat picker
// ---------------------------------------------------------------------------

#define PICK_HEADER_H 34.0f
#define PICK_FOOTER_H 20.0f
#define PICK_ROW_H 32.0f
#define PICK_ROW_GAP 4.0f
#define PICK_PITCH (PICK_ROW_H + PICK_ROW_GAP)
#define PICK_PADX 10.0f
#define PICK_TOP_PAD 2.0f

// Active chat (mirrors the link layer's state; shown in the header and chip).
static char s_chat_id[MUSE_CHAT_ID_MAX];
static int s_english = 1;
static int s_mode, s_settings, s_settings_tap, s_stop_voice;
static int s_mascot, s_was_speaking;
static int s_setting_tap = -1;

const char *ui_text(const char *english)
{
    if (s_english || !english) return english;
    static const struct { const char *en, *pt; } strings[] = {
#define UI_STRING(en, pt) {en, pt},
#include "ui_strings.inc"
#undef UI_STRING
    };
    for (unsigned i = 0; i < sizeof strings / sizeof strings[0]; i++)
        if (!strcmp(english, strings[i].en)) return strings[i].pt;
    return english;
}

#define tr ui_text

static char s_chat_title[96] = "Main chat";
static int s_chat_is_side;
static int s_chat_is_new;
static int s_chat_loading; // history replay in flight

// Cached rows for the picker sheet.
static ui_chat_item_t s_chats[UI_MAX_CHATS];
static int s_chat_n;
static int s_chat_sel;
static float s_chat_scroll;
static int s_chat_list_loading;
static int s_chat_list_ok = 1;

static int s_picker_open;
static ui_chat_item_t s_picker_choice;
static int s_picker_has_choice;
static int s_pick_repeat_dir;
static unsigned s_pick_repeat_at;
static int s_pick_touch_on;
static int s_pick_touch_moved;
static float s_pick_touch_y0;
static float s_pick_touch_x; // last touch position (release reports 0,0)
static float s_pick_touch_y;
static float s_pick_touch_scroll0;

// Touch state for the chat area, the "Newest" chip and the input pill.
static int s_touch_on;      // touch started on the chat (drag scroll)
static int s_touch_chip;    // touch started on the "Newest" chip (tap)
static float s_touch_y0;
static float s_touch_scroll0;
static int s_touch_input;       // finger is down on the input pill
static float s_touch_input_x0;  // where the pill touch started (tap check)
static float s_touch_input_y0;
static int s_input_tap;         // pending input-pill tap for ui_take_input_tap()
static int s_touch_chats;       // finger is down on the "B chats" chip (tap)
static int s_chats_tap;         // pending chats-chip tap for ui_take_chats_tap()
static int s_touch_talk;        // finger is held on the "L/R talk" chip (push-to-talk)
static int s_ui_connected;      // ui_state_t.connected mirrored for hit testing
static int s_ui_recording;      // ui_state_t.recording mirrored for hit testing

static float picker_list_y(void)
{
    return PICK_HEADER_H + PICK_TOP_PAD;
}

static float picker_view_h(void)
{
    return bot_h() - PICK_FOOTER_H - picker_list_y();
}

static float picker_max_scroll(void)
{
    float content = (float)s_chat_n * PICK_PITCH;
    float view = picker_view_h();
    float ms = content - view + 2.0f;
    return ms > 0.0f ? ms : 0.0f;
}

static void picker_ensure_visible(void)
{
    if (s_chat_n <= 0) {
        s_chat_scroll = 0;
        return;
    }
    float row_top = (float)s_chat_sel * PICK_PITCH;
    float row_bot = row_top + PICK_ROW_H;
    float view = picker_view_h();
    if (row_top - s_chat_scroll < 0.0f)
        s_chat_scroll = row_top;
    if (row_bot - s_chat_scroll > view - 2.0f)
        s_chat_scroll = row_bot - view + 2.0f;
    float ms = picker_max_scroll();
    if (s_chat_scroll < 0.0f)
        s_chat_scroll = 0.0f;
    if (s_chat_scroll > ms)
        s_chat_scroll = ms;
}

void ui_chat_set_active(const char *id, const char *title, int is_side, int is_new)
{
    snprintf(s_chat_id, sizeof(s_chat_id), "%s", id ? id : "");
    if (is_side)
        snprintf(s_chat_title, sizeof(s_chat_title), "%s",
                 (title && title[0]) ? title : tr("Side chat"));
    else
        snprintf(s_chat_title, sizeof(s_chat_title), "%s", tr("Main chat"));
    s_chat_is_side = is_side ? 1 : 0;
    s_chat_is_new = is_new ? 1 : 0;

    // Keep the cached picker rows in sync with the active chat.
    for (int i = 0; i < s_chat_n; i++) {
        ui_chat_item_t *it = &s_chats[i];
        if (it->is_new)
            it->is_current = 0;
        else if (it->is_main)
            it->is_current = !s_chat_is_side;
        else
            it->is_current = s_chat_is_side && strcmp(it->id, s_chat_id) == 0;
    }
}

void ui_chat_set_loading(int loading)
{
    s_chat_loading = loading ? 1 : 0;
}

void ui_chats_set(const ui_chat_item_t *items, int count, int loading, int ok)
{
    int was_empty = (s_chat_n == 0);
    char keep_id[MUSE_CHAT_ID_MAX];
    keep_id[0] = '\0';
    int keep_idx = s_chat_sel;
    int keep_main = 0;
    int keep_new = 0;
    if (s_chat_n > 0 && s_chat_sel >= 0 && s_chat_sel < s_chat_n) {
        ui_chat_item_t *cur = &s_chats[s_chat_sel];
        snprintf(keep_id, sizeof(keep_id), "%s", cur->id);
        keep_main = cur->is_main;
        keep_new = cur->is_new;
    }

    if (count < 0)
        count = 0;
    if (count > UI_MAX_CHATS)
        count = UI_MAX_CHATS;
    s_chat_n = count;
    for (int i = 0; i < count; i++)
        s_chats[i] = items[i];
    s_chat_list_loading = loading ? 1 : 0;
    s_chat_list_ok = ok ? 1 : 0;

    // Keep the selection on the same row across refreshes.
    int sel = -1;
    for (int i = 0; i < s_chat_n && sel < 0; i++) {
        if (keep_new && s_chats[i].is_new)
            sel = i;
        else if (!keep_new && keep_main && s_chats[i].is_main)
            sel = i;
        else if (!keep_new && !keep_main && keep_id[0] && strcmp(s_chats[i].id, keep_id) == 0)
            sel = i;
    }
    if (sel < 0 && was_empty) {
        // First load after opening the sheet: land on the active chat.
        for (int i = 0; i < s_chat_n && sel < 0; i++) {
            if (s_chats[i].is_current)
                sel = i;
        }
    }
    if (sel < 0)
        sel = keep_idx;
    if (sel < 0)
        sel = 0;
    if (sel >= s_chat_n)
        sel = s_chat_n > 0 ? s_chat_n - 1 : 0;
    s_chat_sel = sel;
    picker_ensure_visible();
}

void ui_chat_picker_open(void)
{
    s_picker_open = 1;
    s_picker_has_choice = 0;
    s_pick_repeat_dir = 0;
    s_pick_touch_on = 0;
    s_touch_input = 0;
    s_touch_on = 0;
    s_touch_chip = 0;
    int sel = -1;
    for (int i = 0; i < s_chat_n; i++) {
        if (s_chats[i].is_current) {
            sel = i;
            break;
        }
    }
    if (sel >= 0)
        s_chat_sel = sel;
    if (s_chat_sel >= s_chat_n)
        s_chat_sel = s_chat_n > 0 ? s_chat_n - 1 : 0;
    if (s_chat_sel < 0)
        s_chat_sel = 0;
    s_chat_scroll = 0;
    picker_ensure_visible();
}

void ui_chat_picker_close(void)
{
    s_picker_open = 0;
    s_pick_repeat_dir = 0;
    s_pick_touch_on = 0;
}

int ui_chat_picker_is_open(void)
{
    return s_picker_open;
}

int ui_chat_picker_take(ui_chat_item_t *out)
{
    if (!s_picker_has_choice)
        return 0;
    if (out)
        *out = s_picker_choice;
    s_picker_has_choice = 0;
    return 1;
}

static void picker_choose(void)
{
    if (s_chat_sel < 0 || s_chat_sel >= s_chat_n)
        return;
    s_picker_choice = s_chats[s_chat_sel];
    s_picker_has_choice = 1;
    s_picker_open = 0;
    s_pick_repeat_dir = 0;
    s_pick_touch_on = 0;
}

static float text_w(int font,const char *text);
int ui_choice_current(const muse_choices_t *q)
{
    return q && q->generation==choice_generation;
}

void ui_choices(const muse_choices_t *q)
{
    if (q) for (int i=0;i<q->count;i++)
        if (text_w(F_BOLD,q->label[i])>bot_w()-34) { q=NULL; break; }
    if (!q || choices.generation!=q->generation) {
        pending=selected=-1;
        choice_generation=0;
    }
    if (q) choices=*q;
    else memset(&choices,0,sizeof choices);
    int height=choices.count ? 28*choices.count+4 : 0;
    if (height!=choice_height) s_ver++;
    choice_height=height;
}

int ui_take_choice(void)
{
    int v=pending;
    pending=-1;
    return choice_generation==choices.generation ? v : -1;
}

void ui_forget(void)
{
    ui_history_clear();
    ui_stream_reset();
    ui_clear_avatar();
    ui_chat_picker_close();
    ui_chats_set(NULL,0,0,1);
    ui_chat_set_active(NULL,NULL,0,0);
    ui_chat_set_loading(0);
    memset(s_hist,0,sizeof s_hist);
    memset(s_stream,0,sizeof s_stream);
    memset(s_chats,0,sizeof s_chats);
    memset(&s_picker_choice,0,sizeof s_picker_choice);
    memset(s_chat_title,0,sizeof s_chat_title);
    memset(s_chat_id,0,sizeof s_chat_id);
    s_picker_has_choice=s_touch_on=s_touch_input=s_input_tap=0;
    s_touch_chats=s_chats_tap=s_touch_talk=0;
    s_toast[0]=0;
}

void ui_revision(const char *text,int from_last)
{
    if (from_last<0) { ui_history_push(1,text); return; }
    for (int i=s_hist_n-1;i>=0;i--) {
        if (s_hist_role[i] && from_last--==0) {
            copy_text(s_hist[i],text);
            cached[i].width=0;
            s_ver++;
            return;
        }
    }
}

void ui_history_push(int role, const char *text)
{
    if (s_hist_n == MAX_HIST) {
        memmove(s_hist[0], s_hist[1], sizeof(s_hist[0]) * (MAX_HIST - 1));
        memmove(s_hist_role, s_hist_role + 1, sizeof(s_hist_role[0]) * (MAX_HIST - 1));
        s_hist_n--;
        for (int i=0;i<MAX_HIST;i++) cached[i].width=0;
    }
    if (role && reading[0]) unread=1;
    cached[s_hist_n].width=0;
    copy_text(s_hist[s_hist_n],text);
    s_hist_role[s_hist_n] = role;
    s_hist_n++;
    s_ver++;
}

void ui_history_update_last(int role, const char *text)
{
    if (s_hist_n > 0 && s_hist_role[s_hist_n - 1] == role) {
        cached[s_hist_n-1].width=0;
        copy_text(s_hist[s_hist_n-1],text);
        s_ver++;
    } else {
        ui_history_push(role, text);
    }
}

void ui_history_clear(void)
{
    memset(reading,0,sizeof reading);
    book.width=anchor=speak=unread=0;
    touch_row=-1;
    ui_choices(NULL);
    s_hist_n = 0;
    s_scroll_up = 0;
    s_ver++;
}

void ui_stream_begin(void)
{
    s_stream_on = 1;
    s_stream_waiting = 0;
    s_stream_len = 0;
    s_stream[0] = '\0';
    s_scroll_up = 0;
    s_ver++;
}

void ui_stream_append(const char *text)
{
    cached[MAX_HIST].width=0;
    size_t n = strlen(text);
    if (s_stream_len + n >= HIST_TEXT)
        n = HIST_TEXT - 1 - s_stream_len;
    while (n && ((unsigned char)text[n]&192)==128) n--;
    memcpy(s_stream + s_stream_len, text, n);
    s_stream_len += n;
    s_stream[s_stream_len] = '\0';
    s_ver++;
}

void ui_stream_reset(void)
{
    s_stream_on = 0;
    s_stream_len = 0;
    s_stream[0] = '\0';
    s_ver++;
}

// ---------------------------------------------------------------------------
// primitives
// ---------------------------------------------------------------------------

static inline u32 col_a(u32 c, u8 a)
{
    return (c & 0x00FFFFFFu) | ((u32)a << 24);
}

static u32 col_lerp(u32 a, u32 b, float t)
{
    if (t < 0)
        t = 0;
    if (t > 1)
        t = 1;
    int ar = a & 0xFF, ag = (a >> 8) & 0xFF, ab = (a >> 16) & 0xFF;
    int br = b & 0xFF, bg = (b >> 8) & 0xFF, bb = (b >> 16) & 0xFF;
    int r = ar + (int)((br - ar) * t);
    int g = ag + (int)((bg - ag) * t);
    int bl = ab + (int)((bb - ab) * t);
    return C2D_Color32((u8)r, (u8)g, (u8)bl, 255);
}

// Depth layer for the primitives below. On the 3DS, citro2d's depth test lets
// higher z win regardless of draw order, and text sits at z + 0.5 above solid
// fills, so overlays that must hide earlier text (chips, scrim, toast) raise
// this layer before drawing.
static float s_z = 0.0f;

static void rect(float x, float y, float w, float h, u32 color)
{
    if (w > 0 && h > 0)
        C2D_DrawRectSolid(x, y, s_z, w, h, color);
}

static void circle(float cx, float cy, float r, u32 color)
{
    if (r > 0.2f)
        C2D_DrawCircleSolid(cx, cy, s_z, r, color);
}

// Soft radial glow built from stacked translucent discs so the falloff has no
// hard outer edge (the 3DS has no blur, only solid primitives). The per-disc
// alpha is chosen so the accumulated alpha at the centre approaches max_alpha.
static void soft_glow(float cx, float cy, float r, u32 color, float max_alpha)
{
    int steps = 20;
    if (max_alpha > 0.9f)
        max_alpha = 0.9f;
    float total = -logf(1.0f - max_alpha);
    float k = total / ((float)steps * 0.5f); // linear falloff sums to steps/2
    for (int i = steps; i >= 1; i--) {
        float t = (float)i / (float)steps; // 1 = outermost ring
        int q = (int)(k * (1.0f - t) * 255.0f + 0.5f);
        if (q > 0)
            circle(cx, cy, r * t, col_a(color, (u8)q));
    }
}

static void rrect(float x, float y, float w, float h, float r, u32 color)
{
    if (w <= 0 || h <= 0)
        return;
    if (r > w / 2)
        r = w / 2;
    if (r > h / 2)
        r = h / 2;
    if (r < 0.5f) {
        rect(x, y, w, h, color);
        return;
    }
    rect(x + r, y, w - 2 * r, h, color);
    rect(x, y + r, w, h - 2 * r, color);
    circle(x + r, y + r, r, color);
    circle(x + w - r, y + r, r, color);
    circle(x + r, y + h - r, r, color);
    circle(x + w - r, y + h - r, r, color);
}

// Filled axis-aligned ellipse built from horizontal strips (citro2d has no
// ellipse primitive; strips behave the same in the 3DS build and the preview).
static void oval(float cx, float cy, float rx, float ry, u32 color)
{
    if (rx <= 0.15f || ry <= 0.15f)
        return;
    float step = ry < 3.0f ? 0.25f : 0.5f;
    for (float dy = -ry + step * 0.5f; dy < ry; dy += step) {
        float t = dy / ry;
        float hw = rx * sqrtf(1.0f - t * t);
        if (hw > 0.1f)
            rect(cx - hw, cy + dy - step * 0.5f, 2.0f * hw, step + 0.02f, color);
    }
}

// Soft drop shadow under white pills/cards (the video's floating look).
// Draw before the pill itself; offset slightly down, two faint layers.
static void soft_shadow(float x, float y, float w, float h, float r)
{
    rrect(x - 1.5f, y + 1.5f, w + 3.0f, h + 2.5f, r + 1.5f, col_a(COL_SHADOW, 9));
    rrect(x - 0.5f, y + 1.0f, w + 1.0f, h + 1.5f, r + 0.5f, col_a(COL_SHADOW, 14));
}

static void vgradient(float x, float y, float w, float h, u32 top, u32 bottom)
{
    int strips = (int)(h / 3) + 1;
    float sh = h / strips;
    for (int i = 0; i < strips; i++) {
        float t = (float)i / (float)(strips - 1);
        rect(x, y + i * sh, w, sh + 0.6f, col_lerp(top, bottom, t));
    }
}

// ---------------------------------------------------------------------------
// text
// ---------------------------------------------------------------------------

static u32 utf8_next(const char **ps)
{
    const unsigned char *s = (const unsigned char *)*ps;
    u32 cp = *s++;
    if (cp >= 0xF0 && s[0] && s[1] && s[2]) {
        cp = ((cp & 7) << 18) | ((s[0] & 0x3F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        s += 3;
    } else if (cp >= 0xE0 && s[0] && s[1]) {
        cp = ((cp & 0xF) << 12) | ((s[0] & 0x3F) << 6) | (s[1] & 0x3F);
        s += 2;
    } else if (cp >= 0xC0 && s[0]) {
        cp = ((cp & 0x1F) << 6) | (s[0] & 0x3F);
        s += 1;
    }
    *ps = (const char *)s;
    return cp;
}

static int find_glyph(int font, u32 cp)
{
    if (cp>=32 && cp<127) return ui_fonts[font].index[cp-32];
    for (int i = 0; i < UI_CP_COUNT; i++) {
        if (ui_cp_table[i] == cp)
            return ui_fonts[font].index[i];
    }
    return ui_fonts[font].index[31]; // '?'
}

static float text_w(int font, const char *text)
{
    float w = 0;
    const char *p = text;
    while (*p) {
        u32 cp = utf8_next(&p);
        if (cp == '\n')
            continue;
        int gi = find_glyph(font, cp);
        w += ui_glyphs[gi].adv / 16.0f;
    }
    return w;
}

static float text_draw(int font, float x, float y, u32 color, float alpha, const char *text)
{
    // citro2d takes transparency in the tint colour's alpha channel (the third
    // argument of C2D_PlainImageTint is the tint blend strength, not alpha).
    int ca = (int)((color >> 24) & 0xFF);
    int na = (int)(ca * alpha + 0.5f);
    if (na < 0) na = 0;
    if (na > 255) na = 255;
    u32 tint_color = (color & 0x00FFFFFFu) | ((u32)na << 24);

    float pen = x;
    const char *p = text;
    while (*p) {
        u32 cp = utf8_next(&p);
        if (cp == '\n')
            continue;
        int gi = find_glyph(font, cp);
        const ui_glyph_t *g = &ui_glyphs[gi];
        if (g->w && g->h) {
            C2D_Image img = {&s_tex, &s_sub[gi]};
            C2D_ImageTint tint;
            C2D_PlainImageTint(&tint, tint_color, 1.0f);
            C2D_DrawImageAt(img, pen + g->xoff, y + g->yoff, s_z + 0.5f, &tint, 1.0f, 1.0f);
        }
        pen += g->adv / 16.0f;
    }
    return pen - x;
}

static void text_centered(int font, float cx, float y, u32 color, float alpha, const char *text)
{
    float w = text_w(font, text);
    text_draw(font, cx - w / 2, y, color, alpha, text);
}

// Fit text into maxw, appending an ellipsis when it has to be cut. Returns the
// width of the fitted string (out receives the fitted UTF-8 text).
static float fit_text(int font, const char *text, float maxw, char *out, size_t outsz)
{
    if (!text)
        text = "";
    float full = text_w(font, text);
    if (full <= maxw || outsz < 8) {
        snprintf(out, outsz, "%s", text);
        return full;
    }
    static const char ELL[] = "\xE2\x80\xA6";
    float ew = text_w(font, ELL);
    const char *p = text;
    float w = 0;
    size_t o = 0;
    while (*p) {
        const char *q = p;
        u32 cp = utf8_next(&q);
        float cw = ui_glyphs[find_glyph(font, cp)].adv / 16.0f;
        if (w + cw + ew > maxw)
            break;
        size_t len = (size_t)(q - p);
        if (o + len + 3 + 1 > outsz)
            break;
        memcpy(out + o, p, len);
        o += len;
        w += cw;
        p = q;
    }
    memcpy(out + o, ELL, 3);
    o += 3;
    out[o] = '\0';
    return w + ew;
}

static float font_lh(int font)
{
    return (float)ui_fonts[font].line_h;
}

// Store only byte offsets. Content changes invalidate the affected row.
static void index_lines(line_index *idx,int font,const char *text,int width)
{
    if (idx->width==width) return;
    idx->width=width;
    idx->widest=0;
    idx->count=0;
    const char *p=text;
    while (*p && idx->count<HIST_TEXT) {
        idx->offset[idx->count++]=(uint16_t)(p-text);
        const char *start=p,*word=NULL;
        float w=0,word_w=0;
        while (*p && *p!='\n') {
            const char *q=p;
            u32 cp=utf8_next(&q);
            if (cp==' ') { word=q; word_w=w; }
            float step=ui_glyphs[find_glyph(font,cp)].adv/16.0f;
            if (w+step>width && p!=start) {
                if (word) { p=word; w=word_w; }
                break;
            }
            w+=step;
            p=q;
        }
        if (*p=='\n') p++;
        while (*p==' ') p++;
        if (w>idx->widest) idx->widest=w;
    }
    idx->offset[idx->count]=(uint16_t)(p-text);
}

static void draw_line(const line_index *idx,int i,const char *text,int font,float x,float y)
{
    char buf[512];
    size_t len=idx->offset[i+1]-idx->offset[i];
    const char *p=text+idx->offset[i];
    while (len && (p[len-1]=='\n' || p[len-1]==' ')) len--;
    if (len>=sizeof buf) len=sizeof buf-1;
    memcpy(buf,p,len);
    buf[len]=0;
    text_draw(font,x,y,COL_TEXT,1,buf);
}

static int reader_rows(void) { return (int)((top_h()-68)/font_lh(F_HEAD)); }

static int reader_start(void)
{
    index_lines(&book,F_HEAD,reading,(int)top_w()-32);
    int line=0;
    while (line+1<book.count && book.offset[line+1]<=anchor) line++;
    return line;
}

static void draw_reader(void)
{
    int first=reader_start(), rows=reader_rows();
    char head[112],page[48];
    fit_text(F_BOLD,s_chat_is_side?s_chat_title:"Muse",top_w()-126,head,sizeof head);
    text_draw(F_BOLD,14,9,COL_INK,1,head);
    snprintf(page,sizeof page,"%d / %d",first/rows+1,(book.count+rows-1)/rows);
    text_draw(F_SMALL,top_w()-14-text_w(F_SMALL,page),10,COL_ACCENT,1,page);
    for (int i=0;i<rows && first+i<book.count;i++)
        draw_line(&book,first+i,reading,F_HEAD,16,34+i*font_lh(F_HEAD));
    text_centered(F_SMALL,top_w()/2,top_h()-31,COL_ACCENT,1,
        tr(unread ? "New answer below" : "Up / Down to turn page"));
    text_centered(F_SMALL,top_w()/2,top_h()-17,COL_DIM,1,tr("Right: read / stop    B: close"));
}

// Word-wrap into lines[][WRAP_LINE_BYTES]; returns line count.
#define WRAP_LINE_BYTES 200
#define MAX_WRAP 72

static int wrap_text(int font, const char *text, float maxw, char lines[][WRAP_LINE_BYTES], int max_lines)
{
    int n = 0;
    const char *p = text;
    if (!text || !*p)
        return 0;
    while (*p && n < max_lines) {
        // skip leading spaces on a fresh line
        while (*p == ' ')
            p++;
        if (!*p)
            break;
        const char *line_start = p;
        const char *q = p;
        const char *last_break = NULL;
        float w = 0;
        while (*q && *q != '\n') {
            const char *before = q;
            u32 cp = utf8_next(&q);
            if (cp == ' ')
                last_break = q;
            float cw = ui_glyphs[find_glyph(font, cp)].adv / 16.0f;
            if (w + cw > maxw && before > line_start) {
                // need a break before this char
                if (last_break && last_break > line_start) {
                    q = last_break;
                } else {
                    q = before;
                }
                break;
            }
            w += cw;
        }
        const char *line_end = q;
        // trim trailing spaces
        while (line_end > line_start && line_end[-1] == ' ')
            line_end--;
        size_t len = (size_t)(line_end - line_start);
        if (len >= WRAP_LINE_BYTES)
            len = WRAP_LINE_BYTES - 1;
        memcpy(lines[n], line_start, len);
        lines[n][len] = '\0';
        n++;
        if (*q == '\n')
            q++;
        while (*q == ' ' && q != line_end)
            q++;
        if (q == p)
            break;
        p = q;
    }
    return n;
}

// ---------------------------------------------------------------------------
// init / shutdown
// ---------------------------------------------------------------------------

// 3DS textures live in 8x8 tiles, and texels inside each tile are stored in
// Morton (Z-order) layout, and each 16-bit LA8 texel is stored as [alpha,
// luminance] (verified byte-for-byte against tex3ds 2.3.0 `-f la8` output).
// C3D_TexUpload is a raw copy, so the linear [L, A] atlas from make-font.py
// has to be swizzled (and byte-swapped) in place before the GPU can sample it.
static inline u32 morton8(u32 x, u32 y)
{
    return (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2)
         | ((x & 4) << 2) | ((y & 4) << 3);
}

static void swizzle_tile_la8(u8 *dst, const u8 *src, int src_stride)
{
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            u32 d = morton8((u32)x, (u32)y);
            dst[d * 2] = src[y * src_stride + x * 2 + 1];     // alpha
            dst[d * 2 + 1] = src[y * src_stride + x * 2];     // luminance
        }
    }
}

static void swizzle_atlas_la8(u8 *dst, const u8 *src, int w, int h)
{
    int tiles_x = w / 8;
    for (int ty = 0; ty < h; ty += 8) {
        for (int tx = 0; tx < w; tx += 8) {
            u8 *tile = dst + ((size_t)(ty / 8) * (size_t)tiles_x + (size_t)(tx / 8)) * 128;
            swizzle_tile_la8(tile, src + ((size_t)ty * (size_t)w + (size_t)tx) * 2, w * 2);
        }
    }
}

// RGBA8 texels are 4 bytes in the same 8x8 Morton tile order, stored on the
// 3DS as [alpha, blue, green, red] (tex3ds rgba8888 order; verified against
// tex3ds source/encode.cpp).
static void swizzle_tile_rgba8(u8 *dst, const u8 *src, int src_stride)
{
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            u32 d = morton8((u32)x, (u32)y);
            const u8 *s = src + y * src_stride + x * 4;
            dst[d * 4] = s[3];     // alpha
            dst[d * 4 + 1] = s[2]; // blue
            dst[d * 4 + 2] = s[1]; // green
            dst[d * 4 + 3] = s[0]; // red
        }
    }
}

static void swizzle_atlas_rgba8(u8 *dst, const u8 *src, int w, int h)
{
    int tiles_x = w / 8;
    for (int ty = 0; ty < h; ty += 8) {
        for (int tx = 0; tx < w; tx += 8) {
            u8 *tile = dst + ((size_t)(ty / 8) * (size_t)tiles_x + (size_t)(tx / 8)) * 256;
            swizzle_tile_rgba8(tile, src + ((size_t)ty * (size_t)w + (size_t)tx) * 4, w * 4);
        }
    }
}

// Bilinear RGBA resize (straight alpha; used 1:1 when the source is 256x256).
static void avatar_resample(const uint8_t *src, int sw, int sh, uint8_t *dst, int dw, int dh)
{
    for (int y = 0; y < dh; y++) {
        float fy = ((float)y + 0.5f) * (float)sh / (float)dh - 0.5f;
        int y0 = (int)floorf(fy);
        float ty = fy - (float)y0;
        if (y0 < 0) { y0 = 0; ty = 0.0f; }
        int y1 = y0 + 1;
        if (y1 >= sh) y1 = sh - 1;
        for (int x = 0; x < dw; x++) {
            float fx = ((float)x + 0.5f) * (float)sw / (float)dw - 0.5f;
            int x0 = (int)floorf(fx);
            float tx = fx - (float)x0;
            if (x0 < 0) { x0 = 0; tx = 0.0f; }
            int x1 = x0 + 1;
            if (x1 >= sw) x1 = sw - 1;
            const uint8_t *p00 = src + ((size_t)y0 * (size_t)sw + (size_t)x0) * 4;
            const uint8_t *p10 = src + ((size_t)y0 * (size_t)sw + (size_t)x1) * 4;
            const uint8_t *p01 = src + ((size_t)y1 * (size_t)sw + (size_t)x0) * 4;
            const uint8_t *p11 = src + ((size_t)y1 * (size_t)sw + (size_t)x1) * 4;
            uint8_t *o = dst + ((size_t)y * (size_t)dw + (size_t)x) * 4;
            for (int c = 0; c < 4; c++) {
                float top = p00[c] * (1.0f - tx) + p10[c] * tx;
                float bot = p01[c] * (1.0f - tx) + p11[c] * tx;
                int v = (int)(top * (1.0f - ty) + bot * ty + 0.5f);
                o[c] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
            }
        }
    }
}

// Round header badge: the character's head (top-centre crop) sampled with
// premultiplied alpha and masked to a circle with a 1 px anti-aliased rim.
static void avatar_build_badge(const uint8_t *src, int sw, int sh, uint8_t *dst)
{
    int S = sw < sh ? sw : sh;
    float side = 0.44f * (float)S;
    float cx = (float)sw * 0.5f;
    float cy = (float)sh * 0.25f;
    float x0 = cx - side * 0.5f, y0 = cy - side * 0.5f;
    int D = AVATAR_BADGE_SIZE;
    for (int y = 0; y < D; y++) {
        for (int x = 0; x < D; x++) {
            float u = x0 + ((float)x + 0.5f) * side / (float)D - 0.5f;
            float v = y0 + ((float)y + 0.5f) * side / (float)D - 0.5f;
            int ix = (int)floorf(u), iy = (int)floorf(v);
            float tx = u - (float)ix, ty = v - (float)iy;
            float acc[4] = {0, 0, 0, 0};
            for (int dy = 0; dy < 2; dy++) {
                for (int dx = 0; dx < 2; dx++) {
                    int sx = ix + dx, sy = iy + dy;
                    if (sx < 0) sx = 0;
                    if (sx >= sw) sx = sw - 1;
                    if (sy < 0) sy = 0;
                    if (sy >= sh) sy = sh - 1;
                    float wgt = (dx ? tx : 1.0f - tx) * (dy ? ty : 1.0f - ty);
                    const uint8_t *p = src + ((size_t)sy * (size_t)sw + (size_t)sx) * 4;
                    float a = (float)p[3] / 255.0f;
                    acc[0] += p[0] * a * wgt;
                    acc[1] += p[1] * a * wgt;
                    acc[2] += p[2] * a * wgt;
                    acc[3] += a * wgt;
                }
            }
            float alpha = acc[3];
            float rgb[3] = {0, 0, 0};
            if (alpha > 0.001f) {
                rgb[0] = acc[0] / alpha;
                rgb[1] = acc[1] / alpha;
                rgb[2] = acc[2] / alpha;
            }
            float dxp = (float)x + 0.5f - (float)D * 0.5f;
            float dyp = (float)y + 0.5f - (float)D * 0.5f;
            float cover = (float)D * 0.5f - sqrtf(dxp * dxp + dyp * dyp);
            if (cover < 0.0f) cover = 0.0f;
            if (cover > 1.0f) cover = 1.0f;
            alpha *= cover;
            uint8_t *o = dst + ((size_t)y * (size_t)D + (size_t)x) * 4;
            for (int c = 0; c < 3; c++) {
                int vv = (int)(rgb[c] + 0.5f);
                o[c] = (uint8_t)(vv < 0 ? 0 : vv > 255 ? 255 : vv);
            }
            o[3] = (uint8_t)(alpha * 255.0f + 0.5f);
        }
    }
}

void ui_set_avatar(const uint8_t *rgba, int w, int h)
{
    if (!rgba || w < 8 || h < 8)
        return;
    uint8_t *full = (uint8_t *)malloc((size_t)AVATAR_TEX_SIZE * AVATAR_TEX_SIZE * 4);
    uint8_t *badge = (uint8_t *)malloc((size_t)AVATAR_BADGE_SIZE * AVATAR_BADGE_SIZE * 4);
    if (!full || !badge) {
        free(full);
        free(badge);
        return;
    }
    avatar_resample(rgba, w, h, full, AVATAR_TEX_SIZE, AVATAR_TEX_SIZE);
    avatar_build_badge(full, AVATAR_TEX_SIZE, AVATAR_TEX_SIZE, badge);
    ui_clear_avatar();
    if (C3D_TexInit(&s_avatar_tex, AVATAR_TEX_SIZE, AVATAR_TEX_SIZE, GPU_RGBA8)) {
        C3D_TexUpload(&s_avatar_tex, full);
        swizzle_atlas_rgba8((u8 *)s_avatar_tex.data, full, AVATAR_TEX_SIZE, AVATAR_TEX_SIZE);
        C3D_TexFlush(&s_avatar_tex);
        C3D_TexSetFilter(&s_avatar_tex, GPU_LINEAR, GPU_LINEAR);
        C3D_TexSetWrap(&s_avatar_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        s_avatar_sub.width = AVATAR_TEX_SIZE;
        s_avatar_sub.height = AVATAR_TEX_SIZE;
        s_avatar_sub.left = 0.0f;
        s_avatar_sub.top = 1.0f;
        s_avatar_sub.right = 1.0f;
        s_avatar_sub.bottom = 0.0f;
        s_avatar_img.tex = &s_avatar_tex;
        s_avatar_img.subtex = &s_avatar_sub;
        s_avatar_on = 1;
    }
    if (C3D_TexInit(&s_avatar_badge_tex, AVATAR_BADGE_SIZE, AVATAR_BADGE_SIZE, GPU_RGBA8)) {
        C3D_TexUpload(&s_avatar_badge_tex, badge);
        swizzle_atlas_rgba8((u8 *)s_avatar_badge_tex.data, badge, AVATAR_BADGE_SIZE, AVATAR_BADGE_SIZE);
        C3D_TexFlush(&s_avatar_badge_tex);
        C3D_TexSetFilter(&s_avatar_badge_tex, GPU_LINEAR, GPU_LINEAR);
        C3D_TexSetWrap(&s_avatar_badge_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        s_avatar_badge_sub.width = AVATAR_BADGE_SIZE;
        s_avatar_badge_sub.height = AVATAR_BADGE_SIZE;
        s_avatar_badge_sub.left = 0.0f;
        s_avatar_badge_sub.top = 1.0f;
        s_avatar_badge_sub.right = 1.0f;
        s_avatar_badge_sub.bottom = 0.0f;
        s_avatar_badge_img.tex = &s_avatar_badge_tex;
        s_avatar_badge_img.subtex = &s_avatar_badge_sub;
        s_avatar_badge_on = 1;
    }
    free(full);
    free(badge);
}

void ui_clear_avatar(void)
{
    if (s_avatar_on) {
        C3D_TexDelete(&s_avatar_tex);
        s_avatar_on = 0;
    }
    if (s_avatar_badge_on) {
        C3D_TexDelete(&s_avatar_badge_tex);
        s_avatar_badge_on = 0;
    }
}

int ui_has_avatar(void)
{
    return s_avatar_on;
}

void ui_set_rotation(int rot)
{
    rot %= 3;
    if (rot < 0)
        rot += 3;
    if (rot == s_rot)
        return;
    s_rot = rot;
    s_ver++; // bubble wrap width changes between landscape and portrait
}

int ui_get_rotation(void)
{
    return s_rot;
}

void ui_cycle_rotation(void)
{
    // upright -> 90 deg clockwise -> 90 deg counter-clockwise -> upright
    ui_set_rotation(s_rot + 1);
    FILE *f = fopen(ROT_FILE, "w");
    if (f) {
        fprintf(f, "%d\n", s_rot);
        fclose(f);
    }
}

void ui_toast(const char *text, unsigned now_ms)
{
    snprintf(s_toast, sizeof(s_toast), "%s", text ? text : "");
    s_toast_until = now_ms + TOAST_MS;
}

int ui_init(void)
{
    // Restore the orientation chosen last session (SELECT cycles it).
    FILE *rf = fopen(ROT_FILE, "r");
    if (rf) {
        int r = 0;
        if (fscanf(rf, "%d", &r) == 1 && r >= 0 && r <= 2)
            s_rot = r;
        fclose(rf);
    }

    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) return 0;
    if (!C2D_Init(C2D_DEFAULT_MAX_OBJECTS)) { C3D_Fini(); return 0; }
    C2D_Prepare();

    if (!C3D_TexInit(&s_tex, UI_ATLAS_W, UI_ATLAS_H, GPU_LA8)) { C2D_Fini(); C3D_Fini(); return 0; }
    C3D_TexUpload(&s_tex, ui_atlas_la8);
    swizzle_atlas_la8((u8 *)s_tex.data, ui_atlas_la8, UI_ATLAS_W, UI_ATLAS_H);
    C3D_TexFlush(&s_tex);
    C3D_TexSetFilter(&s_tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&s_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    for (int i = 0; i < UI_GLYPH_COUNT; i++) {
        const ui_glyph_t *g = &ui_glyphs[i];
        s_sub[i].width = g->w;
        s_sub[i].height = g->h;
        s_sub[i].left = (float)g->x / (float)UI_ATLAS_W;
        // citro2d/tex3ds use bottom-up v coordinates: a subtexture with
        // top < bottom is interpreted as rotated 90 degrees CCW by
        // Tex3DS_SubTextureRotated(), so top must be the larger value.
        s_sub[i].top = (float)(UI_ATLAS_H - g->y) / (float)UI_ATLAS_H;
        s_sub[i].right = (float)(g->x + g->w) / (float)UI_ATLAS_W;
        s_sub[i].bottom = (float)(UI_ATLAS_H - (g->y + g->h)) / (float)UI_ATLAS_H;
    }

    // Muse squiggle mark: same LA8 + swizzle path as the glyph atlas.
    if (!C3D_TexInit(&s_logo_tex, UI_LOGO_SIZE, UI_LOGO_SIZE, GPU_LA8)) { C3D_TexDelete(&s_tex); C2D_Fini(); C3D_Fini(); return 0; }
    C3D_TexUpload(&s_logo_tex, ui_logo_la8);
    swizzle_atlas_la8((u8 *)s_logo_tex.data, ui_logo_la8, UI_LOGO_SIZE, UI_LOGO_SIZE);
    C3D_TexFlush(&s_logo_tex);
    C3D_TexSetFilter(&s_logo_tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&s_logo_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    s_logo_sub.width = UI_LOGO_SIZE;
    s_logo_sub.height = UI_LOGO_SIZE;
    s_logo_sub.left = 0.0f;
    s_logo_sub.top = 1.0f;
    s_logo_sub.right = 1.0f;
    s_logo_sub.bottom = 0.0f;
    s_logo_img.tex = &s_logo_tex;
    s_logo_img.subtex = &s_logo_sub;

    s_top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    s_bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    if (!s_top || !s_bottom) { ui_shutdown(); return 0; }
    return 1;
}

static void cartola_shutdown(void);

void ui_shutdown(void)
{
    cartola_shutdown();
    ui_clear_avatar();
    C3D_TexDelete(&s_logo_tex);
    C3D_TexDelete(&s_tex);
    C2D_Fini();
    C3D_Fini();
}

// ---------------------------------------------------------------------------
// top screen
// ---------------------------------------------------------------------------

// Round white pill with the Muse squiggle mark in official logo blue (#0082FB),
// mirroring the app's floating header buttons.
static void draw_logo_pill(float cx, float cy, float r)
{
    soft_shadow(cx - r, cy - r, 2 * r, 2 * r, r);
    circle(cx, cy, r, COL_SURFACE);
    float mw = r * 1.32f; // mark width (mask is square, mark is vertically centred)
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, COL_LOGO, 1.0f);
    float sc = mw / (float)UI_LOGO_SIZE;
    C2D_DrawImageAt(s_logo_img, cx - mw * 0.5f, cy - mw * 0.5f, 0.45f, &tint, sc, sc);
}

// ---------------------------------------------------------------------------
// Jolly: Muse's default avatar/mascot. A small cream, furry yeti-like
// creature: domed fuzzy hood, smooth oval face, two black bead eyes, rosy
// cheeks, tiny smile, stubby arms and feet. Drawn from citro2d primitives (no
// texture) so it stays crisp at every size and can blink, bob and wave.
// Colours sampled from Meta's official Jolly renders.
// ---------------------------------------------------------------------------
#define COL_JOLLY_FUR C2D_Color32(0xF4, 0xEA, 0xD9, 255)     // warm cream fur
#define COL_JOLLY_FUR_HI C2D_Color32(0xFC, 0xF6, 0xEC, 255)  // belly highlight
#define COL_JOLLY_FUR_SH C2D_Color32(0xE3, 0xD3, 0xBB, 255)  // fur shadow / outline
#define COL_JOLLY_RIM C2D_Color32(0xE9, 0xDA, 0xC4, 255)     // hood rim around the face
#define COL_JOLLY_FACE C2D_Color32(0xF8, 0xE8, 0xDC, 255)    // smooth face
#define COL_JOLLY_FACE_SH C2D_Color32(0xEE, 0xD9, 0xCB, 255) // hood shadow on the face
#define COL_JOLLY_CHEEK C2D_Color32(0xF2, 0xB3, 0xAD, 255)   // rosy cheeks
#define COL_JOLLY_EYE C2D_Color32(0x1C, 0x16, 0x14, 255)     // black bead eyes
#define COL_JOLLY_FOOT C2D_Color32(0xEA, 0xDB, 0xC5, 255)    // stubby feet

// Round-capped segment ("sausage") for Jolly's arms.
static void capsule(float x0, float y0, float x1, float y1, float r, u32 color)
{
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    int n = (int)(len / (r * 0.3f)) + 1;
    if (n > 48)
        n = 48;
    for (int i = 0; i <= n; i++) {
        float t = (float)i / (float)n;
        circle(x0 + dx * t, y0 + dy * t, r, color);
    }
}

// Eyes are shut for ~150 ms every 3.4 s.
static int jolly_blink(unsigned now_ms)
{
    return (now_ms % 3400u) < 150u;
}

// Small curved smile centred on (cx, cy): ends up at cy, middle at cy + depth.
static void jolly_smile(float cx, float cy, float half_w, float depth, float r, u32 color)
{
    if (r < 0.42f)
        r = 0.42f;
    int n = 14;
    for (int i = 0; i <= n; i++) {
        float s = -1.0f + 2.0f * (float)i / (float)n;
        circle(cx + s * half_w, cy + (1.0f - s * s) * depth, r, color);
    }
}

// Current Muse avatar still in place of Jolly: same ground shadow, thinking
// halo, breathing bob and thinking bounce. The picture is square with a small
// margin around the character (~94% of its height).
enum { CARTOLA_IDLE, CARTOLA_HEAD, CARTOLA_HAT, CARTOLA_GLASSES };
#define CARTOLA_EDGE 128
#define CARTOLA_ATLAS_EDGE (CARTOLA_EDGE * 2)
#define CARTOLA_ATLAS_BYTES (CARTOLA_ATLAS_EDGE * CARTOLA_ATLAS_EDGE * 4u)
static C3D_Tex s_cartola_tex;
static Tex3DS_SubTexture s_cartola_sub[4];
static int s_cartola_ready;
static float s_cartola_energy;
static unsigned s_cartola_started;

static void cartola_shutdown(void)
{
    if (s_cartola_ready) C3D_TexDelete(&s_cartola_tex);
    s_cartola_ready = 0;
    s_cartola_energy = 0;
    s_was_speaking = 0;
}

static void cartola_prepare(void)
{
    if (s_cartola_ready) return;
#ifdef __3DS__
    const u8 *pixels = cartola_atlas_bin;
#else
    // The software preview reads the same texture embedded in the console build.
    static u8 preview[CARTOLA_ATLAS_BYTES];
    FILE *file = fopen("../../data/cartola_atlas.bin", "rb");
    if (!file) return;
    size_t count = fread(preview, 1, sizeof preview, file);
    fclose(file);
    if (count != sizeof preview) return;
    const u8 *pixels = preview;
#endif
    if (!C3D_TexInit(&s_cartola_tex, CARTOLA_ATLAS_EDGE, CARTOLA_ATLAS_EDGE, GPU_RGBA8)) return;
    C3D_TexUpload(&s_cartola_tex, pixels);
    swizzle_atlas_rgba8((u8 *)s_cartola_tex.data, pixels, CARTOLA_ATLAS_EDGE, CARTOLA_ATLAS_EDGE);
    C3D_TexFlush(&s_cartola_tex);
    C3D_TexSetFilter(&s_cartola_tex, GPU_NEAREST, GPU_NEAREST);
    C3D_TexSetWrap(&s_cartola_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    for (unsigned i = 0; i < 4; i++) {
        float left = (i % 2) * .5f, top = 1.0f - (i / 2) * .5f;
        s_cartola_sub[i] = (Tex3DS_SubTexture){
            .width = CARTOLA_EDGE, .height = CARTOLA_EDGE,
            .left = left, .right = left + .5f, .top = top, .bottom = top - .5f,
        };
    }
    s_cartola_ready = 1;
}

static void draw_cartola_layer(int layer, float x, float y, float side, float z)
{
    C2D_Image image = {&s_cartola_tex, &s_cartola_sub[layer]};
    float scale = side / CARTOLA_EDGE;
    C2D_DrawImageAt(image, x, y, z, NULL, scale, scale);
}

static void draw_cartola(float cx, float cy, float side, unsigned now, int animated)
{
    float x = cx - side / 2, y = cy - side / 2;
    float strength = animated ? s_cartola_energy : 0;
    if (strength < .035f) {
        draw_cartola_layer(CARTOLA_IDLE, x, y, side, s_z);
        return;
    }
    float phase = (float)((now - s_cartola_started) % 360u) / 360.0f;
    float jump = sinf(phase * 3.14159265f) * strength;
    float sway = sinf(phase * 6.28318531f) * strength;
    draw_cartola_layer(CARTOLA_HEAD, x, y, side, s_z);
    draw_cartola_layer(CARTOLA_HAT, x - side * .012f * sway, y - side * .135f * jump, side, s_z + .01f);
    draw_cartola_layer(CARTOLA_GLASSES, x + side * .025f * sway, y - side * .036f * jump, side, s_z + .02f);
}

static void draw_avatar_full(float cx, float cy, float h, unsigned now_ms, int thinking)
{
    float t = (float)(now_ms%600000u) * 0.001f;
    oval(cx, cy + h * 0.485f, h * 0.215f, h * 0.030f, col_a(COL_SHADOW, 24));
    if (thinking) {
        float pulse = 0.5f + 0.5f * sinf(t * 4.6f);
        soft_glow(cx, cy, h * 0.80f, COL_ACCENT2, 0.14f + 0.12f * pulse);
    }
    float y0 = cy - h * 0.5f + (thinking ? sinf(t * 4.6f) * h * 0.022f : sinf(t * 2.1f) * h * 0.012f);
    float side = h * 1.12f;
    float sc = side / (float)AVATAR_TEX_SIZE;
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, COL_WHITE, 0.0f); // blend 0 = keep texture colours
    C2D_DrawImageAt(s_avatar_img, cx - side * 0.5f, y0 + h * 0.5f - side * 0.5f, s_z, &tint, sc, sc);
}

// Round header badge from the avatar's head crop.
static void draw_avatar_badge(float cx, float cy, float r, unsigned now_ms)
{
    (void)now_ms;
    soft_shadow(cx - r, cy - r, 2 * r, 2 * r, r);
    float side = 2.0f * r;
    float sc = side / (float)AVATAR_BADGE_SIZE;
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, COL_WHITE, 0.0f);
    C2D_DrawImageAt(s_avatar_badge_img, cx - r, cy - r, s_z, &tint, sc, sc);
}

// Full-body Jolly standing centred on (cx, cy) with total height h.
// Proportions measured from Meta's official render: body width ~0.5h, face
// oval ~0.34h wide, eyes slightly above the face centre, cheeks just outside.
// wave: right arm waves hello (idle); thinking: bouncy + soft blue halo.
static void draw_jolly(float cx, float cy, float h, unsigned now_ms, int thinking, int wave)
{
    if (s_mascot == UI_MASCOT_CARTOLA && s_cartola_ready) {
        draw_cartola(cx, cy, h * 1.12f, now_ms, 1);
        return;
    }
    if (s_avatar_on && s_mascot != UI_MASCOT_DEFAULT && s_mascot != UI_MASCOT_CARTOLA) {
        draw_avatar_full(cx, cy, h, now_ms, thinking);
        return;
    }
    float t = (float)(now_ms%600000u) * 0.001f;
    int blink = jolly_blink(now_ms);

    // ground shadow stays put while the body bobs
    oval(cx, cy + h * 0.485f, h * 0.215f, h * 0.030f, col_a(COL_SHADOW, 24));

    if (thinking) {
        float pulse = 0.5f + 0.5f * sinf(t * 4.6f);
        soft_glow(cx, cy, h * 0.80f, COL_ACCENT2, 0.14f + 0.12f * pulse);
    }

    float y0 = cy - h * 0.5f + (thinking ? sinf(t * 4.6f) * h * 0.022f : sinf(t * 2.1f) * h * 0.012f);

    // arms (behind the body): short fuzzy nubs
    float ar = h * 0.055f;
    for (int side = -1; side <= 1; side += 2) {
        float sx = cx + side * h * 0.205f, sy = y0 + h * 0.43f;
        float hx, hy;
        if (side > 0 && wave) {
            float a = 0.90f + 0.22f * sinf(t * 5.2f); // radians above horizontal
            hx = sx + cosf(a) * h * 0.185f;
            hy = sy - sinf(a) * h * 0.185f;
        } else {
            hx = sx + side * h * 0.065f;
            hy = sy + h * 0.135f;
        }
        capsule(sx, sy, hx, hy, ar + h * 0.014f, COL_JOLLY_FUR_SH);
        capsule(sx, sy, hx, hy, ar, COL_JOLLY_FUR);
    }

    // stubby feet
    for (int side = -1; side <= 1; side += 2) {
        float fx = cx + side * h * 0.080f;
        rrect(fx - h * 0.078f, y0 + h * 0.865f, h * 0.156f, h * 0.130f, h * 0.060f, COL_JOLLY_FUR_SH);
        rrect(fx - h * 0.067f, y0 + h * 0.875f, h * 0.134f, h * 0.110f, h * 0.050f, COL_JOLLY_FOOT);
    }

    // body: domed hood + capsule belly (0.50h wide), outline then fur
    float o = h * 0.016f;
    circle(cx, y0 + h * 0.250f, h * 0.250f + o, COL_JOLLY_FUR_SH);
    rrect(cx - h * 0.250f - o, y0 + h * 0.20f, h * 0.50f + 2 * o, h * 0.66f + o, h * 0.24f + o, COL_JOLLY_FUR_SH);
    circle(cx, y0 + h * 0.250f, h * 0.250f, COL_JOLLY_FUR);
    rrect(cx - h * 0.250f, y0 + h * 0.20f, h * 0.50f, h * 0.66f, h * 0.24f, COL_JOLLY_FUR);
    // soft belly light + lower shade
    oval(cx, y0 + h * 0.55f, h * 0.135f, h * 0.150f, col_a(COL_JOLLY_FUR_HI, 80));
    oval(cx, y0 + h * 0.78f, h * 0.165f, h * 0.065f, col_a(COL_JOLLY_FUR_SH, 55));

    // face: hood rim, shadow crescent, smooth face
    float fy = y0 + h * 0.222f;
    oval(cx, fy, h * 0.200f, h * 0.160f, COL_JOLLY_RIM);
    oval(cx, fy, h * 0.175f, h * 0.138f, COL_JOLLY_FACE_SH);
    oval(cx, fy + h * 0.012f, h * 0.170f, h * 0.132f, COL_JOLLY_FACE);

    // rosy cheeks (two soft layers each)
    for (int side = -1; side <= 1; side += 2) {
        float chx = cx + side * h * 0.106f, chy = y0 + h * 0.258f;
        circle(chx, chy, h * 0.040f, col_a(COL_JOLLY_CHEEK, 100));
        circle(chx, chy, h * 0.025f, col_a(COL_JOLLY_CHEEK, 95));
    }

    // eyes
    for (int side = -1; side <= 1; side += 2) {
        float ex = cx + side * h * 0.078f, ey = y0 + h * 0.202f;
        if (blink) {
            oval(ex, ey + h * 0.010f, h * 0.023f, h * 0.006f, COL_JOLLY_EYE);
        } else {
            oval(ex, ey, h * 0.021f, h * 0.027f, COL_JOLLY_EYE);
        }
    }

    // tiny smile
    jolly_smile(cx, y0 + h * 0.245f, h * 0.032f, h * 0.018f, h * 0.0075f, COL_JOLLY_EYE);
}

// Round header avatar: Jolly's face badge (fur ball + face).
static void draw_jolly_face(float cx, float cy, float r, unsigned now_ms)
{
    if (s_mascot == UI_MASCOT_CARTOLA && s_cartola_ready) {
        draw_cartola(cx, cy, r * 2.15f, now_ms, 0);
        return;
    }
    if (s_avatar_on && s_avatar_badge_on && s_mascot != UI_MASCOT_DEFAULT && s_mascot != UI_MASCOT_CARTOLA) {
        draw_avatar_badge(cx, cy, r, now_ms);
        return;
    }
    int blink = jolly_blink(now_ms);
    soft_shadow(cx - r, cy - r, 2 * r, 2 * r, r);
    circle(cx, cy, r, COL_JOLLY_FUR_SH);
    circle(cx, cy - r * 0.035f, r * 0.96f, COL_JOLLY_FUR);

    float fy = cy + r * 0.06f;
    oval(cx, fy, r * 0.76f, r * 0.66f, COL_JOLLY_RIM);
    oval(cx, fy, r * 0.69f, r * 0.59f, COL_JOLLY_FACE_SH);
    oval(cx, fy + r * 0.05f, r * 0.675f, r * 0.565f, COL_JOLLY_FACE);

    for (int side = -1; side <= 1; side += 2) {
        float chx = cx + side * r * 0.41f, chy = cy + r * 0.20f;
        circle(chx, chy, r * 0.16f, col_a(COL_JOLLY_CHEEK, 100));
        circle(chx, chy, r * 0.10f, col_a(COL_JOLLY_CHEEK, 95));
    }
    for (int side = -1; side <= 1; side += 2) {
        float ex = cx + side * r * 0.27f, ey = cy + r * 0.03f;
        if (blink) {
            oval(ex, ey + r * 0.05f, r * 0.105f, r * 0.028f, COL_JOLLY_EYE);
        } else {
            oval(ex, ey, r * 0.092f, r * 0.115f, COL_JOLLY_EYE);
            circle(ex - r * 0.032f, ey - r * 0.045f, r * 0.034f, col_a(COL_WHITE, 240));
        }
    }
    jolly_smile(cx, cy + r * 0.185f, r * 0.150f, r * 0.095f, r * 0.046f, COL_JOLLY_EYE);
}

static const char *status_pill_label(const ui_state_t *st)
{
    if (st->recording)
        return tr("Listening");
    if (st->signin_active)
        return tr("Sign in");
    if (st->speaking)
        return tr("Speaking");
    if (st->loading_audio)
        return tr("Fetching voice");
    if (st->connected && st->status == MUSE_STATUS_THINKING)
        return tr("Thinking");
    if (st->connected)
        return tr("Online");
    if (st->status == MUSE_STATUS_CONNECTING || st->status == MUSE_STATUS_SIGNING_IN)
        return tr("Connecting");
    return tr("Offline");
}

static float status_pill_width(const ui_state_t *st)
{
    return text_w(F_BOLD, status_pill_label(st)) + 34.0f;
}

static void draw_status_pill(const ui_state_t *st, unsigned now_ms)
{
    const char *label = status_pill_label(st);
    u32 dot;
    if (st->recording) {
        dot = COL_RED;
    } else if (st->signin_active) {
        dot = COL_ACCENT;
    } else if (st->connected && st->status == MUSE_STATUS_THINKING) {
        dot = COL_AMBER;
    } else if (st->connected) {
        dot = COL_GREEN;
    } else if (st->status == MUSE_STATUS_CONNECTING || st->status == MUSE_STATUS_SIGNING_IN) {
        dot = COL_ACCENT;
    } else {
        dot = COL_RED;
    }
    float w = status_pill_width(st), h = 30;
    float x = top_w() - (ui_portrait() ? 10.0f : 14.0f) - w;
    float y = ui_portrait() ? 12.0f : 15.0f;
    soft_shadow(x, y, w, h, 15);
    rrect(x, y, w, h, 15, COL_SURFACE);
    float pulse = 0.65f + 0.35f * sinf((float)(now_ms%600000u) / 260.0f);
    circle(x + 14, y + h / 2, 3.4f, dot);
    if (st->recording || st->status == MUSE_STATUS_THINKING ||
        st->status == MUSE_STATUS_CONNECTING || st->signin_active)
        circle(x + 14, y + h / 2, 6.0f, col_a(dot, (u8)(60 * pulse)));
    text_draw(F_BOLD, x + 24, y + (h - font_lh(F_BOLD)) / 2 + 0.5f, COL_TEXT, 1.0f, label);
}

// Status line shown under "Muse" in the header card (app style: "is responding…").
static const char *status_subtitle(const ui_state_t *st)
{
    if (st->recording)
        return tr("listening\xE2\x80\xA6");
    if (st->signin_active)
        return tr("Waiting for sign-in\xE2\x80\xA6");
    if (st->connected && st->status == MUSE_STATUS_THINKING)
        return tr("is responding\xE2\x80\xA6");
    if (st->connected)
        return tr("online");
    if (st->status == MUSE_STATUS_CONNECTING || st->status == MUSE_STATUS_SIGNING_IN)
        return tr("connecting\xE2\x80\xA6");
    return tr("offline");
}

static const char *side_subtitle(const ui_state_t *st)
{
    if (st->recording)
        return tr("listening\xE2\x80\xA6");
    if (st->signin_active)
        return tr("side chat");
    if (st->connected && st->status == MUSE_STATUS_THINKING)
        return tr("is responding\xE2\x80\xA6");
    if (st->connected)
        return tr("side chat");
    return status_subtitle(st);
}

// Battery indicator in the free strip at the top-right of the top screen:
// a small rounded battery glyph filled to the PTMU level (0..5), the
// percentage readout to its left and a bolt while charging. Hidden when the
// level is unknown (PTMU unavailable or not polled yet).
static void draw_battery(const ui_state_t *st)
{
    if (st->battery_level < 0)
        return;
    int lvl = st->battery_level;
    if (lvl > 5)
        lvl = 5;
    int charging = st->battery_charging ? 1 : 0;
    char txt[8];
    snprintf(txt, sizeof(txt), "%d%%", lvl * 20);

    float right = top_w() - (ui_portrait() ? 10.0f : 14.0f);
    float body_w = 20.0f, body_h = 10.0f, nub_w = 2.0f;
    float ix = right - body_w - nub_w - 0.5f;
    float iy = ui_portrait() ? 1.0f : 2.0f;

    u32 fill;
    if (charging)
        fill = COL_ACCENT;
    else if (lvl <= 1)
        fill = COL_ERROR;
    else if (lvl == 2)
        fill = COL_AMBER;
    else
        fill = COL_GREEN;

    // terminal nub, outline and inner well
    rrect(ix + body_w + 0.5f, iy + body_h / 2 - 2.2f, nub_w, 4.4f, 1.0f, COL_DIM2);
    rrect(ix, iy, body_w, body_h, 3.0f, COL_DIM2);
    rrect(ix + 1.0f, iy + 1.0f, body_w - 2.0f, body_h - 2.0f, 2.0f, COL_SURFACE);

    // charge bars: one fifth of the interior per PTMU level
    float in_x = ix + 2.0f, in_y = iy + 2.0f;
    float in_w = body_w - 4.0f, in_h = body_h - 4.0f;
    if (lvl > 0) {
        rrect(in_x, in_y, in_w * (float)lvl / 5.0f, in_h, 1.0f, fill);
    } else if (charging) {
        rrect(in_x, in_y, 2.0f, in_h, 0.9f, fill);
    }

    // percent readout left of the glyph (a small bolt sits between them while
    // charging)
    float tw = text_w(F_SMALL, txt);
    float tx = ix - 4.0f - (charging ? 7.5f : 0.0f) - tw;
    u32 tcol = (!charging && lvl <= 1) ? COL_ERROR : COL_DIM;
    text_draw(F_SMALL, tx, 0.0f, tcol, 1.0f, txt);

    if (charging) {
        float bx = ix - 7.6f, cy = iy + body_h / 2.0f;
        capsule(bx + 1.6f, cy - 3.4f, bx - 1.4f, cy + 0.1f, 0.95f, COL_ACCENT);
        capsule(bx - 1.4f, cy, bx + 1.4f, cy, 0.95f, COL_ACCENT);
        capsule(bx + 1.4f, cy - 0.1f, bx - 1.6f, cy + 3.4f, 0.95f, COL_ACCENT);
    }
}

static void draw_top_header(const ui_state_t *st, unsigned now_ms)
{
    int side = s_chat_is_side;
    const char *sub = side ? side_subtitle(st) : status_subtitle(st);
    float W = top_w();
    // Side chat titles share the card with the logo/status pills, so cap the
    // title width and ellipsize; "Muse" always fits untouched.
    float max_tw;
    if (ui_portrait()) {
        max_tw = W - 16.0f - 60.0f;
    } else {
        // Landscape: the centred card must stop short of the status pill.
        float pill_w = status_pill_width(st);
        float card_max = 2.0f * ((W - 14.0f - pill_w - 6.0f) - W / 2.0f);
        if (card_max < 110.0f)
            card_max = 110.0f;
        if (card_max > W - 16.0f)
            card_max = W - 16.0f;
        max_tw = card_max - 60.0f;
    }
    char title_buf[128];
    const char *raw_title = side ? s_chat_title : (st->assistant[0] ? st->assistant : "Muse");
    float mw = fit_text(F_HEAD, raw_title, max_tw, title_buf, sizeof(title_buf));
    float sw = text_w(F_SMALL, sub);
    u32 sub_col = (side && st->connected) ? COL_ACCENT_DEEP : COL_DIM;
    // +60 keeps the subtitle clear of the rounded bottom corners.
    float w = (sw > mw ? sw : mw) + 60;
    if (w < 110)
        w = 110;

    if (ui_portrait()) {
        // Narrow portrait header: logo pill and status pill share the top row,
        // the "Muse" card sits centred underneath with Jolly's face on its rim.
        draw_logo_pill(26, 27, 15);
        draw_status_pill(st, now_ms);
        if (w > W - 16)
            w = W - 16;
        float h = 56;
        float x = (W - w) / 2, y = 52;
        soft_shadow(x, y, w, h, 18);
        rrect(x, y, w, h, 18, COL_SURFACE);
        draw_jolly_face(W / 2, 50, 15, now_ms);
        text_centered(F_HEAD, W / 2, 63, COL_TEXT, 1.0f, title_buf);
        text_centered(F_SMALL, W / 2, 86, sub_col, 1.0f, sub);
        return;
    }

    // Landscape: logo pill left, avatar card centre, status pill right.
    draw_logo_pill(31, 30, 17);
    float h = 56;
    float x = (W - w) / 2, y = 24;
    soft_shadow(x, y, w, h, 18);
    rrect(x, y, w, h, 18, COL_SURFACE);
    draw_jolly_face(W / 2, 22, 15, now_ms);
    text_centered(F_HEAD, W / 2, 35, COL_TEXT, 1.0f, title_buf);
    text_centered(F_SMALL, W / 2, 58, sub_col, 1.0f, sub);
    draw_status_pill(st, now_ms);
}

static const char *setup_titles[] = {"Pair with Muse","Connect over LAN","Use SD card"};
static const char *setup_hints[] = {"Muse app + Linux helper","Encrypted session transfer","Read a file from /paises-muse/"};

static void setup_qr(const setup_view *v)
{
    // Version 4-M holds 62 bytes. Retain four blank modules on every side.
    static QRCode qr;
    static uint8_t modules[160];
    static char last[64];
    if (!v) {
        memset(last,0,sizeof last);
        memset(modules,0,sizeof modules);
        return;
    }
    if (strlen(v->qr)<32) return;
    if (strcmp(last,v->qr)) {
        if (qrcode_initText(&qr,modules,4,ECC_MEDIUM,v->qr)) return;
        strcpy(last,v->qr);
    }
    int left=ui_portrait()?17:8, top=ui_portrait()?22:17;
    rect(left,top,205,205,COL_SURFACE);
    for (int y=0;y<qr.size;y++) {
        for (int x=0;x<qr.size;) {
            if (!qrcode_getModule(&qr,x,y)) { x++; continue; }
            int start=x++;
            while (x<qr.size && qrcode_getModule(&qr,x,y)) x++;
            rect(left+(4+start)*5,top+(4+y)*5,(x-start)*5,5,COL_INK);
        }
    }
    float mid=ui_portrait()?120:302, y=ui_portrait()?238:47;
    text_centered(F_HEAD,mid,y,COL_INK,1,tr("Scan in helper"));
    text_centered(F_SMALL,mid,y+29,COL_DIM,1,tr("Or enter this IP and key"));
    text_centered(F_BOLD,mid,y+50,COL_ACCENT_DEEP,1,v->ip);
    char part[17];
    for (int i=0;i<2;i++) {
        snprintf(part,sizeof part,"%.16s",v->qr+strlen(v->qr)-32+16*i);
        text_centered(F_BOLD,mid,y+76+i*18,COL_INK,1,part);
    }
    char timeout[48];
    snprintf(timeout,sizeof timeout,tr("Private   •   %u:%02u left"),v->seconds/60,v->seconds%60);
    text_centered(F_SMALL,mid,y+127,COL_DIM,1,timeout);
}

static void draw_top_signin(const ui_state_t *st,unsigned now_ms)
{
    (void)now_ms;
    const setup_view *v=&st->setup;
    float x=top_w()/2, y=ui_portrait()?158:94;
    if (v->screen==SETUP_CONFIRM) {
        text_centered(F_HEAD,x,y,COL_INK,1,tr("Check both screens"));
        text_centered(F_TITLE,x,y+33,COL_ACCENT_DEEP,1,v->code);
        text_centered(F_BODY,x,y+76,COL_TEXT,1,tr("Do the six digits match?"));
        char countdown[40];
        snprintf(countdown,sizeof countdown,tr("Expires in %u seconds"),v->seconds);
        text_centered(F_SMALL,x,y+103,COL_DIM,1,countdown);
        return;
    }
    if (v->screen==SETUP_CARD) {
        text_centered(F_HEAD,x,y,COL_INK,1,tr("SD card setup"));
        text_centered(F_BODY,x,y+32,COL_DIM,1,tr("Save your session value in"));
        text_centered(F_BOLD,x,y+57,COL_ACCENT_DEEP,1,"/paises-muse/once.txt");
        text_centered(F_SMALL,x,y+80,COL_DIM,1,tr("Use cookie.txt to stay signed in."));
    } else {
        text_centered(F_TITLE,x,y,COL_INK,1,tr("Welcome to Muse"));
        const char *desc[][2]={
            {"Approve in the Muse app","using a Linux Bluetooth helper."},
            {"Send your session securely","from the companion on Wi-Fi."},
            {"Load a saved Muse session","from your SD card."}
        };
        text_centered(F_BODY,x,y+41,COL_TEXT,1,tr(desc[v->option][0]));
        text_centered(F_BODY,x,y+62,COL_TEXT,1,tr(desc[v->option][1]));
        if (!*st->error) text_centered(F_SMALL,x,y+99,COL_DIM,1,tr("Choose a method below"));
    }
    if (*st->error) {
        char line[128];
        fit_text(F_SMALL,st->error,top_w()-12,line,sizeof line);
        text_centered(F_SMALL,x,y+111,COL_RED,1,line);
    }
}

static float setup_y(void) { return (bot_h()-240)/2; }

static void draw_setup_menu(const setup_view *v)
{
    float w=bot_w(), x=w/2, y=setup_y();
    if (v->screen==SETUP_MENU) {
        text_draw(F_HEAD,16,y+7,COL_INK,1,tr("Sign in"));
        for (int i=0;i<3;i++) {
            float top=y+38+i*57;
            int selected=v->option==i;
            rrect(12,top,w-24,51,12,selected ? COL_ACCENT_DEEP : COL_SURFACE);
            text_draw(F_BOLD,26,top+7,selected?COL_SURFACE:COL_INK,1,tr(setup_titles[i]));
            text_draw(F_SMALL,26,top+27,selected?COL_SURFACE:COL_DIM,1,tr(setup_hints[i]));
            text_draw(F_HEAD,w-40,top+14,selected?COL_SURFACE:COL_ACCENT_DEEP,1,"→");
        }
        text_centered(F_SMALL,x,y+217,COL_DIM,1,tr("Tap a method or press A"));
        return;
    }
    text_centered(F_HEAD,x,y+13,COL_INK,1,tr(setup_titles[v->option]));
    if (v->screen==SETUP_WAIT) {
        const char *steps[2][4]={
            {"Run companion.py pair on Linux.","Approve in Muse > Devices.","Scan above with the helper","or enter the IP and key."},
            {"Open companion.html or run","companion.py lan on your device.","Scan or enter the IP and key.","Send your own session value."}
        };
        for (int i=0;i<4;i++)
            text_centered(F_BOLD,x,y+50+i*23,COL_TEXT,1,tr(steps[v->option][i]));
        text_centered(F_SMALL,x,y+156,COL_DIM,1,tr("Use the same private Wi-Fi."));
    } else {
        int card=v->screen==SETUP_CARD;
        int lan=v->option==SETUP_LAN;
        text_centered(F_BODY,x,y+51,COL_TEXT,1,card?tr("Keep the SD card private."):
                      lan?tr("Choose how long to sign in."):tr("Save pairing on this SD card?"));
        text_centered(F_SMALL,x,y+75,COL_DIM,1,card?tr("Check the file before continuing."):
                      tr("Only accept if the codes match."));
        rrect(16,y+102,w-32,37,12,COL_ACCENT_DEEP);
        text_centered(F_BOLD,x,y+112,COL_SURFACE,1,card?tr("A   Check SD card"):
                      lan?tr("A   This launch only"):tr("A   Save and connect"));
        if (lan) {
            rrect(16,y+146,w-32,34,12,COL_SURFACE);
            text_centered(F_BOLD,x,y+154,COL_ACCENT_DEEP,1,tr("X   Save on SD card"));
        }
    }
    rrect(16,y+189,w-32,36,12,COL_SURFACE2);
    text_centered(F_BOLD,x,y+198,COL_INK,1,tr("B   Back"));
}

// Return a menu index or an action. Ignore touches outside a rendered target.
int ui_setup_tap(const setup_view *v,int px,int py)
{
    int x=s_rot==ROT_CW?239-py:s_rot==ROT_CCW?py:px;
    int y=(s_rot==ROT_CW?px:s_rot==ROT_CCW?319-px:py)-(int)setup_y();
    int inset=v->screen==SETUP_MENU?12:16;
    if (x<inset || x>=bot_w()-inset) return -1;
    if (v->screen==SETUP_MENU) {
        for (int i=0;i<3;i++) if (y>=38+57*i && y<89+57*i) return i;
    } else {
        if (y>=189 && y<225) return 3;
        if (v->screen!=SETUP_WAIT && y>=102 && y<139) return 4;
        if (v->screen==SETUP_CONFIRM && v->option==SETUP_LAN && y>=146 && y<180) return 5;
    }
    return -1;
}

static void draw_top_home(const ui_state_t *st, unsigned now_ms)
{
    int thinking = st->connected && (st->status == MUSE_STATUS_THINKING || s_chat_loading);
    int active = thinking || st->recording || st->speaking;
    int pt = ui_portrait();
    float cx = top_w() / 2;
    // Portrait has the full 400 px height: bigger Jolly, text block below it.
    draw_jolly(cx, pt ? 208.0f : 121.0f, pt ? 100.0f : 74.0f, now_ms, active, !active);

    text_centered(F_TITLE, cx, pt ? 272.0f : 164.0f, COL_TEXT, 1.0f, st->assistant[0] ? st->assistant : "Muse");

    if (st->error[0] && !st->connected) {
        char lines[MAX_WRAP][WRAP_LINE_BYTES];
        int n = wrap_text(F_BODY, st->error, pt ? 216.0f : 300.0f, lines, pt ? 3 : 2);
        float y = pt ? 310.0f : 196.0f;
        for (int i = 0; i < n; i++) {
            text_centered(F_BODY, cx, y, COL_ERROR, 1.0f, lines[i]);
            y += font_lh(F_BODY) + 1;
        }
    } else {
        text_centered(F_SMALL, cx, pt ? 310.0f : 196.0f, COL_DIM, 1.0f, tr("for Nintendo 3DS"));

        const char *hint = NULL;
        char hint_buf[96];
        if (st->recording)
            hint = tr("Release to send  \xE2\x80\xA2  up to 30 s");
        else if (st->connected && !thinking)
            hint = pt ? (st->autorotate ? tr("Hold L/R to talk  \xE2\x80\xA2  Auto-rotate")
                                        : tr("Hold L/R to talk  \xE2\x80\xA2  SELECT rotates"))
                      : (st->autorotate ? tr("Press A to type  \xE2\x80\xA2  Hold L/R to talk  \xE2\x80\xA2  Auto-rotate")
                                        : tr("Press A to type  \xE2\x80\xA2  Hold L/R to talk  \xE2\x80\xA2  SELECT rotates"));
        else if (!st->connected && st->status == MUSE_STATUS_CONNECTING) {
            fit_text(F_SMALL, st->detail[0] ? st->detail : tr("Hang tight, this takes a few seconds"),
                     top_w() - 40.0f, hint_buf, sizeof(hint_buf));
            hint = hint_buf;
        } else if (!st->connected && st->have_cookie)
            hint = tr("X reconnect");
        else if (!st->connected)
            hint = tr("Press A to sign in");
        if (hint)
            text_centered(F_SMALL, cx, pt ? 336.0f : 216.0f, COL_DIM2, 1.0f, hint);
    }
}

// Turn the whole scene by 90 degrees with the citro2d view matrix: the UI is
// drawn in a portrait canvas (240 wide) and rotated onto the physical
// landscape screen. For ROT_CW the content is turned counter-clockwise on the
// device's own screen, so it reads upright when the console is held turned
// clockwise. Portrait (p,q) maps to screen (x,y) as:
//   ROT_CW : x = q,           y = screen_h - p
//   ROT_CCW: x = screen_w - q, y = p
#define HALF_PI 1.57079633f
static void apply_view(int screen_w, int screen_h)
{
    C2D_ViewReset();
    if (s_rot == ROT_CW) {
        C2D_ViewTranslate(0.0f, (float)screen_h);
        C2D_ViewRotate(-HALF_PI);
    } else if (s_rot == ROT_CCW) {
        C2D_ViewTranslate((float)screen_w, 0.0f);
        C2D_ViewRotate(HALF_PI);
    }
}

static u32 charm_background(int background)
{
    switch (background) {
    case 1: return C2D_Color32(222, 238, 252, 255);
    case 2: return C2D_Color32(237, 224, 246, 255);
    default: return C2D_Color32(224, 241, 232, 255);
    }
}

static void draw_charm_top(const ui_state_t *st, unsigned now)
{
    float w = top_w(), h = top_h(), mid = w / 2;
    vgradient(0, 0, w, h, COL_WHITE, charm_background(st->background));
    draw_status_pill(st, now);
    draw_battery(st);
    float y = h * .48f;
    float size = ui_portrait() ? 156.0f : 126.0f;
    float motion = st->speaking && st->mascot != UI_MASCOT_CARTOLA ?
                   13.0f * sqrtf(st->speech_level) : 0;
    u32 accent = st->recording ? COL_RED : COL_ACCENT_DEEP;
    circle(mid, y, size * .56f + motion * .23f, col_a(accent, 34));
    circle(mid, y, size * .51f, col_a(COL_WHITE, 170));
    draw_jolly(mid, y - motion * .35f, size + motion, now,
               st->recording || st->speaking || st->status == MUSE_STATUS_THINKING,
               !st->recording && !st->speaking);
    char name[64];
    fit_text(F_HEAD, st->assistant[0] ? st->assistant : "Muse", w - 24, name, sizeof name);
    text_centered(F_HEAD, mid, h * .80f, COL_INK, 1, name);
}

static float settings_row_y(void) { return ui_portrait() ? 47.0f : 35.0f; }
static float settings_pitch(void) { return ui_portrait() ? 24.0f : 17.0f; }

static void draw_settings(const ui_state_t *st, unsigned now)
{
    char volume[16];
    snprintf(volume, sizeof volume, "%d%%", st->volume);
    const char *labels[] = {"Mode", "Language", "Volume", "Captions", "Mascot",
                            "Assistant name", "Background", "Talk buttons", "Sync Muse avatar", "Disconnect account"};
    const char *modes[] = {"Conversation", "Charm", "Continuous"};
    const char *colors[] = {"Mint", "Blue", "Lilac"};
    const char *buttons[] = {"L / R", "L", "R"};
    const char *mascots[] = {"Muse account", "SD card", "Default", "Pixel top hat"};
    const char *values[] = {tr(modes[st->mode]), st->english ? "English" : "Português (BR)", volume,
        tr(st->captions ? "On" : "Off"), tr(mascots[st->mascot]),
        st->assistant[0] ? st->assistant : "Muse", tr(colors[st->background]), buttons[st->talk_keys], "", ""};
    float w = bot_w(), pitch = settings_pitch();
    text_draw(F_HEAD, 12, 8, COL_INK, 1, tr("Settings"));
    for (int i = 0; i < UI_SETTING_COUNT; i++) {
        float y = settings_row_y() + i * pitch;
        if (i == st->setting_row) rrect(8, y, w - 16, pitch, 5, COL_SURFACE2);
        char value[64];
        fit_text(F_SMALL, values[i], w * .43f, value, sizeof value);
        const char *label = i == UI_SETTING_LOGOUT && st->confirm_logout ?
                            "Confirm disconnect" : labels[i];
        text_draw(F_SMALL, 14, y + 2, COL_INK, 1, tr(label));
        text_draw(F_SMALL, w - 14 - text_w(F_SMALL, value), y + 2, COL_ACCENT_DEEP, 1, value);
    }
    const char *footer = (s_toast[0] && (int32_t)(s_toast_until - now) > 0) ?
                         s_toast : tr("A change   B back");
    text_centered(F_SMALL, w / 2, bot_h() - 24, COL_DIM, 1, footer);
}

static float charm_talk_top(void) { return bot_h() * .43f; }
static float charm_nav_top(void) { return bot_h() - 53.0f; }

static void draw_charm_bottom(const ui_state_t *st, unsigned now)
{
    float w = bot_w(), mid = w / 2;
    float y = charm_talk_top();
    if (st->captions && (s_stream_len || s_hist_n)) {
        const char *caption = s_stream_len ? s_stream : s_hist[s_hist_n - 1];
        char lines[4][WRAP_LINE_BYTES];
        int count = wrap_text(F_SMALL, caption, w - 35, lines, 4);
        for (int i = 0; i < count; i++)
            text_centered(F_SMALL, mid, 16 + i * 15, COL_INK, 1, lines[i]);
    } else {
        const char *mode = st->mode == UI_CONTINUOUS ? "Continuous" : "Charm";
        text_centered(F_BOLD, mid, 22, COL_DIM, 1, tr(mode));
        const char *hint = st->connected ?
            (st->mode == UI_CONTINUOUS ? (st->continuous ? "A stops continuous mode" : "A starts continuous mode") : "Hold L or R") :
            "X reconnect";
        if (st->mode == UI_CHARM && st->connected && st->talk_keys)
            hint = st->talk_keys == 1 ? "Hold L" : "Hold R";
        text_centered(F_SMALL, mid, 46, COL_DIM, 1, tr(hint));
    }
    if (st->error[0] && !st->connected) {
        char line[96];
        fit_text(F_SMALL, st->error, w - 28, line, sizeof line);
        text_centered(F_SMALL, mid, y - 17, COL_RED, 1, line);
    }
    u32 fill = st->recording ? C2D_Color32(166, 42, 61, 255) :
               st->connected ? COL_ACCENT_DEEP : COL_DIM;
    rrect(14, y, w - 28, 55, 18, fill);
    const char *action = st->recording ? (st->continuous ? "Microphone on" : "Release to send") :
                         st->speaking || st->loading_audio ? "Stop reply" : "Hold to talk";
    text_centered(F_BOLD, mid, y + 17, COL_WHITE, 1, tr(action));
    if (st->recording) {
        float bar = fminf(1.0f, st->record_level * 3.0f) * (w - 80);
        if (bar > 1) rrect(40, y + 39, bar, 3, 1, COL_WHITE);
    }
    float bottom = charm_nav_top();
    rrect(14, bottom, mid - 20, 36, 11, COL_SURFACE2);
    rrect(mid + 6, bottom, mid - 20, 36, 11, COL_SURFACE2);
    text_centered(F_SMALL, (mid + 8) / 2, bottom + 10, COL_INK, 1, tr("Chats"));
    text_centered(F_SMALL, mid + (mid - 8) / 2, bottom + 10, COL_INK, 1, tr("Settings"));
    if (s_toast[0] && (int32_t)(s_toast_until - now) > 0)
        text_centered(F_SMALL, mid, bottom - 19, COL_INK, 1, s_toast);
}

static void draw_top(const ui_state_t *st, unsigned now_ms)
{
    C2D_TargetClear(s_top, COL_BG_TOP2);
    C2D_SceneBegin(s_top);
    apply_view(TOP_W, TOP_H);
    vgradient(0, 0, top_w(), top_h(), COL_BG_TOP, COL_BG_TOP2);

    if (reading[0] && !st->signin_active && !st->settings) { draw_reader(); return; }
    if (st->signin_active && st->setup.screen==SETUP_WAIT) { setup_qr(&st->setup); return; }
    setup_qr(NULL); // Discard cached modules and key as soon as setup closes.
    if (st->settings || (!st->signin_active && st->mode != UI_CONVERSATION)) {
        draw_charm_top(st, now_ms);
        return;
    }
    draw_top_header(st, now_ms);
    draw_battery(st);
    if (st->signin_active)
        draw_top_signin(st, now_ms);
    else
        draw_top_home(st, now_ms);
}

// ---------------------------------------------------------------------------
// bottom screen: chat
// ---------------------------------------------------------------------------

#define BUBBLE_PADX 11.0f
#define BUBBLE_PADY 8.0f
#define BUBBLE_R 16.0f
#define MSG_GAP 5.0f

static float bubble_text_width(int role)
{
    (void)role;
    // landscape: 232 px of text; portrait (240 wide): 196 px
    return bot_w() - (ui_portrait() ? 44.0f : 88.0f);
}

static float measure_bubble(int index,int role,const char *text)
{
    line_index *idx=&cached[index];
    index_lines(idx,F_BODY,text,(int)bubble_text_width(role));
    return idx->count*font_lh(F_BODY)+2*BUBBLE_PADY;
}

static void ui_layout(void)
{
    if (s_layout_ver == s_ver)
        return;
    s_layout_ver = s_ver;
    float total = 0;
    for (int i = 0; i < s_hist_n; i++) {
        s_msg_h[i] = measure_bubble(i,s_hist_role[i],s_hist[i]) + MSG_GAP;
        total += s_msg_h[i];
    }
    if (s_stream_on) {
        if (s_stream_len > 0) {
            s_stream_h = measure_bubble(MAX_HIST,1,s_stream) + MSG_GAP;
        } else if (s_stream_waiting) {
            s_stream_h = 30 + MSG_GAP;
        } else {
            s_stream_h = 0;
        }
        total += s_stream_h;
    } else {
        s_stream_h = 0;
    }
    if (s_rec_on) {
        s_rec_h = 34.0f + MSG_GAP;
        total += s_rec_h;
    } else {
        s_rec_h = 0;
    }
    s_total_h = total;
    s_scroll_max = total > chat_view_h()-choice_height ? total - chat_view_h()+choice_height + 6 : 0;
    if (s_scroll_up > s_scroll_max)
        s_scroll_up = s_scroll_max;
}

static void draw_bubble(int index,int role,const char *text,float top)
{
    line_index *idx=&cached[index];
    float bh=measure_bubble(index,role,text);
    float lh=font_lh(F_BODY);
    float w=idx->widest+2*BUBBLE_PADX+2;
    float x;
    u32 bg;
    if (role == 0) {
        // user: right-aligned pale Muse blue bubble, dark text (app style)
        x = bot_w() - 10 - w;
        bg = COL_USER;
    } else {
        // Muse: left-aligned light gray bubble, no avatar or label (app style)
        x = 10;
        bg = COL_BUBBLE;
    }
    if (index<MAX_HIST) {
        hit_top[index]=top;
        hit_left[index]=x;
        hit_right[index]=x+w;
    }
    float y0=fmaxf(top,-BUBBLE_R),y1=fminf(top+bh,chat_view_h()+BUBBLE_R);
    rrect(x,y0,w,y1-y0,BUBBLE_R,bg);
    float ty=top+BUBBLE_PADY;
    int first=ty<0?(int)(-ty/lh):0;
    for (int i=first;i<idx->count && ty+i*lh<chat_view_h();i++)
        draw_line(idx,i,text,F_BODY,x+BUBBLE_PADX,ty+i*lh);
}

static void draw_typing_bubble(float top, unsigned now_ms)
{
    float x = 10;
    float w = 52, h = 30;
    rrect(x, top, w, h, 15, COL_BUBBLE);
    for (int i = 0; i < 3; i++) {
        float ph = sinf((float)(now_ms%600000u) / 180.0f - i * 0.9f);
        u8 al = (u8)(80 + 130 * (ph * 0.5f + 0.5f));
        circle(x + 16 + i * 10, top + h / 2, 3.0f, col_a(COL_DIM2, al));
    }
}

// Live push-to-talk indicator on the user side of the chat: pulsing red dot,
// "Listening" with animated dots, level bars and the elapsed time. It is
// transient (not in the history) and becomes the "Voice note" bubble on
// release.
static void draw_recording_bubble(float top, unsigned now_ms)
{
    float w = 162, h = 34;
    float x = bot_w() - 10 - w;
    rrect(x, top, w, h, 17, COL_USER);

    float pulse = 0.5f + 0.5f * sinf((float)(now_ms%600000u) / 220.0f);
    circle(x + 16, top + h / 2, 7.0f, col_a(COL_RED, (u8)(45 + 55 * pulse)));
    circle(x + 16, top + h / 2, 4.0f, COL_RED);

    text_draw(F_BOLD, x + 27, top + (h - font_lh(F_BOLD)) / 2 + 0.5f, COL_TEXT, 1.0f, tr("Listening"));
    float dx = x + 27 + text_w(F_BOLD, tr("Listening")) + 4;
    for (int i = 0; i < 3; i++) {
        float ph = sinf((float)(now_ms%600000u) / 200.0f - i * 0.8f);
        u8 al = (u8)(80 + 150 * (ph * 0.5f + 0.5f));
        circle(dx + i * 6, top + h / 2, 2.0f, col_a(COL_TEXT, al));
    }

    float bx = x + 106, cy = top + h / 2;
    for (int i = 0; i < 4; i++) {
        float wig = 0.25f + 0.25f * sinf((float)(now_ms%600000u) / 150.0f + i * 1.3f);
        float lv = s_rec_level * (0.75f + 0.25f * wig) + wig * 0.3f;
        if (lv > 1.0f)
            lv = 1.0f;
        float bh = 4.0f + lv * 14.0f;
        rrect(bx + i * 6.0f, cy - bh / 2, 3.5f, bh, 1.75f, COL_ACCENT_DEEP);
    }

    char label[16];
    unsigned secs = s_rec_ms / 1000u;
    if (secs > 99)
        secs = 99;
    snprintf(label, sizeof(label), "%u:%02u", secs / 60u, secs % 60u);
    float tw = text_w(F_SMALL, label);
    text_draw(F_SMALL, x + w - tw - 10, top + (h - font_lh(F_SMALL)) / 2, COL_DIM, 1.0f, label);
}

// Input pill geometry (shared by draw_input_bar and the touch hit test).
#define INPUT_PAD_X 8.0f
#define INPUT_BAR_GAP 2.0f
#define INPUT_BAR_H 30.0f

// Right-hand chips on the input pill ("B chats" / "L/R talk"): shared by the
// painter and the touch hit test so what is drawn is exactly what is tappable.
typedef struct { float x, w; } input_chip_t;
typedef struct { input_chip_t chats, talk; int have_chats, have_talk; } input_chips_t;

static void input_chip_layout(input_chips_t *c)
{
    float px = INPUT_PAD_X, pw = bot_w() - INPUT_PAD_X * 2.0f;
    float text_end = px + 34.0f + text_w(F_BODY, tr("Message"));
    float right = px + pw - 8.0f;
    float wc = text_w(F_SMALL, tr("B chats")) + 14.0f;
    float wt = text_w(F_SMALL, tr("L/R talk")) + 14.0f;
    c->have_chats = c->have_talk = 0;
    c->talk.x = right - wt;
    c->talk.w = wt;
    c->chats.x = c->talk.x - 4.0f - wc;
    c->chats.w = wc;
    if (c->chats.x >= text_end + 4.0f) {
        c->have_chats = 1;
        c->have_talk = 1;
    } else {
        // Not enough room for both: fall back to the "B chats" chip alone.
        c->talk.x = 0;
        c->talk.w = 0;
        c->chats.x = right - wc;
        if (c->chats.x >= text_end + 4.0f)
            c->have_chats = 1;
    }
}

static void draw_input_bar(const ui_state_t *st, unsigned now_ms)
{
    float px = INPUT_PAD_X, py = chat_view_h() + INPUT_BAR_GAP;
    float pw = bot_w() - INPUT_PAD_X * 2.0f, ph = INPUT_BAR_H;

    // floating white input pill with soft shadow (slightly shaded while held)
    soft_shadow(px, py, pw, ph, 15);
    rrect(px, py, pw, ph, 15, s_touch_input ? COL_SURFACE2 : COL_SURFACE);

    if (st->recording) {
        // live recording pill: pulsing red dot, "Listening…", release hint
        float pulse = 0.5f + 0.5f * sinf((float)(now_ms%600000u) / 220.0f);
        circle(px + 17, py + ph / 2, 7.5f, col_a(COL_RED, (u8)(50 + 50 * pulse)));
        circle(px + 17, py + ph / 2, 4.2f, COL_RED);
        text_draw(F_BODY, px + 34, py + (ph - font_lh(F_BODY)) / 2, COL_TEXT, 1.0f,
                  tr("Listening\xE2\x80\xA6"));
        float rw = text_w(F_SMALL, tr("B cancels"));
        text_draw(F_SMALL, px + pw - rw - 12, py + (ph - font_lh(F_SMALL)) / 2, COL_DIM, 1.0f,
                  tr("B cancels"));
        return;
    }

    const char *hint;
    u32 hint_col;
    if (st->signin_active) {
        hint = tr("Check SD card");
        hint_col = COL_DIM;
    } else if (!st->connected) {
        hint = st->have_cookie ? tr("Offline \xE2\x80\x94 X to reconnect") : tr("Press A to sign in");
        hint_col = COL_DIM;
    } else {
        hint = tr("Message"); // placeholder, like the app's input pill
        hint_col = COL_DIM2;
    }

    // key badge (neutral circle with dark "A")
    circle(px + 17, py + ph / 2, 9.5f, COL_SURFACE2);
    float kw = text_w(F_BOLD, "A");
    text_draw(F_BOLD, px + 17 - kw / 2, py + ph / 2 - font_lh(F_BOLD) / 2 + 0.5f, COL_TEXT, 1.0f, "A");
    text_draw(F_BODY, px + 34, py + (ph - font_lh(F_BODY)) / 2, hint_col, 1.0f, hint);

    if (st->connected) {
        input_chips_t ch;
        input_chip_layout(&ch);
        float cy = py + (ph - 22.0f) / 2.0f;
        if (ch.have_chats) {
            int act = s_touch_chats;
            rrect(ch.chats.x, cy, ch.chats.w, 22.0f, 11.0f, act ? COL_ACCENT : COL_SURFACE2);
            text_centered(F_SMALL, ch.chats.x + ch.chats.w / 2.0f,
                          cy + (22.0f - font_lh(F_SMALL)) / 2.0f,
                          act ? COL_WHITE : COL_DIM, 1.0f, tr("B chats"));
        }
        if (ch.have_talk) {
            int act = s_touch_talk;
            rrect(ch.talk.x, cy, ch.talk.w, 22.0f, 11.0f, act ? COL_ACCENT : COL_SURFACE2);
            text_centered(F_SMALL, ch.talk.x + ch.talk.w / 2.0f,
                          cy + (22.0f - font_lh(F_SMALL)) / 2.0f,
                          act ? COL_WHITE : COL_DIM, 1.0f, tr("L/R talk"));
        }
    }
}

// Soft fade from the background colour at the top edge down to transparent, so
// bubble text scrolling under the floating "Newest" chip dissolves instead of
// colliding with it.
static void top_scrim(float h)
{
    u32 solid = COL_BG_BOT;
    u32 clear = col_a(COL_BG_BOT, 0);
    C2D_DrawRectangle(0, 0, s_z, bot_w(), h, solid, solid, clear, clear);
}

static void draw_newest_chip(unsigned now_ms)
{
    (void)now_ms;
    float w = 82, h = 22;
    float x = bot_w() - w - 10, y = 8;
    soft_shadow(x, y, w, h, 11);
    rrect(x, y, w, h, 11, COL_SURFACE);
    text_centered(F_BOLD, x + w / 2, y + (h - font_lh(F_BOLD)) / 2 + 0.5f, COL_TEXT, 1.0f, tr("Newest \xE2\x96\xBC"));
}

// Floating pill at the top-left of the chat naming the active side chat.
static void draw_side_chip(void)
{
    float pill_max = bot_w() - 108.0f; // leave room for the "Newest" chip
    if (pill_max < 64.0f)
        pill_max = 64.0f;
    float max_tw = pill_max - 30.0f;
    char buf[128];
    const char *raw = s_chat_is_new ? tr("New side chat") : s_chat_title;
    float tw = fit_text(F_BOLD, raw, max_tw, buf, sizeof(buf));
    float w = tw + 30.0f, h = 22.0f;
    float x = 10.0f, y = 8.0f;
    soft_shadow(x, y, w, h, 11);
    rrect(x, y, w, h, 11, COL_SURFACE);
    circle(x + 12.0f, y + h / 2, 3.2f, COL_ACCENT);
    text_draw(F_BOLD, x + 20.0f, y + (h - font_lh(F_BOLD)) / 2 + 0.5f, COL_TEXT, 1.0f, buf);
}

static void draw_empty_state(const ui_state_t *st, unsigned now_ms)
{
    int pt = ui_portrait();
    float cx = bot_w() / 2;
    int thinking = st->connected && (st->status == MUSE_STATUS_THINKING || s_chat_loading);
    draw_jolly(cx, pt ? 108.0f : 87.0f, pt ? 56.0f : 48.0f, now_ms, thinking, !thinking);

    const char *title;
    const char *sub;
    char sub_buf[96];
    u32 sub_col = COL_DIM2;
    if (st->signin_active) {
        title = tr("Waiting for sign-in");
        sub = tr("Press A after copying the file");
    } else if (st->connected && s_chat_loading) {
        title = tr("Loading chat");
        sub = tr("Fetching the conversation\xE2\x80\xA6");
    } else if (st->connected && s_chat_is_new) {
        title = tr("New side chat");
        sub = tr("Type a message to start it");
    } else if (st->connected) {
        title = tr("Say hi to Muse");
        sub = tr("Press A to type, hold L/R to talk");
    } else if (st->status == MUSE_STATUS_CONNECTING) {
        title = tr("Connecting");
        fit_text(F_SMALL, st->detail[0] ? st->detail : tr("Hang tight, this takes a few seconds"),
                 bot_w() - 30.0f, sub_buf, sizeof(sub_buf));
        sub = sub_buf;
    } else if (st->error[0]) {
        title = tr("Offline");
        sub = tr("Check the message on the top screen");
    } else {
        title = tr("Offline");
        sub = st->have_cookie ? tr("X reconnect") : tr("Press A to sign in");
    }
    text_centered(F_HEAD, cx, pt ? 154.0f : 122.0f, COL_TEXT, 1.0f, title);
    text_centered(F_SMALL, cx, pt ? 184.0f : 152.0f, sub_col, 1.0f, sub);
}

// Dark snackbar floating just above the input bar; fades out at the end.
static void draw_toast(unsigned now_ms)
{
    if (!s_toast[0])
        return;
    int32_t left = (int32_t)(s_toast_until - now_ms);
    if (left <= 0) {
        s_toast[0] = '\0';
        return;
    }
    u8 a = 255;
    if (left < 350)
        a = (u8)(255 * left / 350);
    float tw = text_w(F_BODY, s_toast);
    float w = tw + 28, h = 28;
    float x = (bot_w() - w) / 2;
    float y = chat_view_h() - h - 4;
    soft_shadow(x, y, w, h, 14);
    rrect(x, y, w, h, 14, col_a(COL_INK, (u8)(236 * a / 255)));
    text_draw(F_BODY, x + 14, y + (h - font_lh(F_BODY)) / 2, col_a(COL_WHITE, a), 1.0f, s_toast);
}

// One row of the chat picker: icon badge, title (ellipsized) and a right-hand
// marker ("Current" label, unread dot or pin dot).
static void draw_chat_row(const ui_chat_item_t *it, float x, float y, float w, int selected)
{
    float h = PICK_ROW_H;
    if (selected) {
        soft_shadow(x, y, w, h, 16);
        rrect(x - 1.5f, y - 1.5f, w + 3.0f, h + 3.0f, 17.5f, COL_ACCENT);
        rrect(x, y, w, h, 16, COL_SURFACE);
    } else {
        rrect(x, y, w, h, 16, COL_LINE);
        rrect(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, 15, COL_SURFACE);
    }

    float bcx = x + 18.0f, bcy = y + h / 2;
    const char *label;
    int font;
    u32 tcol = COL_TEXT;
    if (it->is_new) {
        circle(bcx, bcy, 10.0f, COL_ACCENT);
        float pw = text_w(F_BOLD, "+");
        text_draw(F_BOLD, bcx - pw / 2, bcy - font_lh(F_BOLD) / 2 + 0.5f, COL_WHITE, 1.0f, "+");
        label = it->title[0] ? it->title : tr("New side chat");
        font = F_BOLD;
        tcol = COL_ACCENT_DEEP;
    } else if (it->is_main) {
        circle(bcx, bcy, 10.0f, COL_SURFACE2);
        float pw = text_w(F_BOLD, "M");
        text_draw(F_BOLD, bcx - pw / 2, bcy - font_lh(F_BOLD) / 2 + 0.5f, COL_TEXT, 1.0f, "M");
        label = it->title[0] ? it->title : tr("Main chat");
        font = F_BODY;
    } else {
        circle(bcx, bcy, 10.0f, COL_USER);
        // little speech-bubble glyph
        rrect(bcx - 5.0f, bcy - 4.5f, 10.0f, 7.5f, 3.0f, COL_ACCENT_DEEP);
        circle(bcx - 3.0f, bcy + 3.4f, 1.8f, COL_ACCENT_DEEP);
        label = it->title[0] ? it->title : tr("Side chat");
        font = F_BODY;
    }

    float right_reserve = 8.0f;
    const char *tag = NULL;
    if (it->is_current) {
        tag = tr("Current");
        right_reserve = text_w(F_SMALL, tag) + 12.0f;
    } else if (it->unread > 0) {
        right_reserve = 20.0f;
    } else if (it->pinned) {
        right_reserve = 18.0f;
    }

    float tx = x + 34.0f;
    float maxw = w - 34.0f - right_reserve - 4.0f;
    if (maxw < 24.0f)
        maxw = 24.0f;
    char tbuf[128];
    fit_text(font, label, maxw, tbuf, sizeof(tbuf));
    text_draw(font, tx, y + (h - font_lh(font)) / 2.0f, tcol, 1.0f, tbuf);

    if (tag) {
        float tw2 = text_w(F_SMALL, tag);
        text_draw(F_SMALL, x + w - tw2 - 12.0f, y + (h - font_lh(F_SMALL)) / 2.0f, COL_ACCENT_DEEP, 1.0f, tag);
    } else if (it->unread > 0) {
        circle(x + w - 16.0f, y + h / 2, 4.0f, COL_ACCENT);
    } else if (it->pinned) {
        circle(x + w - 15.0f, y + h / 2, 3.0f, COL_AMBER);
    }
}

// Full-bottom chat picker sheet drawn over the chat while open.
static void draw_chat_picker(void)
{
    float W = bot_w(), H = bot_h();
    float list_y = picker_list_y();
    float view_h = picker_view_h();
    rect(0, 0, W, H, COL_BG_BOT);

    float ms = picker_max_scroll();
    if (s_chat_scroll > ms)
        s_chat_scroll = ms;
    if (s_chat_scroll < 0)
        s_chat_scroll = 0;

    for (int i = 0; i < s_chat_n; i++) {
        float ry = list_y + (float)i * PICK_PITCH - s_chat_scroll;
        // Only rows that fit fully between the header and footer bars: text is
        // drawn at a higher z than solid fills on hardware, so a half-clipped
        // row's text would show through the bars.
        if (ry < PICK_HEADER_H || ry + PICK_ROW_H > H - PICK_FOOTER_H)
            continue;
        draw_chat_row(&s_chats[i], PICK_PADX, ry, W - 2.0f * PICK_PADX, i == s_chat_sel);
    }

    // Thin scroll indicator when the list overflows the viewport.
    if (ms > 0.5f && s_chat_n > 0) {
        float content = (float)s_chat_n * PICK_PITCH;
        float th = view_h * (view_h / content);
        if (th < 14.0f)
            th = 14.0f;
        float ty = list_y + (view_h - th) * (s_chat_scroll / ms);
        rrect(W - 4.5f, ty, 2.5f, th, 1.25f, COL_LINE);
    }

    // Opaque header/footer bars clip any rows scrolling underneath them.
    rect(0, 0, W, PICK_HEADER_H - 1.0f, COL_BG_BOT);
    rect(0, PICK_HEADER_H - 1.0f, W, 1.0f, COL_LINE);
    text_draw(F_HEAD, 14.0f, (PICK_HEADER_H - font_lh(F_HEAD)) / 2.0f - 1.0f, COL_TEXT, 1.0f, tr("Chats"));
    const char *status = NULL;
    u32 status_col = COL_DIM2;
    if (s_chat_list_loading) {
        status = tr("Updating\xE2\x80\xA6");
    } else if (!s_chat_list_ok && s_chat_n > 0) {
        status = tr("Couldn't refresh");
        status_col = COL_ERROR;
    }
    if (status) {
        float lw = text_w(F_SMALL, status);
        text_draw(F_SMALL, W - lw - 14.0f, (PICK_HEADER_H - font_lh(F_SMALL)) / 2.0f, status_col, 1.0f, status);
    }

    float fy = H - PICK_FOOTER_H;
    rect(0, fy, W, PICK_FOOTER_H, COL_BG_BOT);
    rect(0, fy, W, 1.0f, COL_LINE);
    const char *hint = tr("A open  \xE2\x80\xA2  B back  \xE2\x80\xA2  Drag to scroll");
    if (text_w(F_SMALL, hint) > W - 16.0f)
        hint = tr("A open  \xE2\x80\xA2  B back");
    text_centered(F_SMALL, W / 2, fy + (PICK_FOOTER_H - font_lh(F_SMALL)) / 2.0f + 0.5f,
                  COL_DIM2, 1.0f, hint);

    if (s_chat_n == 0) {
        float cy = list_y + view_h / 2.0f;
        if (s_chat_list_loading) {
            text_centered(F_BODY, W / 2, cy - font_lh(F_BODY) / 2.0f, COL_DIM, 1.0f,
                          tr("Loading chats\xE2\x80\xA6"));
        } else if (!s_chat_list_ok) {
            text_centered(F_BOLD, W / 2, cy - 16.0f, COL_ERROR, 1.0f, tr("Couldn't load chats"));
            text_centered(F_SMALL, W / 2, cy + 6.0f, COL_DIM2, 1.0f,
                          tr("Check your connection and try again"));
        } else {
            text_centered(F_BODY, W / 2, cy - font_lh(F_BODY) / 2.0f, COL_DIM, 1.0f, tr("No chats yet"));
        }
    }
}

static void draw_bottom(const ui_state_t *st, unsigned now_ms)
{
    C2D_TargetClear(s_bottom, COL_BG_BOT);
    C2D_SceneBegin(s_bottom);
    apply_view(BOT_W, BOT_H);
    if (st->settings) { draw_settings(st, now_ms); return; }
    if (st->signin_active) { draw_setup_menu(&st->setup); return; }
    if (s_picker_open) {
        // Full-bottom sheet: draw only the picker so the chat underneath can't
        // bleed through (its text sits at a higher z than solid fills).
        draw_chat_picker();
        return;
    }
    rect(0, 0, bot_w(), bot_h(), COL_BG_BOT);
    if (st->mode != UI_CONVERSATION) { draw_charm_bottom(st, now_ms); return; }

    ui_layout();

    float view_h = chat_view_h()-choice_height;
    float y;
    // In a side chat the floating title chip occupies the top ~30 px, so
    // short conversations start below it instead of sliding underneath.
    float top_inset = s_chat_is_side ? 34.0f : 6.0f;
    if (s_total_h <= view_h - top_inset)
        y = s_chat_is_side ? 38.0f : 10.0f;
    else
        y = view_h - s_total_h + s_scroll_up;

    for (int i = 0; i < s_hist_n; i++) {
        float h = s_msg_h[i];
        if (y + h > 0 && y < view_h)
            draw_bubble(i,s_hist_role[i], s_hist[i], y);
        else hit_top[i]=-1000000;
        y += h;
    }
    if (s_stream_on) {
        if (s_stream_len > 0) {
            if (y + s_stream_h > 0 && y < view_h)
                draw_bubble(MAX_HIST,1, s_stream, y);
            y += s_stream_h;
        } else if (s_stream_waiting) {
            if (y + s_stream_h > 0 && y < view_h)
                draw_typing_bubble(y, now_ms);
            y += s_stream_h;
        }
    }
    if (s_rec_on) {
        if (y + s_rec_h > 0 && y < view_h)
            draw_recording_bubble(y, now_ms);
        y += s_rec_h;
    }

    if (s_hist_n == 0 && !s_stream_on && !s_rec_on)
        draw_empty_state(st, now_ms);

    // Chips, scrim and toast float above the messages: raise the layer so
    // their fills also cover bubble text (which otherwise sits above z = 0).
    s_z = 0.5f;
    int show_newest = s_scroll_up > 1.0f;
    if (show_newest || s_chat_is_side)
        top_scrim(40.0f);
    if (s_chat_is_side)
        draw_side_chip();
    if (show_newest)
        draw_newest_chip(now_ms);
    draw_toast(now_ms);
    s_z = 0.0f;

    s_z=0.5f;
    rect(0,chat_view_h(),bot_w(),bot_h()-chat_view_h(),COL_BG_BOT);
    if (choices.count && st->connected && !st->recording) {
        float base=chat_view_h()-choice_height;
        rect(0,base,bot_w(),choice_height,COL_BG_BOT);
        for(int i=0;i<choices.count;i++) {
            float y=base+2+i*28;
            rrect(10,y,bot_w()-20,26,12,COL_USER);
            text_centered(F_BOLD,bot_w()/2,y+5,COL_INK,1,choices.label[i]);
        }
    }
    draw_input_bar(st, now_ms);
    s_z=0;
}

// ---------------------------------------------------------------------------
// public draw / input
// ---------------------------------------------------------------------------

void ui_draw(const ui_state_t *st, unsigned now_ms)
{
    // Typing indicator: thinking with no streamed text yet.
    int waiting = (st->connected && st->status == MUSE_STATUS_THINKING && s_stream_on && s_stream_len == 0);
    if (waiting!=s_stream_waiting) { s_stream_waiting=waiting; s_ver++; }
    // Live recording bubble is part of the layout only while L/R is held.
    int rec = st->recording ? 1 : 0;
    if (rec != s_rec_on) {
        s_rec_on = rec;
        s_ver++;
    }
    s_rec_level = st->record_level;
    s_rec_ms = st->record_ms;
    s_english = st->english;
    s_mode = st->mode;
    s_stop_voice = st->speaking || st->loading_audio;
    s_mascot = st->mascot;
    if (s_mascot == UI_MASCOT_CARTOLA) {
        cartola_prepare();
        if (st->speaking && !s_was_speaking) s_cartola_started = now_ms;
        s_was_speaking = st->speaking;
        float target = st->speaking ? fminf(1.0f, 1.45f * sqrtf(st->speech_level)) : 0;
        s_cartola_energy += (target - s_cartola_energy) * (target > s_cartola_energy ? .64f : .26f);
    } else {
        s_cartola_energy = 0;
        s_was_speaking = 0;
    }
    s_settings = st->settings;
    s_ui_connected = st->connected ? 1 : 0;
    s_ui_recording = st->recording ? 1 : 0;

    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    draw_top(st, now_ms);
    draw_bottom(st, now_ms);
    C3D_FrameEnd(0);
}

#define SCROLL_STEP 34.0f
#define SCROLL_REPEAT_DELAY 380u // hold this long before auto-repeat starts
#define SCROLL_REPEAT_RATE 70u   // then one step per this many ms

// KEY_UP / KEY_DOWN already cover both the D-pad and the Circle Pad; the New
// 3DS C-Stick reports separate bits, so OR them in explicitly.
#define SCROLL_UP_KEYS (KEY_UP | KEY_CSTICK_UP)
#define SCROLL_DOWN_KEYS (KEY_DOWN | KEY_CSTICK_DOWN)
#define NEWEST_KEYS (KEY_RIGHT | KEY_CSTICK_RIGHT)

static int s_repeat_dir;     // +1 scrolling up, -1 scrolling down, 0 idle
static unsigned s_repeat_at; // next auto-repeat deadline (net_now_ms)

static void scroll_add(float dy)
{
    s_scroll_up += dy;
    if (s_scroll_up < 0)
        s_scroll_up = 0;
    if (s_scroll_up > s_scroll_max)
        s_scroll_up = s_scroll_max;
}

int ui_handle_input(unsigned keys_down, unsigned keys_held, unsigned now_ms)
{
    int consumed = 0;
    if (s_picker_open)
        return 0;

    if (reading[0]) {
        int start=reader_start(),rows=reader_rows();
        if (keys_down & KEY_B) { reading[0]=0; unread=0; return 1; }
        if (keys_down & NEWEST_KEYS) speak=1;
        if (keys_down & SCROLL_UP_KEYS) start=start>rows?start-rows:0;
        if ((keys_down & SCROLL_DOWN_KEYS) && start+rows<book.count) start+=rows;
        anchor=book.offset[start];
        return 1;
    }

    if (keys_down & SCROLL_UP_KEYS) {
        scroll_add(SCROLL_STEP);
        s_repeat_dir = 1;
        s_repeat_at = now_ms + SCROLL_REPEAT_DELAY;
        consumed = 1;
    } else if (keys_down & SCROLL_DOWN_KEYS) {
        scroll_add(-SCROLL_STEP);
        s_repeat_dir = -1;
        s_repeat_at = now_ms + SCROLL_REPEAT_DELAY;
        consumed = 1;
    } else if (s_repeat_dir > 0 && (keys_held & SCROLL_UP_KEYS)) {
        if ((int32_t)(now_ms - s_repeat_at) >= 0) {
            scroll_add(SCROLL_STEP);
            s_repeat_at = now_ms + SCROLL_REPEAT_RATE;
            consumed = 1;
        }
    } else if (s_repeat_dir < 0 && (keys_held & SCROLL_DOWN_KEYS)) {
        if ((int32_t)(now_ms - s_repeat_at) >= 0) {
            scroll_add(-SCROLL_STEP);
            s_repeat_at = now_ms + SCROLL_REPEAT_RATE;
            consumed = 1;
        }
    } else {
        s_repeat_dir = 0;
    }

    if (keys_down & NEWEST_KEYS) {
        s_scroll_up = 0;
        s_repeat_dir = 0;
        consumed = 1;
    }
    return consumed;
}

// --- touch-screen scrolling -------------------------------------------------

#define NEWEST_CHIP_W 82.0f
#define NEWEST_CHIP_H 22.0f
#define NEWEST_CHIP_Y 8.0f

// Touch while the picker sheet is open: drag scrolls the list, a tap on a row
// selects and chooses it.
static void picker_touch(int down, int held, int up, float u, float v)
{
    float list_y = picker_list_y();
    float view_h = picker_view_h();
    if (down) {
        s_pick_touch_on = 0;
        s_pick_touch_moved = 0;
        s_pick_touch_x = u;
        s_pick_touch_y = v;
        if (v >= list_y && v < list_y + view_h) {
            s_pick_touch_on = 1;
            s_pick_touch_y0 = v;
            s_pick_touch_scroll0 = s_chat_scroll;
        }
        return;
    }
    if (!s_pick_touch_on)
        return;
    if (held) {
        s_pick_touch_x = u;
        s_pick_touch_y = v;
        float dy = v - s_pick_touch_y0;
        if (dy > 6.0f || dy < -6.0f)
            s_pick_touch_moved = 1;
        if (s_pick_touch_moved) {
            float ns = s_pick_touch_scroll0 - dy;
            float ms = picker_max_scroll();
            if (ns < 0)
                ns = 0;
            if (ns > ms)
                ns = ms;
            s_chat_scroll = ns;
        }
    }
    if (up) {
        // Release frames report a zeroed touch position on hardware, so judge
        // the tap from the last held position instead of u/v.
        float tu = s_pick_touch_x, tv = s_pick_touch_y;
        if (!s_pick_touch_moved && tu >= PICK_PADX && tu <= bot_w() - PICK_PADX) {
            float content_y = (tv - list_y) + s_chat_scroll;
            if (content_y >= 0) {
                int idx = (int)(content_y / PICK_PITCH);
                float in_row = content_y - idx * PICK_PITCH;
                if (idx >= 0 && idx < s_chat_n && in_row <= PICK_ROW_H) {
                    s_chat_sel = idx;
                    picker_choose();
                }
            }
        }
        s_pick_touch_on = 0;
    }
}

void ui_handle_touch(int down, int held, int up, int px, int py)
{
    // Physical bottom-screen pixel -> UI canvas coordinates (undo apply_view).
    float u, v;
    if (s_rot == ROT_CW) {
        u = 240.0f - (float)py;
        v = (float)px;
    } else if (s_rot == ROT_CCW) {
        u = (float)py;
        v = 320.0f - (float)px;
    } else {
        u = (float)px;
        v = (float)py;
    }

    if (s_settings) {
        float row = (v - settings_row_y()) / settings_pitch();
        if (down && u >= 8 && u <= bot_w() - 8 && row >= 0 && row < UI_SETTING_COUNT)
            s_setting_tap = (int)row;
        return;
    }

    if (s_picker_open) {
        picker_touch(down, held, up, u, v);
        return;
    }

    if (s_mode != UI_CONVERSATION) {
        if (up) s_touch_talk = 0;
        if (down && u >= 14 && u <= bot_w() - 14) {
            if (v >= charm_nav_top() && v < charm_nav_top() + 36) {
                if (u < bot_w() / 2) s_chats_tap = 1;
                else s_settings_tap = 1;
            } else if (s_ui_connected && v >= charm_talk_top() && v < charm_talk_top() + 55) {
                if (s_stop_voice) s_input_tap = 1;
                else s_touch_talk = 1;
            }
        }
        return;
    }

    if (down) {
        selected=-1;
        if (choices.count && u>=10 && u<bot_w()-10 &&
            v>=chat_view_h()-choice_height+2 && v<chat_view_h()-2) {
            selected=(int)((v-chat_view_h()+choice_height-2)/28);
            choice_generation=choices.generation;
            return;
        }
    } else if (selected>=0) {
        if (up) { pending=selected; selected=-1; }
        else if (u<10 || u>=bot_w()-10 ||
            fabsf(v-(chat_view_h()-choice_height+15+28*selected))>14) selected=-1;
        return;
    }

    // Input pill rect (same geometry as draw_input_bar).
    float ix = INPUT_PAD_X, iy = chat_view_h() + INPUT_BAR_GAP;
    float iw = bot_w() - INPUT_PAD_X * 2.0f, ih = INPUT_BAR_H;

    if (down) {
        touch_row=-1;
        s_touch_on = 0;
        s_touch_chip = 0;
        s_touch_input = 0;
        s_touch_chats = 0;
        s_touch_talk = 0;
        // Right-hand chips on the input bar: tap "B chats" or hold "L/R talk".
        if (s_ui_connected && !s_ui_recording) {
            input_chips_t ch;
            input_chip_layout(&ch);
            if (v >= iy && v <= iy + ih) {
                if (ch.have_chats && u >= ch.chats.x - 2.0f && u <= ch.chats.x + ch.chats.w + 2.0f) {
                    s_touch_chats = 1;
                    return;
                }
                if (ch.have_talk && u >= ch.talk.x - 2.0f && u <= ch.talk.x + ch.talk.w + 2.0f) {
                    s_touch_talk = 1;
                    return;
                }
            }
        }
        float chip_x = bot_w() - NEWEST_CHIP_W - 10.0f;
        if (u >= ix - 6.0f && u <= ix + iw + 6.0f && v >= iy - 6.0f && v <= iy + ih + 6.0f) {
            // Tap on the input pill: opens the composer on release, like A.
            s_touch_input = 1;
            s_touch_input_x0 = u;
            s_touch_input_y0 = v;
        } else if (s_scroll_up > 1.0f && u >= chip_x && u <= chip_x + NEWEST_CHIP_W &&
                   v >= NEWEST_CHIP_Y - 4.0f && v <= NEWEST_CHIP_Y + NEWEST_CHIP_H + 4.0f) {
            s_touch_chip = 1;
            s_touch_on = 1;
        } else if (v < chat_view_h()) {
            moved=0;
            touch_row=-1;
            for (int i=0;i<s_hist_n;i++)
                if (s_hist_role[i] && v>=hit_top[i] && v<hit_top[i]+s_msg_h[i]-MSG_GAP &&
                    u>=hit_left[i] && u<hit_right[i]) touch_row=i;
            // Drag the conversation like a touch list: pulling down reveals
            // older messages, pushing up returns toward the newest.
            s_touch_on = 1;
            s_touch_y0 = v;
            s_touch_scroll0 = s_scroll_up;
        }
        return;
    }

    if (s_touch_chats) {
        if (held) {
            input_chips_t ch;
            input_chip_layout(&ch);
            if (u < ch.chats.x - 14.0f || u > ch.chats.x + ch.chats.w + 14.0f ||
                v < iy - 14.0f || v > iy + ih + 14.0f)
                s_touch_chats = 0; // slid off the chip: cancel the tap
        } else if (up) {
            s_chats_tap = 1;
            s_touch_chats = 0;
        }
        return;
    }

    if (s_touch_talk) {
        // Hold-to-talk: stays held until the finger lifts, like L/R. The
        // caller polls ui_touch_talk_held() and sends on release.
        if (up)
            s_touch_talk = 0;
        return;
    }

    if (s_touch_input) {
        if (held) {
            // Sliding off the pill cancels the tap.
            if (u < ix - 14.0f || u > ix + iw + 14.0f ||
                v < iy - 14.0f || v > iy + ih + 14.0f)
                s_touch_input = 0;
        } else if (up) {
            s_input_tap = 1;
            s_touch_input = 0;
        }
        return;
    }

    if (!s_touch_on)
        return;

    if (held) {
        if (s_touch_chip) {
            // Finger slid off the chip: cancel the tap.
            if (u < bot_w() - NEWEST_CHIP_W - 22.0f || u > bot_w() - 2.0f ||
                v < NEWEST_CHIP_Y - 16.0f || v > NEWEST_CHIP_Y + NEWEST_CHIP_H + 16.0f)
                s_touch_chip = 0;
            return;
        }
        if (fabsf(v-s_touch_y0)>5) moved=1;
        float ns = s_touch_scroll0 + (v - s_touch_y0);
        if (ns < 0)
            ns = 0;
        if (ns > s_scroll_max)
            ns = s_scroll_max;
        s_scroll_up = ns;
    }

    if (up) {
        if (s_touch_chip)
            s_scroll_up = 0; // tapped "Newest": jump back to the latest message
        else if (!moved && touch_row>=0 && touch_row<s_hist_n) {
            copy_text(reading,s_hist[touch_row]);
            book.width=anchor=unread=0;
        }
        touch_row=-1;
        s_touch_on = 0;
        s_touch_chip = 0;
    }
}

int ui_take_input_tap(void)
{
    int t = s_input_tap;
    s_input_tap = 0;
    return t;
}

int ui_take_chats_tap(void)
{
    int t = s_chats_tap;
    s_chats_tap = 0;
    return t;
}

int ui_touch_talk_held(void)
{
    return s_touch_talk;
}

// --- picker keys ------------------------------------------------------------

int ui_chat_picker_input(unsigned keys_down, unsigned keys_held, unsigned now_ms)
{
    if (!s_picker_open)
        return 0;
    int consumed = 0;
    int dir = 0;

    if (keys_down & SCROLL_UP_KEYS) {
        dir = -1;
        s_pick_repeat_dir = -1;
        s_pick_repeat_at = now_ms + SCROLL_REPEAT_DELAY;
        consumed = 1;
    } else if (keys_down & SCROLL_DOWN_KEYS) {
        dir = 1;
        s_pick_repeat_dir = 1;
        s_pick_repeat_at = now_ms + SCROLL_REPEAT_DELAY;
        consumed = 1;
    } else if (s_pick_repeat_dir < 0 && (keys_held & SCROLL_UP_KEYS)) {
        consumed = 1;
        if ((int32_t)(now_ms - s_pick_repeat_at) >= 0) {
            dir = -1;
            s_pick_repeat_at = now_ms + SCROLL_REPEAT_RATE;
        }
    } else if (s_pick_repeat_dir > 0 && (keys_held & SCROLL_DOWN_KEYS)) {
        consumed = 1;
        if ((int32_t)(now_ms - s_pick_repeat_at) >= 0) {
            dir = 1;
            s_pick_repeat_at = now_ms + SCROLL_REPEAT_RATE;
        }
    } else {
        s_pick_repeat_dir = 0;
    }

    if (dir != 0 && s_chat_n > 0) {
        int ns = s_chat_sel + dir;
        if (ns < 0)
            ns = 0;
        if (ns > s_chat_n - 1)
            ns = s_chat_n - 1;
        s_chat_sel = ns;
        picker_ensure_visible();
    }

    if (keys_down & KEY_A) {
        picker_choose();
        return 1;
    }
    if (keys_down & KEY_B) {
        ui_chat_picker_close();
        return 1;
    }
    return consumed;
}

int ui_take_setting_tap(void)
{
    int row = s_setting_tap;
    s_setting_tap = -1;
    return row;
}

int ui_take_settings_tap(void)
{
    int tapped = s_settings_tap;
    s_settings_tap = 0;
    return tapped;
}
