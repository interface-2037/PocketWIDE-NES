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
#include "mt_core.h"
#include "pwp.h"
int pkg_try(void);

/* Metroid: the snapshot registers hold Metroid's bytes (the hardware picks them by game) */
void mt_hold(int vx, int vy)
{
    HW_IO[IO_VX] = (uint32_t)vx;
    HW_IO[IO_VY] = (uint32_t)vy;
    HW_IO[IO_COMMIT] = 3u;
}

static void mt_run(uint32_t st)
{
    struct mt_in in;
    struct mt_out out;
    uint32_t a = HW_IO[IO_CAMX], b = HW_IO[IO_CAMY], sc = HW_IO[IO_SCROLL];
    in.area = (int)HW_IO[IO_AREA];       /* $74 */
    in.dir = (int)(a & 0xFF);            /* $49 */
    in.row = (int)(a >> 8 & 0xFF);       /* $4F */
    in.col = (int)(b & 0xFF);            /* $50 */
    in.ctrl = (int)(b >> 8 & 0xFF);      /* $FF */
    in.sx = (int)(sc & 0xFF);            /* $FD */
    in.sy = (int)(sc >> 8 & 0xFF);       /* $FC */
    in.mirroring = (int)(st & 3);
    in.bg_on = (int)(st >> 2 & 1);
    in.docked = (int)(st >> 4 & 1);
    mt_frame(&in, &out);
    if (out.show) {
        HW_IO[IO_VX] = (uint32_t)out.vx;
        HW_IO[IO_VY] = (uint32_t)out.vy;
    }
    HW_IO[IO_COMMIT] = (out.show ? 1u : 0u) | (out.solid ? 2u : 0u);
}

int main(void)
{
    struct fw_in in;
    struct fw_out out;
    for (;;) {
        HW_IO[IO_COMMIT] = 0;
        fw_reset();
        mt_reset();
        while (!(HW_IO[IO_STATUS] & 8))         /* wait for the game */
            ;
        uint32_t game = HW_IO[IO_GAME];          /* 1 Blaster Master, 2 Metroid, 0 any other game: no wide view */
        if (game == 2)
            mt_prepare();
        int settled = 0;
        if (game == 0 && (HW_IO[IO_PKG] & PKG_HOLDS)) {
            /* candidate: the core holds the game (paused, so no NES frames pass) until this program lets it go.
             * Wait for the Pocket to finish this load's slots, try the package once, then let the game go: pkg_try
             * lets it go itself after starting a package, and only returns if it didn't. If the hold times out
             * first, look again the old way below. */
            int r = PWP_NOTYET;
            while ((HW_IO[IO_PKG] & PKG_HELD) && (HW_IO[IO_STATUS] & 8) && HW_IO[IO_GAME] == 0) {
                r = pkg_try();
                if (r != PWP_NOTYET)
                    break;
            }
            HW_IO[IO_PKG_CTL] = PKG_CTL_GO;
            settled = r != PWP_NOTYET;                  /* this load's verdict is final: no further looking */
        }
        if (game == 0 && !settled) {
            /* 3.0: a package for this game? The Pocket may load it before or after the ROM, so look again
             * every half second for about 10 s while the plain picture shows. pkg_try only returns if it
             * didn't start one. */
            for (int tries = 0; tries < 20; tries++) {
                if (!(HW_IO[IO_STATUS] & 8) || HW_IO[IO_GAME] != 0)
                    break;
                int r = pkg_try();
                if (r == PWP_NONE || r == PWP_FAULT || r == PWP_BADRANGE || r == PWP_BADVER)
                    break;
                uint32_t f0 = HW_IO[IO_FRAME];
                while (HW_IO[IO_FRAME] - f0 < 30 && (HW_IO[IO_STATUS] & 8))
                    ;
            }
        }
        uint32_t frame = HW_IO[IO_FRAME], loads = HW_IO[IO_LOADS];
        while (HW_IO[IO_STATUS] & 8) {
            /* a save-state load (or a wake from sleep) puts the game somewhere else: the hardware's copies
             * were refreshed by the load itself, so start over from them, with no wait for the camera */
            if (HW_IO[IO_LOADS] != loads) {
                loads = HW_IO[IO_LOADS];
                HW_IO[IO_COMMIT] = 0;
                fw_reset();
                mt_reset();
            }
            while (HW_IO[IO_FRAME] == frame) {  /* the next vertical blank; meanwhile paint the area */
                if (game == 1)
                    fw_idle(8);
                else if (game == 2)
                    mt_idle();
            }
            frame = HW_IO[IO_FRAME];
            if (HW_IO[IO_GAME] != game)         /* the game id came after rom_ok: start over with it */
                break;
            /* the game writes its scroll in the vertical blank: wait for that write, or line 260 */
            uint32_t snap = HW_IO[IO_SNAPCNT];
            for (;;) {
                uint32_t line = HW_IO[IO_LINE];
                if (HW_IO[IO_SNAPCNT] != snap || line < 241 || line >= 260)
                    break;
            }
            if (HW_IO[IO_SNAPCNT] == 0)         /* no scroll write yet since the game started */
                continue;
            uint32_t st = HW_IO[IO_STATUS];
            if (game == 2) {
                mt_run(st);
                continue;
            }
            if (game != 1)
                continue;
            uint32_t sc = HW_IO[IO_SCROLL];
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
