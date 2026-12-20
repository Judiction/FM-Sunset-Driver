/* FM1 Sunset Driver - the FM-1 build's placement of memory (fm1-base plat.h): the big buffers (framebuffer, delay,
 * reverb) go to the pool section. */
#pragma once
#include "plat.h"
#define SD_BIG PLAT_POOL
#define SD_DSP
