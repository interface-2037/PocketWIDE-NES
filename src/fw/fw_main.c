/* wide view controller: the main loop on the soft CPU inside the Pocket core.
 * Once per NES frame, after the game's scroll writes in the vertical blank: read the game's camera,
 * player and scroll (the hardware snapshots them at each scroll write), run fw_frame, and send the
 * view to the picture side, which takes it at the start of its next frame. */
#include <stdint.h>
#include "fw_hw.h"
#include "fw_core.h"

static void publish(const struct fw_out *o)
{
    if (o->show) {
        HW_IO[IO_VX] = (uint32_t)o->vx;
        HW_IO[IO_VY] = (uint32_t)o->vy;
        HW_IO[IO_CX] = (uint32_t)o->cx;
        HW_IO[IO_CY] = (uint32_t)o->cy;
        HW_IO[IO_REG_LO] = (uint32_t)o->region;
        HW_IO[IO_REG_HI] = (uint32_t)(o->region >> 32);
    }
    HW_IO[IO_COMMIT] = o->show ? 1u : 0u;
}
#define FW_PUBLISH(o) publish(o)
#include "fw_core.c"

int main(void)
{
    struct fw_in in;
    struct fw_out out;
    for (;;) {
        HW_IO[IO_COMMIT] = 0;
        fw_reset();
        while (!(HW_IO[IO_STATUS] & 8))         /* wait for the game */
            ;
        uint32_t frame = HW_IO[IO_FRAME], loads = HW_IO[IO_LOADS];
        while (HW_IO[IO_STATUS] & 8) {
            /* a save-state load (or a wake from sleep) puts the game somewhere else: the hardware's copies
             * were refreshed by the load itself, so start over from them, with no wait for the camera */
            if (HW_IO[IO_LOADS] != loads) {
                loads = HW_IO[IO_LOADS];
                HW_IO[IO_COMMIT] = 0;
                fw_reset();
            }
            while (HW_IO[IO_FRAME] == frame)    /* the next vertical blank; meanwhile paint the area */
                fw_idle(8);
            frame = HW_IO[IO_FRAME];
            /* the game writes its scroll in the vertical blank: wait for that write, or line 260 */
            uint32_t snap = HW_IO[IO_SNAPCNT];
            for (;;) {
                uint32_t line = HW_IO[IO_LINE];
                if (HW_IO[IO_SNAPCNT] != snap || line < 241 || line >= 260)
                    break;
            }
            if (HW_IO[IO_SNAPCNT] == 0)         /* no scroll write yet since the game started */
                continue;
            uint32_t st = HW_IO[IO_STATUS], sc = HW_IO[IO_SCROLL];
            in.area = (int)HW_IO[IO_AREA];
            in.cam_x = (int)HW_IO[IO_CAMX];
            in.cam_y = (int)HW_IO[IO_CAMY];
            in.pl_x = (int)HW_IO[IO_PLX];
            in.pl_y = (int)HW_IO[IO_PLY];
            in.scroll_x = (int)(sc & 0xFF);
            in.scroll_y = (int)(sc >> 8 & 0xFF);
            in.nt_sel = (int)(sc >> 16 & 0xFF);
            in.mirroring = (int)(st & 3);
            in.bg_on = (int)(st >> 2 & 1);
            in.docked = (int)(st >> 4 & 1);
            in.nt_since_area = (int)HW_IO[IO_NTAREA];
            fw_frame(&in, &out, 0);
        }
    }
}
