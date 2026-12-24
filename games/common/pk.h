/* Shared by the game map programs: the copy, the tile map, captures and a few helpers. rv32i has no multiply:
 * keep to shifts and adds (rt.c holds the compiler's helpers). */
#ifndef PK_H
#define PK_H
#include <stdint.h>
#include "fw_hw.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
#define COPY   ((volatile u8 *)0x10000000)
#define ROMP   ((const u8 *)0x10000000)          /* ROM windows: they don't change under the program */
#define NT8    ((volatile u8 *)0x20000000)
#define TMAP   HW_TMAP
/* captured bytes, as of the game's last $2005 write */
static inline u32 cap_area(void) { return HW_IO[IO_AREA] & 0xFF; }          /* slot 0 */
static inline u32 cap_12(void)   { return HW_IO[IO_CAMX]; }                 /* slot 1 | slot 2 << 8 */
static inline u32 cap_34(void)   { return HW_IO[IO_CAMY]; }                 /* slot 3 | slot 4 << 8 */
static inline u32 cap_56(void)   { return HW_IO[IO_PLX]; }
static inline u32 cap_78(void)   { return HW_IO[IO_PLY]; }
static inline u32 cap_9ab(void)  { return HW_IO[IO_SCROLL]; }               /* slot 11 | slot 10 << 8 | slot 9 << 16 */
static inline int docked(void)   { return (int)(HW_IO[IO_STATUS] >> 4 & 1); }
/* tile map cell: column and row wrap at 256 */
static inline void tput(u32 col, u32 row, u32 v) { TMAP[(row & 255) << 8 | (col & 255)] = v; }
/* the NES picture's place in the view also goes to the HUD box, so sprites in the box the core cuts out for its
 * built-in games (NES x 16-23, rows 96-215) are drawn where they belong */
static inline void view_commit(int vx, int vy, int cx, int cy, u32 show)
{
    HW_IO[IO_VX] = (u32)vx; HW_IO[IO_VY] = (u32)vy;
    HW_IO[IO_CX] = (u32)cx; HW_IO[IO_CY] = (u32)cy;
    HW_IO[IO_COMMIT] = show;
}
static inline u32 hudbox(int x, int y) { return ((u32)x & 0xFFFF) | (u32)y << 16; }
#endif
