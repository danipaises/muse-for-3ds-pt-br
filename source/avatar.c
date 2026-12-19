// avatar.c - decode the current Muse avatar JPEG (VM Gadget API), remove its
// white backdrop so it sits on the UI, hand it to the UI and cache it on SD.

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_FAILURE_STRINGS
#include "stb_image.h"

#include "avatar.h"
#include "muse_link.h"
#include "ui.h"

#define AVATAR_JPG_PATH "sdmc:/paises-muse/avatar.jpg"
#define AVATAR_META_PATH "sdmc:/paises-muse/avatar.txt"
#define AVATAR_MAX_BYTES (512 * 1024)
#define AVATAR_MIN_EDGE 16
#define AVATAR_MAX_EDGE 512

static char s_cached_vm[160];
static int64_t s_cached_rev;
static int s_local;
static char s_current_vm[160];

static uint8_t *read_file(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long sz = ftell(f);
    if (sz <= 4 || sz > AVATAR_MAX_BYTES) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (got != (size_t)sz) {
        free(buf);
        return NULL;
    }
    *out_len = got;
    return buf;
}

// Remove the uniform white studio backdrop connected to the image border
// (same idea as the SDK's conservative white matting): flood fill from the
// edges through near-white, low-chroma pixels and make them transparent. The
// character's cream fur is darker/warmer, and enclosed highlights are not
// reachable from the border, so they stay opaque.
static void matte_white(uint8_t *rgba, int w, int h)
{
    const int T = 226; // minimum channel value to count as white
    const int C = 22;  // maximum channel spread to count as neutral
    size_t n = (size_t)w * (size_t)h;
    uint8_t *bg = (uint8_t *)calloc(n, 1);
    int32_t *queue = (int32_t *)malloc(n * sizeof(int32_t));
    if (!bg || !queue) {
        free(bg);
        free(queue);
        return;
    }
    int head = 0, tail = 0;
    #define AV_IS_BG(i) do { \
        const uint8_t *p_ = rgba + (size_t)(i) * 4; \
        int mn_ = p_[0] < p_[1] ? p_[0] : p_[1]; if (p_[2] < mn_) mn_ = p_[2]; \
        int mx_ = p_[0] > p_[1] ? p_[0] : p_[1]; if (p_[2] > mx_) mx_ = p_[2]; \
        bg_ok_ = (mn_ >= T && mx_ - mn_ <= C); \
    } while (0)
    for (int x = 0; x < w; x++) {
        for (int e = 0; e < 2; e++) {
            int y = e ? h - 1 : 0;
            int i = y * w + x;
            if (bg[i])
                continue;
            bool bg_ok_ = false;
            AV_IS_BG(i);
            if (bg_ok_) {
                bg[i] = 1;
                queue[tail++] = i;
            }
        }
    }
    for (int y = 0; y < h; y++) {
        for (int e = 0; e < 2; e++) {
            int x = e ? w - 1 : 0;
            int i = y * w + x;
            if (bg[i])
                continue;
            bool bg_ok_ = false;
            AV_IS_BG(i);
            if (bg_ok_) {
                bg[i] = 1;
                queue[tail++] = i;
            }
        }
    }
    while (head < tail) {
        int i = queue[head++];
        int x = i % w, y = i / w;
        int nx[4] = {x - 1, x + 1, x, x};
        int ny[4] = {y, y, y - 1, y + 1};
        for (int k = 0; k < 4; k++) {
            if (nx[k] < 0 || nx[k] >= w || ny[k] < 0 || ny[k] >= h)
                continue;
            int j = ny[k] * w + nx[k];
            if (bg[j])
                continue;
            bool bg_ok_ = false;
            AV_IS_BG(j);
            if (bg_ok_) {
                bg[j] = 1;
                queue[tail++] = j;
            }
        }
    }
    #undef AV_IS_BG
    for (size_t i = 0; i < n; i++)
        if (bg[i])
            rgba[i * 4 + 3] = 0;
    free(bg);
    free(queue);
}

static int decode_and_show(const uint8_t *jpeg, size_t len, int matte)
{
    if (len == 0 || len > AVATAR_MAX_BYTES)
        return -1;
    int w = 0, h = 0, comp = 0;
    if (!stbi_info_from_memory(jpeg,(int)len,&w,&h,&comp) ||
        w < AVATAR_MIN_EDGE || h < AVATAR_MIN_EDGE || w > AVATAR_MAX_EDGE || h > AVATAR_MAX_EDGE)
        return -1;
    unsigned char *rgba = stbi_load_from_memory(jpeg, (int)len, &w, &h, &comp, 4);
    if (!rgba)
        return -1;
    if (w < AVATAR_MIN_EDGE || h < AVATAR_MIN_EDGE || w > AVATAR_MAX_EDGE || h > AVATAR_MAX_EDGE) {
        stbi_image_free(rgba);
        return -1;
    }
    if (matte) matte_white(rgba, w, h);
    ui_set_avatar(rgba, w, h);
    stbi_image_free(rgba);
    return ui_has_avatar() ? 0 : -1;
}

void avatar_init(void) { ui_clear_avatar(); }

int avatar_forget(void)
{
    if (!s_local) ui_clear_avatar();
    s_current_vm[0] = 0;
    memset(s_cached_vm,0,sizeof(s_cached_vm));
    s_cached_rev=0;
    int bad = remove(AVATAR_JPG_PATH) && errno != ENOENT;
    if (remove(AVATAR_META_PATH) && errno != ENOENT) bad=1;
    return bad;
}

static void load_cached(const char *owner)
{
    size_t len = 0;
    uint8_t *jpg = read_file(AVATAR_JPG_PATH, &len);
    if (!jpg)
        return;
    FILE *f = fopen(AVATAR_META_PATH, "r");
    if (f) {
        char vm[160];
        long long rev = 0;
        if (fscanf(f, "%159s %lld", vm, &rev) == 2) {
            snprintf(s_cached_vm, sizeof(s_cached_vm), "%s", vm);
            s_cached_rev = (int64_t)rev;
        }
        fclose(f);
    }
    if (!s_cached_vm[0] || strcmp(owner,s_cached_vm) || (!s_local && decode_and_show(jpg, len, 1) != 0)) {
        // Corrupt or unreadable cache: drop it and keep the built-in Jolly.
        remove(AVATAR_JPG_PATH);
        remove(AVATAR_META_PATH);
        s_cached_vm[0] = '\0';
        s_cached_rev = 0;
    }
    free(jpg);
}

void avatar_on_connected(const char *vm_id)
{
    snprintf(s_current_vm, sizeof s_current_vm, "%s", vm_id ? vm_id : "");
    if (vm_id && *vm_id && !s_cached_vm[0]) load_cached(vm_id);
    if (!vm_id)
        vm_id = "";
    if (s_cached_vm[0] && strcmp(s_cached_vm, vm_id) != 0) {
        // Cache belongs to another VM/account: hide it and forget it.
        if (!s_local) ui_clear_avatar();
        remove(AVATAR_JPG_PATH);
        remove(AVATAR_META_PATH);
        s_cached_vm[0] = '\0';
        s_cached_rev = 0;
    }
    int same = s_cached_vm[0] && strcmp(s_cached_vm, vm_id) == 0;
    muse_avatar_set_revision(same ? s_cached_rev : 0);
}

void avatar_on_fetched(const uint8_t *jpeg, size_t len, int64_t updated_ms)
{
    if (!jpeg || len == 0 || len > AVATAR_MAX_BYTES)
        return;
    if (!s_local && decode_and_show(jpeg, len, 1) != 0) {
        // Keep whatever avatar is on screen; the next refresh tries again.
        return;
    }
    muse_avatar_set_revision(updated_ms);
    // Never expose a new image with the previous owner's metadata.
    if (remove(AVATAR_META_PATH) && errno != ENOENT) return;
    FILE *f = fopen(AVATAR_JPG_PATH,"wb");
    if (!f) return;
    int ok = fwrite(jpeg,1,len,f)==len;
    if (fclose(f) || !ok) return;
    f=fopen(AVATAR_META_PATH,"w");
    if (!f) return;
    ok = fprintf(f,"%s %lld\n",muse_vm_id(),(long long)updated_ms)>0;
    if (fclose(f) || !ok) { remove(AVATAR_META_PATH); return; }
    snprintf(s_cached_vm,sizeof(s_cached_vm),"%s",muse_vm_id());
    s_cached_rev=updated_ms;
}

int avatar_show_local(int enabled)
{
    if (!enabled) {
        s_local = 0;
        ui_clear_avatar();
        if (s_current_vm[0]) load_cached(s_current_vm);
        return 0;
    }
    const char *paths[] = {"sdmc:/paises-muse/personal.png", "sdmc:/paises-muse/personal.jpg"};
    for (unsigned i = 0; i < sizeof paths / sizeof paths[0]; i++) {
        size_t size = 0;
        uint8_t *data = read_file(paths[i], &size);
        if (!data) continue;
        int result = decode_and_show(data, size, 0);
        free(data);
        if (!result) { s_local = 1; return 0; }
    }
    return -1;
}
