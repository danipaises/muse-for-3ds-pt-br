// Host-side preview of source/ui.c using a tiny software framebuffer.
// Build with tools/ui_preview/build.sh; outputs PPM frames into out/.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <3ds.h>
#include <citro2d.h>

#include "ui.h"
#include "muse_link.h"

// ---------------------------------------------------------------------------
// software canvas
// ---------------------------------------------------------------------------

#define TOP_W 400
#define TOP_H 240
#define BOT_W 320
#define BOT_H 240

static float fb_top[TOP_H][TOP_W][3];
static float fb_bot[BOT_H][BOT_W][3];
static float *fb; // RGB triples of the active canvas
static int fb_w, fb_h;

static C3D_RenderTarget rt_top = {GFX_TOP};
static C3D_RenderTarget rt_bot = {GFX_BOTTOM};

// citro2d view matrix (C2D_ViewTranslate / C2D_ViewRotate): maps local UI
// coordinates (x,y) to screen (a*x + b*y + tx, c*x + d*y + ty). Rotation +
// translation only, so the inverse is the transpose of the 2x2 part.
static float vm_a = 1, vm_b = 0, vm_c = 0, vm_d = 1, vm_tx = 0, vm_ty = 0;

void C2D_ViewReset(void)
{
    vm_a = 1; vm_b = 0; vm_c = 0; vm_d = 1; vm_tx = 0; vm_ty = 0;
}

void C2D_ViewTranslate(float x, float y)
{
    // post-multiply: M = M * T
    vm_tx += vm_a * x + vm_b * y;
    vm_ty += vm_c * x + vm_d * y;
}

void C2D_ViewRotate(float rad)
{
    // post-multiply by [[cos, -sin], [sin, cos]] (citro2d: positive = CW on
    // screen because y grows downward)
    float cs = cosf(rad), sn = sinf(rad);
    float a = vm_a * cs + vm_b * sn;
    float b = -vm_a * sn + vm_b * cs;
    float c = vm_c * cs + vm_d * sn;
    float d = -vm_c * sn + vm_d * cs;
    vm_a = a; vm_b = b; vm_c = c; vm_d = d;
}

static inline void blend_px(int x, int y, float r, float g, float b, float a)
{
    if (x < 0 || y < 0 || x >= fb_w || y >= fb_h || a <= 0.0f)
        return;
    if (a > 1.0f)
        a = 1.0f;
    float *p = fb + ((size_t)y * (size_t)fb_w + (size_t)x) * 3;
    p[0] = p[0] * (1.0f - a) + r * a;
    p[1] = p[1] * (1.0f - a) + g * a;
    p[2] = p[2] * (1.0f - a) + b * a;
}

static inline void unpack(u32 c, float *r, float *g, float *b, float *a)
{
    *r = (float)(c & 0xFF) / 255.0f;
    *g = (float)((c >> 8) & 0xFF) / 255.0f;
    *b = (float)((c >> 16) & 0xFF) / 255.0f;
    *a = (float)((c >> 24) & 0xFF) / 255.0f;
}

static void fill_screen(float *screen, int w, int h, u32 clr)
{
    float r, g, b, a;
    unpack(clr, &r, &g, &b, &a);
    // TargetClear ignores alpha on hardware (clears to the RGB)
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float *p = screen + ((size_t)y * w + x) * 3;
            p[0] = r; p[1] = g; p[2] = b;
        }
}

// ---------------------------------------------------------------------------
// stub API
// ---------------------------------------------------------------------------

int C3D_Init(int cmd_buf_size) { (void)cmd_buf_size; return 1; }
void C3D_Fini(void) {}
int C2D_Init(int max_objects) { (void)max_objects; return 1; }
void C2D_Prepare(void) {}
void C2D_Fini(void) {}

int C3D_TexInit(C3D_Tex *tex, int w, int h, GPU_TEXCOLOR fmt)
{
    tex->w = w; tex->h = h; tex->fmt = (int)fmt;
    size_t bpp = (fmt == GPU_RGBA8) ? 4 : 2;
    tex->data = calloc((size_t)w * (size_t)h * bpp, 1);
    tex->linear = NULL;
    return tex->data != NULL;
}

void C3D_TexUpload(C3D_Tex *tex, const void *data)
{
    // Keep our own linear copy for sampling; the in-place swizzle ui.c performs
    // on tex->data is a no-op for the software rasteriser. The copy outlives the
    // caller's buffer (avatar textures are built in temporary heap buffers).
    size_t bpp = (tex->fmt == GPU_RGBA8) ? 4 : 2;
    size_t bytes = (size_t)tex->w * (size_t)tex->h * bpp;
    free((void *)tex->linear);
    void *copy = malloc(bytes);
    if (copy) {
        memcpy(copy, data, bytes);
        tex->linear = copy;
    } else {
        tex->linear = NULL;
    }
}

void C3D_TexFlush(C3D_Tex *tex) { (void)tex; }

void C3D_TexSetFilter(C3D_Tex *tex, GPU_TEXFMT mag, GPU_TEXFMT min) { (void)tex; (void)mag; (void)min; }
void C3D_TexSetWrap(C3D_Tex *tex, GPU_TEXWRAP s, GPU_TEXWRAP t) { (void)tex; (void)s; (void)t; }
void C3D_TexDelete(C3D_Tex *tex)
{
    free(tex->data);
    free((void *)tex->linear);
    tex->data = NULL;
    tex->linear = NULL;
}

C3D_RenderTarget *C2D_CreateScreenTarget(gfxScreen_t screen, gfx3dSide_t side)
{
    (void)side;
    return screen == GFX_TOP ? &rt_top : &rt_bot;
}

void C2D_TargetClear(C3D_RenderTarget *target, u32 color)
{
    if (target == &rt_top)
        fill_screen(&fb_top[0][0][0], TOP_W, TOP_H, color);
    else
        fill_screen(&fb_bot[0][0][0], BOT_W, BOT_H, color);
}

void C2D_SceneBegin(C3D_RenderTarget *target)
{
    if (target == &rt_top) {
        fb = &fb_top[0][0][0];
        fb_w = TOP_W; fb_h = TOP_H;
    } else {
        fb = &fb_bot[0][0][0];
        fb_w = BOT_W; fb_h = BOT_H;
    }
}

void C2D_PlainImageTint(C2D_ImageTint *tint, u32 color, float alpha)
{
    for (int i = 0; i < 4; i++) {
        tint->color[i] = color;
        tint->alpha[i] = alpha;
    }
}

// Bilinear sample of an LA8 (luminance + alpha) or RGBA8 texture. Returns
// straight-alpha colour; the interpolation itself is premultiplied so
// transparent texels do not bleed into edges.
static void sample_tex(const C3D_Tex *tex, float u, float v,
                       float *r, float *g, float *b, float *a)
{
    // tex3ds/citro2d v coordinates are bottom-up (v = 0 is the last row)
    int tw = tex->w, th = tex->h;
    const u8 *data = (const u8 *)(tex->linear ? tex->linear : tex->data);
    int bpp = (tex->fmt == GPU_RGBA8) ? 4 : 2;
    float fx = u * (float)tw - 0.5f;
    float fy = (1.0f - v) * (float)th - 0.5f;
    int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
    float tx = fx - (float)x0, ty = fy - (float)y0;
    float ar = 0, ag = 0, ab = 0, aa = 0;
    for (int dy = 0; dy < 2; dy++) {
        for (int dx = 0; dx < 2; dx++) {
            int sx = x0 + dx, sy = y0 + dy;
            float wgt = (dx ? tx : 1.0f - tx) * (dy ? ty : 1.0f - ty);
            if (sx < 0 || sy < 0 || sx >= tw || sy >= th)
                continue;
            const u8 *p = data + ((size_t)sy * tw + sx) * (size_t)bpp;
            float pr, pg, pb, pa;
            if (bpp == 4) {
                pr = (float)p[0] / 255.0f;
                pg = (float)p[1] / 255.0f;
                pb = (float)p[2] / 255.0f;
                pa = (float)p[3] / 255.0f;
            } else {
                pr = pg = pb = (float)p[0] / 255.0f;
                pa = (float)p[1] / 255.0f;
            }
            ar += pr * pa * wgt;
            ag += pg * pa * wgt;
            ab += pb * pa * wgt;
            aa += pa * wgt;
        }
    }
    if (aa > 0.0001f) {
        *r = ar / aa;
        *g = ag / aa;
        *b = ab / aa;
        *a = aa;
    } else {
        *r = *g = *b = 0.0f;
        *a = 0.0f;
    }
}

void C2D_DrawImageAt(C2D_Image img, float x, float y, float z, const C2D_ImageTint *tint,
                     float scaleX, float scaleY)
{
    (void)z;
    if (!img.tex || !img.subtex)
        return;
    const Tex3DS_SubTexture *s = img.subtex;
    float dw = (float)s->width * scaleX;
    float dh = (float)s->height * scaleY;
    if (dw <= 0 || dh <= 0)
        return;
    // Mirror citro2d's Tex3DS_SubTexture* corner helpers, including the
    // 90-degree rotation applied when top < bottom.
    bool rot = s->top < s->bottom;
    float cu[4], cv[4]; // TL, TR, BL, BR
    if (!rot) {
        cu[0] = s->left;  cv[0] = s->top;
        cu[1] = s->right; cv[1] = s->top;
        cu[2] = s->left;  cv[2] = s->bottom;
        cu[3] = s->right; cv[3] = s->bottom;
    } else {
        cu[0] = s->top;    cv[0] = s->left;
        cu[1] = s->top;    cv[1] = s->right;
        cu[2] = s->bottom; cv[2] = s->left;
        cu[3] = s->bottom; cv[3] = s->right;
    }
    float tr, tg, tb, ta;
    unpack(tint ? tint->color[0] : 0xFFFFFFFFu, &tr, &tg, &tb, &ta);
    if (tint)
        ta *= tint->alpha[0];

    // Screen-space bounding box of the transformed destination quad.
    float xs[4] = {x, x + dw, x, x + dw};
    float ys[4] = {y, y, y + dh, y + dh};
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    for (int i = 0; i < 4; i++) {
        float sx = vm_a * xs[i] + vm_b * ys[i] + vm_tx;
        float sy = vm_c * xs[i] + vm_d * ys[i] + vm_ty;
        if (sx < minx) minx = sx;
        if (sx > maxx) maxx = sx;
        if (sy < miny) miny = sy;
        if (sy > maxy) maxy = sy;
    }
    int x0 = (int)floorf(minx), x1 = (int)ceilf(maxx);
    int y0 = (int)floorf(miny), y1 = (int)ceilf(maxy);
    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            // inverse view transform: pixel centre -> local image coords
            float dx = (float)px + 0.5f - vm_tx;
            float dy = (float)py + 0.5f - vm_ty;
            float cx = vm_a * dx + vm_c * dy;
            float cy = vm_b * dx + vm_d * dy;
            if (cx < x || cx > x + dw || cy < y || cy > y + dh)
                continue;
            float fu = (cx - x) / dw, fv = (cy - y) / dh;
            float u = (cu[0] * (1.0f - fu) + cu[1] * fu) * (1.0f - fv)
                    + (cu[2] * (1.0f - fu) + cu[3] * fu) * fv;
            float v = (cv[0] * (1.0f - fu) + cv[1] * fu) * (1.0f - fv)
                    + (cv[2] * (1.0f - fu) + cv[3] * fu) * fv;
            float sr, sg, sb, sa;
            sample_tex(img.tex, u, v, &sr, &sg, &sb, &sa);
            blend_px(px, py, tr * sr, tg * sg, tb * sb, sa * ta);
        }
    }
}

bool C2D_DrawRectangle(float x, float y, float z, float w, float h,
                       u32 clr0, u32 clr1, u32 clr2, u32 clr3)
{
    (void)z;
    // Bilinear per-corner colour interpolation (clr0 TL, clr1 TR, clr2 BL,
    // clr3 BR), matching citro2d's gradient rectangle.
    float c[4][4];
    unpack(clr0, &c[0][0], &c[0][1], &c[0][2], &c[0][3]);
    unpack(clr1, &c[1][0], &c[1][1], &c[1][2], &c[1][3]);
    unpack(clr2, &c[2][0], &c[2][1], &c[2][2], &c[2][3]);
    unpack(clr3, &c[3][0], &c[3][1], &c[3][2], &c[3][3]);
    float xs[4] = {x, x + w, x, x + w};
    float ys[4] = {y, y, y + h, y + h};
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    for (int i = 0; i < 4; i++) {
        float sx = vm_a * xs[i] + vm_b * ys[i] + vm_tx;
        float sy = vm_c * xs[i] + vm_d * ys[i] + vm_ty;
        if (sx < minx) minx = sx;
        if (sx > maxx) maxx = sx;
        if (sy < miny) miny = sy;
        if (sy > maxy) maxy = sy;
    }
    int x0 = (int)floorf(minx), x1 = (int)ceilf(maxx);
    int y0 = (int)floorf(miny), y1 = (int)ceilf(maxy);
    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            float dx = (float)px + 0.5f - vm_tx;
            float dy = (float)py + 0.5f - vm_ty;
            float cx = vm_a * dx + vm_c * dy;
            float cy = vm_b * dx + vm_d * dy;
            if (cx < x || cx > x + w || cy < y || cy > y + h)
                continue;
            float fu = (cx - x) / w, fv = (cy - y) / h;
            float col[4];
            for (int k = 0; k < 4; k++) {
                float top = c[0][k] * (1.0f - fu) + c[1][k] * fu;
                float bot = c[2][k] * (1.0f - fu) + c[3][k] * fu;
                col[k] = top * (1.0f - fv) + bot * fv;
            }
            blend_px(px, py, col[0], col[1], col[2], col[3]);
        }
    }
    return true;
}

void C2D_DrawRectSolid(float x, float y, float z, float w, float h, u32 clr)
{
    (void)z;
    float r, g, b, a;
    unpack(clr, &r, &g, &b, &a);
    // Screen-space bounding box of the transformed rect (exact for the 90
    // degree view rotations the UI uses).
    float xs[4] = {x, x + w, x, x + w};
    float ys[4] = {y, y, y + h, y + h};
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    for (int i = 0; i < 4; i++) {
        float sx = vm_a * xs[i] + vm_b * ys[i] + vm_tx;
        float sy = vm_c * xs[i] + vm_d * ys[i] + vm_ty;
        if (sx < minx) minx = sx;
        if (sx > maxx) maxx = sx;
        if (sy < miny) miny = sy;
        if (sy > maxy) maxy = sy;
    }
    int x0 = (int)floorf(minx), x1 = (int)ceilf(maxx);
    int y0 = (int)floorf(miny), y1 = (int)ceilf(maxy);
    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            float dx = (float)px + 0.5f - vm_tx;
            float dy = (float)py + 0.5f - vm_ty;
            float cx = vm_a * dx + vm_c * dy;
            float cy = vm_b * dx + vm_d * dy;
            if (cx < x || cx > x + w || cy < y || cy > y + h)
                continue;
            blend_px(px, py, r, g, b, a);
        }
    }
}

void C2D_DrawCircleSolid(float cx, float cy, float z, float r, u32 clr)
{
    (void)z;
    float cr, cg, cb, ca;
    unpack(clr, &cr, &cg, &cb, &ca);
    // rotation + translation only, so the circle stays a circle
    float scx = vm_a * cx + vm_b * cy + vm_tx;
    float scy = vm_c * cx + vm_d * cy + vm_ty;
    int x0 = (int)floorf(scx - r), x1 = (int)ceilf(scx + r);
    int y0 = (int)floorf(scy - r), y1 = (int)ceilf(scy + r);
    float r2 = r * r;
    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            float dx = (float)px + 0.5f - scx;
            float dy = (float)py + 0.5f - scy;
            float d2 = dx * dx + dy * dy;
            if (d2 <= r2) {
                // cheap 1px edge anti-aliasing
                float cover = 1.0f;
                float d = sqrtf(d2);
                if (r - d < 1.0f)
                    cover = r - d;
                blend_px(px, py, cr, cg, cb, ca * cover);
            }
        }
    }
}

void C3D_FrameBegin(int mode)
{
    (void)mode;
    fill_screen(&fb_top[0][0][0], TOP_W, TOP_H, C2D_Color32(0, 0, 0, 255));
    fill_screen(&fb_bot[0][0][0], BOT_W, BOT_H, C2D_Color32(0, 0, 0, 255));
}

static void write_ppm(const char *path, float *screen, int w, int h)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        return;
    }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) {
        u8 rgb[3];
        for (int c = 0; c < 3; c++) {
            float v = screen[i * 3 + c];
            if (v < 0) v = 0;
            if (v > 1) v = 1;
            rgb[c] = (u8)(v * 255.0f + 0.5f);
        }
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

void C3D_FrameEnd(int flags)
{
    (void)flags;
}

// ---------------------------------------------------------------------------
// scenarios
// ---------------------------------------------------------------------------

static const char *g_out_dir = "out";
static const char *g_filter = NULL;

static void begin_state(ui_state_t *st, int status, const char *detail, int connected,
                        int signin, int have_cookie)
{
    memset(st, 0, sizeof(*st));
    st->status = status;
    snprintf(st->detail, sizeof(st->detail), "%s", detail ? detail : "");
    st->connected = connected;
    st->signin_active = signin;
    st->have_cookie = have_cookie;
    st->battery_level = 4; // 80%, discharging (the preview cannot call PTMU)
    st->battery_charging = 0;
    ui_history_clear();
    ui_stream_reset();
}

static void render(const char *name, const ui_state_t *st, unsigned now_ms)
{
    if (g_filter && strcmp(g_filter, name) != 0)
        return;
    ui_draw(st, now_ms);
    char path[512];
    snprintf(path, sizeof(path), "%s/%s_top.ppm", g_out_dir, name);
    write_ppm(path, &fb_top[0][0][0], TOP_W, TOP_H);
    snprintf(path, sizeof(path), "%s/%s_bot.ppm", g_out_dir, name);
    write_ppm(path, &fb_bot[0][0][0], BOT_W, BOT_H);
    printf("wrote %s_{top,bot}.ppm\n", name);
}

// Render the same state with the screens rotated (1 = ROT_CW, 2 = ROT_CCW).
static void render_rot(const char *name, const ui_state_t *st, unsigned now_ms, int rot)
{
    ui_set_rotation(rot);
    render(name, st, now_ms);
    ui_set_rotation(0);
}

int main(int argc, char **argv)
{
    if (argc > 1 && argv[1][0])
        g_filter = argv[1];
    if (argc > 2)
        g_out_dir = argv[2];

    if (!ui_init()) return 1;
    ui_state_t st;

    begin_state(&st, MUSE_STATUS_READY, "", 1, 0, 1);
    st.mode = UI_CHARM;
    st.volume = 75;
    strcpy(st.assistant, "Meu Muse");
    render("charm", &st, 1000);
    render_rot("charm_cw", &st, 1000, 1);
    render_rot("charm_ccw", &st, 1000, 2);
    st.recording = 1;
    st.record_level = .42f;
    render("charm_listening", &st, 1150);
    st.recording = 0;
    st.status = MUSE_STATUS_THINKING;
    render("charm_thinking", &st, 1300);
    st.status = MUSE_STATUS_READY;
    st.speaking = 1;
    st.speech_level = .56f;
    st.captions = 1;
    st.background = 2;
    ui_history_push(1, "Olá! Posso ajudar a organizar seus lembretes de hoje.");
    render("charm_speaking", &st, 1450);
    st.speaking = 0;
    st.settings = 1;
    st.setting_row = UI_SETTING_VOLUME;
    render("charm_settings", &st, 1600);
    render_rot("charm_settings_cw", &st, 1600, 1);
    st.settings = 0;
    st.captions = 0;
    st.mode = UI_CONTINUOUS;
    st.continuous = 1;
    render("charm_continuous", &st, 1700);
    st.connected = 0;
    st.status = MUSE_STATUS_ERROR;
    strcpy(st.error, "Sem conexão. X tenta novamente.");
    render("charm_offline", &st, 1800);

    begin_state(&st, MUSE_STATUS_READY, "", 1, 0, 1);
    st.mode = UI_CHARM;
    st.mascot = UI_MASCOT_CARTOLA;
    st.volume = 75;
    render("cartola_idle", &st, 1000);
    render_rot("cartola_idle_cw", &st, 1000, 1);
    st.speaking = 1;
    st.speech_level = .7f;
    ui_draw(&st, 1020);
    render("cartola_speaking_start", &st, 1020);
    render("cartola_speaking", &st, 1160);
    st.speaking = 0;
    st.settings = 1;
    st.setting_row = UI_SETTING_AVATAR;
    render("cartola_settings", &st, 1200);
    render_rot("cartola_settings_cw", &st, 1220, 1);

    // 1. sign-in screen (SD setup)
    begin_state(&st, MUSE_STATUS_IDLE, "starting...", 0, 1, 0);
    snprintf(st.last_log, sizeof(st.last_log), "sign-in page ready");
    render("signin", &st, 1000);
    render_rot("signin_cw", &st, 1000, 1);
    render_rot("signin_ccw", &st, 1000, 2);
    st.setup.screen=SETUP_WAIT;
    st.setup.seconds=600;
    strcpy(st.setup.ip,"192.168.1.42");
    // Non-production fixture for testing QR readability.
    strcpy(st.setup.qr,"M3:P:192.168.1.42:00112233445566778899AABBCCDDEEFF");
    render("pair",&st,1000);
    render_rot("pair_cw",&st,1000,1);
    render_rot("pair_ccw",&st,1000,2);
    st.setup.option=SETUP_LAN;
    st.setup.qr[3]='L';
    render("lan",&st,1000);
    st.setup.screen=SETUP_CONFIRM;
    strcpy(st.setup.code,"482917");
    st.setup.seconds=55;
    render("confirm",&st,1000);
    render_rot("confirm_ccw",&st,1000,2);
    st.setup.option=SETUP_SD;
    st.setup.screen=SETUP_CARD;
    render("sd",&st,1000);


    // 2. home, connected and idle
    begin_state(&st, MUSE_STATUS_READY, "online", 1, 0, 1);
    snprintf(st.last_log, sizeof(st.last_log), "link.register ok");
    render("home", &st, 1000);
    render_rot("home_cw", &st, 1000, 1);
    render_rot("home_ccw", &st, 1000, 2);

    // 2a. battery indicator variants: low (20%, red) and charging (40%, bolt)
    begin_state(&st, MUSE_STATUS_READY, "online", 1, 0, 1);
    st.battery_level = 1;
    render("battery_low", &st, 1000);
    render_rot("battery_low_cw", &st, 1000, 1);
    begin_state(&st, MUSE_STATUS_READY, "online", 1, 0, 1);
    st.battery_level = 2;
    st.battery_charging = 1;
    render("battery_charging", &st, 1000);
    render_rot("battery_charging_cw", &st, 1000, 1);

    // 2b. the same screens with the user's current Muse avatar, when a raw
    // 256x256 RGBA dump is available next to the preview (avatar_rgba.bin).
    {
        FILE *af = fopen("avatar_rgba.bin", "rb");
        if (af) {
            static uint8_t av[256 * 256 * 4];
            if (fread(av, 1, sizeof(av), af) == sizeof(av)) {
                ui_set_avatar(av, 256, 256);
                begin_state(&st, MUSE_STATUS_READY, "online", 1, 0, 1);
                snprintf(st.last_log, sizeof(st.last_log), "avatar: image 11414 bytes");
                render("home_avatar", &st, 1000);
                render_rot("home_avatar_cw", &st, 1000, 1);
                begin_state(&st, MUSE_STATUS_THINKING, "thinking...", 1, 0, 1);
                render("home_avatar_thinking", &st, 1300);
                begin_state(&st, MUSE_STATUS_READY, "online", 1, 0, 1);
                ui_history_push(0, "Hey Muse!");
                ui_history_push(1, "Hi! How can I help?");
                render("chat_avatar", &st, 1600);
                render_rot("chat_avatar_cw", &st, 1600, 1);
                ui_clear_avatar();
            }
            fclose(af);
        }
    }

    // 3. thinking, no text yet (typing indicator)
    begin_state(&st, MUSE_STATUS_THINKING, "thinking...", 1, 0, 1);
    snprintf(st.last_log, sizeof(st.last_log), "link.register ok");
    ui_history_push(0, "What can you do on a Nintendo 3DS?");
    ui_stream_begin();
    render("thinking", &st, 1300);
    render_rot("thinking_cw", &st, 1300, 1);

    // 4. conversation with a streaming reply
    begin_state(&st, MUSE_STATUS_THINKING, "thinking...", 1, 0, 1);
    snprintf(st.last_log, sizeof(st.last_log), "link.register ok");
    ui_history_push(0, "Hey Muse! What can you do on a 3DS?");
    ui_history_push(1, "I can chat with you right here on both screens, and through the "
                       "gadget link I can report device health and react to what you press. "
                       "Ask me anything!");
    ui_history_push(0, "Write me a tiny poem about blue pixels.");
    ui_stream_begin();
    ui_stream_append("Blue pixels hum,\na bright orb begins to glow\nthe top screen");
    render("chat", &st, 1600);
    render_rot("chat_cw", &st, 1600, 1);
    render_rot("chat_ccw", &st, 1600, 2);

    // 4b. push-to-talk recording (holding L/R)
    begin_state(&st, MUSE_STATUS_READY, "online", 1, 0, 1);
    snprintf(st.last_log, sizeof(st.last_log), "link.register ok");
    ui_history_push(0, "Hey Muse!");
    ui_history_push(1, "Hi! How can I help?");
    st.recording = 1;
    st.record_level = 0.62f;
    st.record_ms = 3200;
    render("recording", &st, 1800);
    render_rot("recording_cw", &st, 1800, 1);
    render_rot("recording_ccw", &st, 1800, 2);

    // 4c. voice note sent: transcript replaced the placeholder, reply pending
    begin_state(&st, MUSE_STATUS_THINKING, "thinking...", 1, 0, 1);
    snprintf(st.last_log, sizeof(st.last_log), "link.register ok");
    ui_history_push(0, "Voice note");
    ui_history_update_last(0, "What is the weather like on the moon?");
    ui_stream_begin();
    render("voice", &st, 2000);
    render_rot("voice_cw", &st, 2000, 1);

    // 5. connection error / offline
    begin_state(&st, MUSE_STATUS_ERROR, "disconnected", 0, 0, 0);
    snprintf(st.error, sizeof(st.error), "cookie rejected (HTTP 401) - sign in again");
    snprintf(st.last_log, sizeof(st.last_log), "connect failed");
    render("offline", &st, 1000);
    render_rot("offline_cw", &st, 1000, 1);

    // 5b. sleeping Muse VM: connecting with the wake progress detail on screen
    begin_state(&st, MUSE_STATUS_CONNECTING, "Waking Muse VM... 12 s", 0, 0, 1);
    render("waking", &st, 1000);
    render_rot("waking_cw", &st, 1000, 1);

    // 6. auto-rotate on: hint reflects it, and the ZL toggle toast is showing
    begin_state(&st, MUSE_STATUS_READY, "online", 1, 0, 1);
    snprintf(st.last_log, sizeof(st.last_log), "link.register ok");
    st.autorotate = 1;
    ui_toast("Auto-rotate on  \xE2\x80\xA2  ZL toggles", 2000);
    render("autorotate", &st, 2400);
    render_rot("autorotate_cw", &st, 2400, 1);
    render_rot("autorotate_ccw", &st, 2400, 2);

    // 7. side chat active: title in the top header, chip on the chat
    ui_chat_picker_close();
    ui_chat_set_loading(0);
    ui_chats_set(NULL, 0, 0, 1);
    ui_chat_set_active("b073eb21-90d0-428c-871a-cc53979f7595",
                       "Plan Christmas gifts for Nicky", 1, 0);
    begin_state(&st, MUSE_STATUS_READY, "online", 1, 0, 1);
    snprintf(st.last_log, sizeof(st.last_log), "link.register ok");
    ui_history_push(0, "Any ideas for a cozy gift under $40?");
    ui_history_push(1, "A warm blanket and a fancy hot chocolate kit would be lovely.");
    render("side_chat", &st, 1500);
    render_rot("side_chat_cw", &st, 1500, 1);
    render_rot("side_chat_ccw", &st, 1500, 2);

    // 8. chat picker sheet open
    {
        ui_chat_item_t items[6];
        memset(items, 0, sizeof(items));
        items[0].is_new = 1;
        snprintf(items[0].title, sizeof(items[0].title), "New side chat");
        items[1].is_main = 1;
        snprintf(items[1].title, sizeof(items[1].title), "Start chat with Muse");
        snprintf(items[2].id, sizeof(items[2].id), "b073eb21-90d0-428c-871a-cc53979f7595");
        snprintf(items[2].title, sizeof(items[2].title), "Plan Christmas gifts for Nicky");
        items[2].is_current = 1;
        items[3].unread = 1;
        snprintf(items[3].id, sizeof(items[3].id), "07c189a2-a453-4296-ada1-6b7b89b2d9f8");
        snprintf(items[3].title, sizeof(items[3].title), "Find the latest software version");
        items[4].pinned = 1;
        snprintf(items[4].id, sizeof(items[4].id), "ed9e4d1a-8e5b-4d44-960d-bbaa5fd824f9");
        snprintf(items[4].title, sizeof(items[4].title),
                 "A very long side chat title that has to be truncated with an ellipsis");
        ui_chats_set(items, 5, 0, 1);
        ui_chat_picker_open();
        render("picker", &st, 1700);
        render_rot("picker_cw", &st, 1700, 1);
        render_rot("picker_ccw", &st, 1700, 2);
        ui_chat_picker_close();
    }

    // 9. brand-new side chat (empty state)
    ui_chat_set_active("11111111-2222-3333-4444-555555555555", "New side chat", 1, 1);
    begin_state(&st, MUSE_STATUS_READY, "online", 1, 0, 1);
    render("new_side", &st, 1900);
    render_rot("new_side_cw", &st, 1900, 1);
    ui_chat_set_active("", "Main chat", 0, 0);
    ui_chats_set(NULL, 0, 0, 1);

    begin_state(&st,MUSE_STATUS_READY,"online",1,0,1);
    ui_history_push(1,"The Moon travels around Earth about once a month. Its shape looks different each night because we see different portions of the sunlit half. Look for the thin crescent low in the west just after sunset.");
    ui_draw(&st,5000);
    ui_handle_touch(1,0,0,50,32);
    ui_handle_touch(0,0,1,0,0);
    render("reader",&st,5100);
    render_rot("reader_cw",&st,5100,1);
    render_rot("reader_ccw",&st,5100,2);
    muse_choices_t q={.generation=1,.count=2,.label={"Show the phases","Tell me about eclipses"}};
    ui_choices(&q);
    render("choices",&st,5200);
    render_rot("choices_cw",&st,5200,1);
    ui_shutdown();
    return 0;
}
