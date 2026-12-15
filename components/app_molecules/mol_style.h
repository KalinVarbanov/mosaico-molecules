// SPDX-License-Identifier: Apache-2.0
#pragma once

/* Design tokens of the confirmed prototype (design/molecules-prototype.html, v2):
 * neutral graphite with muted pastel accents. Colours are 0xRRGGBB. */

#include <stdint.h>

#define MOL_SCREEN 480

#define MOL_BG 0x121315
#define MOL_SURFACE 0x1B1C1F
#define MOL_SURFACE2 0x232428
#define MOL_LINE 0x26272A          /* rgba(255,255,255,.07) over the background */
#define MOL_TEXT 0xECEBE7
#define MOL_TEXT2 0xB9B7B0
#define MOL_MUTED 0x85837D
#define MOL_FAINT 0x5C5B57
#define MOL_ACCENT 0xC9C0E6
#define MOL_WARN 0xE6C79C

static const uint32_t MOL_CAT_COLOR[6] = {0xE3A9B5, 0xE6C79C, 0xA7C4DC, 0xC3B4E0, 0xB0D0A6, 0xA3D5CC};
static const char *const MOL_CAT_NAME[6] = {"Body", "Food & Drink", "Medicine", "Mind-altering", "Home & Industry",
                                            "Air & Gas"
                                           };
static const char *const MOL_ORIGIN_NAME[4] = {"Made by the body", "From nature", "Lab-made", "Nature & lab"};
