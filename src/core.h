/* Shantae TV player - minimal Sunplus SPG2xx core. SPDX-License-Identifier: GPL-2.0-or-later
   Behaviour follows MAME's unSP / SPG2xx devices (Segher Boessenkool, Ryan Holtz,
   David Haywood, Jonathan Gevaryahu, Andrew Gardner, Aaron Giles). */
#ifndef CORE_H
#define CORE_H
#include <stdint.h>
#include <stddef.h>
enum { K_LEFT=1,K_RIGHT=2,K_UP=4,K_DOWN=8,K_WHIP=0x20,K_FIRE=0x40,K_JUMP=0x80,K_SMOKE=0x100,K_START=0x200 };
#define SW 320
#define SH 240
#define ARATE 70312.5
/* returns NULL if ok, otherwise a message */
const char *core_load(const uint8_t *file, size_t len);
void core_reset(void);
/* runs one 60 Hz frame; pix is SW*SH 0x00RRGGBB; audio is interleaved stereo at ARATE.
   returns number of stereo samples written (max 1300) */
int core_frame(uint32_t *pix, int16_t *audio, unsigned keys);
extern const char *core_error; extern unsigned core_error_pc;
uint16_t core_peek(uint32_t a);
#endif
