// Where a guest address is on the host, for hooks that read the game's memory themselves.
//
// Guest addresses from 0xE0000000 up (the 4 KB-page view of the physical memory) sit REX_PHYS_HOST_OFFSET further on - 4 KB on Windows,
// 0 on Android. The game's own loads add it; plain `base + address` there reads a page early. What of the game's lies that high:
// - the replay recorder's block heap (F9EC0000 up);
// - a file from the file cache's fallback memory (model_mem.cpp LoaderCacheFallback), and the raw bytes a decoder or look-up is given;
// - a model's data in a wrestler's full heap (17-22), a block of 64 KB or more of heap 12, an HCTP room's effects (heap 40), and
//   allocator 128's vertex data and textures: the physical fallback memory (caw_limits.h FallbackBlock without `cpu`);
// - a picture or part of the Created Superstar editor when its heap (42) is full (CawHeapFallback).
// Never: people, their matrices (heaps 29-34), weapons, the stage and its objects, screens, saves, the match's tables - below 0xE0000000.
#pragma once

#include <cstdint>

#include <rex/ppc.h>

#include "generated/default/svr2011_init.h"

namespace svr2011 {
inline uint8_t* GuestMem(uint8_t* base, uint32_t a) { return base + a + REX_PHYS_HOST_OFFSET(a); }
inline const uint8_t* GuestMem(const uint8_t* base, uint32_t a) { return base + a + REX_PHYS_HOST_OFFSET(a); }
}  // namespace svr2011
