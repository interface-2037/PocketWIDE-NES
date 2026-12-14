#ifndef FW_CORE_H
#define FW_CORE_H
#include "fw_hw.h"
struct fw_in {
    int area, cam_x, cam_y, pl_x, pl_y;   /* raw RAM words ($14; $1C/$1D, $1E/$1F, $402/$403, $404/$405) */
    int scroll_x, scroll_y, nt_sel;        /* $FD, $FC, $F1 */
    int mirroring, bg_on;
    int docked;                            /* 1: 640-wide docked view, 0: 400-wide handheld view */
    int nt_since_area;                     /* nametable writes since the game last wrote $14 (saturates at 65535) */
};
struct fw_out { int show, ready, vx, vy, cx, cy; uint64_t region; };
void fw_frame(const struct fw_in *in, struct fw_out *out, int exact);
void fw_reset(void);
int fw_idle(int n);
#endif
