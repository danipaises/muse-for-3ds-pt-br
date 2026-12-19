#ifndef MUSE_AVATAR_H
#define MUSE_AVATAR_H

#include <stddef.h>
#include <stdint.h>

// Current Muse avatar: JPEG fetched from the VM's Gadget API (muse_link),
// decoded on-device and cached on the SD card (sdmc:/paises-muse/avatar.jpg +
// avatar.txt with "<vm_id> <updated_ms>").
//
// Call order: avatar_init() once after ui_init(); avatar_on_connected() right
// after a successful connect (drops the cache if it belongs to another VM and
// tells the link which revision is already on disk); then muse_fetch_avatar().
// New avatars arrive through the link's on_avatar callback -> avatar_on_fetched.

int avatar_forget(void);
void avatar_init(void);
int avatar_show_local(int enabled);
void avatar_on_connected(const char *vm_id);
void avatar_on_fetched(const uint8_t *jpeg, size_t len, int64_t updated_ms);

#endif
