// SPDX-License-Identifier: MIT
// UFC Undisputed 2010 loads MWo3 code overlays at 0x08D75A80 (see docs/FORMATS.md).
#pragma once
#include <stdint.h>
#include "recomp.h"

#define OVERLAY_BASE 0x08D75A80u
#define OVERLAY_END  0x08E45900u  // start of the heap section in the EBOOT

RecompFunc overlay_find_func(uint32_t addr);
uint32_t overlay_cache_tag(uint32_t addr);
