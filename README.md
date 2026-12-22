# Shantae TV Player

Runs the unreleased plug-and-play TV game **Shantae TV** (WayForward, 2003-2004) as a standalone Windows program. The build surfaced in February 2024 but only gave a black screen in emulators.

| | |
|---|---|
| ![Title screen](screenshots/title.png) | ![Forest level](screenshots/forest.png) |
| ![Harpy form](screenshots/harpy.png) | ![Developer menu](screenshots/menu.png) |

## How to play

1. Download `ShantaeTV-player.zip` from this repository's Releases and unzip it.
2. Get the original `Shantae.bin` (1,581,162 bytes) from [DevEd2's Internet Archive upload](https://archive.org/details/shantae-tv).
3. Put it next to `ShantaeTV.exe` and open the exe.

**No game data is included here.** Your `Shantae.bin` is never modified: the fix is applied in memory.

## Controls

| Action | Keyboard | Xbox pad | PlayStation pad |
|---|---|---|---|
| Move, duck | Arrows | D-pad / stick | D-pad / stick |
| Jump (fly as the harpy) | Z | A | Cross |
| Hair whip | X | X | Square |
| Fireball | C | B | Circle |
| Transform (hold to turn back) | V | Y | Triangle |
| Start | Enter | Menu | Options |

F11 full screen, P pause, M mute, F2 restart, F1 controller info, Esc leave full screen or quit.

## Things to find

- A playable harpy transformation.
- A developer menu: in the level, hold Transform and press Start.
- Unfinished credits ("GAME NAME / GBA", "PUBLISHED BY / SOMEONE").
- A 2004 copyright on the title screen, a year after the 2003 Toy Fair.

## Why it was a black screen

Nothing needed to boot was missing. The build was linked with its graphics and sounds at different addresses from the ones its code uses.

The graphics loader at `0x5DB0` hardcodes bank 9, offset 0. The graphics block is actually at `0x0914F6`, so the loader reads ADPCM data as a resource table, gets a bogus length and copies over the stack. The hardcoded sound addresses are wrong too, but the gaps between them match the real sound block sizes exactly.

All addresses are 16-bit word addresses. `Shantae.bin` matches the S-record file byte for byte.

| Block | In the file | Where it needs to be |
|---|---|---|
| Music | `010000-0914F5` | `040000` |
| Effect | `0C08BD-0C1034` | `0C14F6` |
| Effect | `00C4F3-00EF0F` | `0C1C6E` |
| Effect | `0BD4D4-0BF074` | `0C468B` |
| Effect | `0C0090-0C08BC` | `0C622C` |
| Effect | `0BF075-0C008F` | `0C6A59` |
| Effect | `0BB552-0BD4D3` | `0C7A74` |
| Effect | `0B485E-0B94DF` | `0C99F6` |
| Effect | `00EF10-00FB1E` | `0CE678` |
| Effect | `0B94E0-0BB551` | `0CF287` |
| Graphics | `0914F6-0B485D` | `0E0000` (any free 64K-aligned bank works) |

Three words change so the loader uses the new graphics bank:

| Address | Old | New |
|---|---|---|
| `5DB5` | `2400` | `3800` |
| `5ECB` | `14F6` | `0000` |
| `5ECC` | `0009` | `000E` |

The sound addresses come from the game's own code. The original graphics address is unknown; `0E0000` was chosen because it is free.

**Hardware used:** Sunplus SPG2xx, vblank interrupt, sprite DMA, two tile layers, sprites, ADPCM audio and the random number register. Input is read as port A OR (port C bits 0-2, shifted left 7): `001` left, `002` right, `004` up, `008` down, `020` whip, `040` fireball, `080` jump, `100` transform, `200` start.

## Accuracy

The core was compared with MAME 0.264 using identical inputs. In the last comparison 19 of 24 sampled frames were pixel-identical and the rest differed by under 2%, from randomly placed enemies. Audio correlated at 99.9%.

## Building

Needs mingw-w64: `cd src && sh build.sh`

## Credits and license

- [DevEd2](https://github.com/DevEd2) released the build.
- Chip behaviour is based on [MAME](https://github.com/mamedev/mame)'s unSP and SPG2xx devices by Segher Boessenkool, Ryan Holtz, David Haywood, Jonathan Gevaryahu and others.
- The fix and player were made with help from Claude (AI).

Code is under the GNU GPL, version 2 or later. See [LICENSE](LICENSE).

Shantae belongs to WayForward and Matt Bozon. This is an unofficial fan preservation project.
