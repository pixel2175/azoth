/* See licenses/LICENSE.dwm for copyright and license details. */
#ifndef AZOTH_UTIL_H
#define AZOTH_UTIL_H

#include <stddef.h>
#include <xkbcommon/xkbcommon.h>

#define MAX(A, B)               ((A) > (B) ? (A) : (B))
#define MIN(A, B)               ((A) < (B) ? (A) : (B))
#define LENGTH(X)               (sizeof X / sizeof X[0])
#define END(A)                  ((A) + LENGTH(A))

void die(const char *fmt, ...);
void *ecalloc(size_t nmemb, size_t size);
int fd_set_nonblock(int fd);
xkb_keysym_t keymap_get_one_sym_by_level(struct xkb_keymap *keymap,
        xkb_keycode_t key, xkb_layout_index_t layout, xkb_level_index_t level);

#endif
