/* Metroid's wide view: the map program's Metroid part (mt_core.c) */
#ifndef MT_CORE_H
#define MT_CORE_H
#include <stdint.h>

/* the PRG copy in Metroid mode: the parts of the ROM the map needs, at these places (wv_feed fills them
 * as the ROM loads), then the program's own memory */
#define MT_SLOT(b)   ((uint32_t)((b) - 1) * 0x1100)   /* banks 1-5: $9500-$95FF at +0, $A000-$AFFF at +0x100 */
#define MT_B0        0x5500                           /* bank 0 $A500-$A9FF (the world map $A53E-$A93D) */
#define MT_B7        0x5A00                           /* bank 7 $CA00-$CAFF (the area bank table $CA30) */
#define MT_SCRATCH   0x5B00                           /* to 0xC000: the program's data */
#define MT_PRG_SIZE  0xC000

struct mt_in {
    int dir, row, col, sy, sx, ctrl;   /* RAM $49, $4F, $50, $FC, $FD, $FF at the frame's scroll write */
    int area;                          /* $74 */
    int mirroring, bg_on, docked;
};
struct mt_out { int show, solid, vx, vy, cam_x, cam_y; };

void mt_frame(const struct mt_in *in, struct mt_out *out);
void mt_reset(void);
void mt_prepare(void);
int mt_idle(void);
/* supplied by the caller: show a one-colour wide frame at (vx, vy) until the next commit */
void mt_hold(int vx, int vy);
void mt_cam(int dir, int row, int col, int sy, int sx, int *cx, int *cy);
#endif
