/* link.h - what the service tells the view, in a block of shared memory: the text of the collapsed tile, which only the
 * view can give to the unit. The counter is odd while the text is being written. */
#pragma once

#define LINK_MAP L"SensusLichessLink"
#define LINK_LOAD(p) __atomic_load_n(&(p), __ATOMIC_ACQUIRE)
#define LINK_STORE(p, v) __atomic_store_n(&(p), (v), __ATOMIC_RELEASE)

typedef struct {
  unsigned tile_seq;
  char tile_text[64];                       /* "Your move", UTF-8; "" for only the app's name */
} link_block;
