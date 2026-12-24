/* Parameter block of the generic map decoder (pwdec.c), version 1. Written by `pwnes make` from a facts file and
 * appended to the precompiled decoder image, so a game in a supported family needs no C of its own.
 * All fields are little-endian u32 (signed where noted). Offsets are in the PRG copy (0x1000_0000 + offset),
 * where the package's DMA table puts the ROM windows. tools/pwnes/decoder.py packs the same layout. */
#ifndef PWDEC_H
#define PWDEC_H
#include <stdint.h>

#define PWDP_MAGIC 0x50445750u   /* "PWDP" */
#define PWDP_VERSION 1u
#define PWDP_LEVELS 8
#define PWDP_BANDS 8
#define PWDP_BANNER 64

enum { FMT_RLE_ROWS = 1, FMT_TILEMAP = 2, FMT_METATILE_ROOMS = 3 };
enum { CAM_HW = 0, CAM_ROOMS = 1 };

struct pwdp {
    uint32_t magic, version, size;
    /* levels: which one shows follows the area byte (capture slot 0); level_area[i] = 0xFFFFFFFF matches any */
    uint32_t nlevels, level_area[PWDP_LEVELS], level_off[PWDP_LEVELS], level_w[PWDP_LEVELS], level_h[PWDP_LEVELS];
    uint32_t format;
    /* rle-rows: per level, skip hdr bytes, then rows of {count, tile, palette} ended by count 0 */
    uint32_t rle_skip;
    /* tilemap: one byte per tile; order 0 rows, 1 columns; line = bytes from one row (column) to the next */
    uint32_t tm_order, tm_line;
    /* palette: mode 0 fixed (pal_fixed), 1 bands by tile row (band_end exclusive, band_pal), 2 a parallel byte array
     * at level offset + pal_off with the same layout (low 2 bits) */
    uint32_t pal_mode, pal_fixed, pal_off, nbands, band_end[PWDP_BANDS], band_pal[PWDP_BANDS];
    /* metatile-rooms: defs: 4 tile bytes (TL, TR, BL, BR) + 1 palette byte at mt_defs + i * mt_stride; rooms: room_w x
     * room_h metatile indices (rows) at rooms_off + r * room_stride; the level is a (W / 2 room_w) x (H / 2 room_h) grid of room
     * numbers (bytes, row by row) at its level offset, 0xFF = no room (empty tile) */
    uint32_t mt_defs, mt_stride, room_w, room_h, rooms_off, room_stride, grid_w_unused, grid_h_unused, empty_tile, empty_pal;
    /* outside the level: rows above and below (fill_rows of each) and the columns beside it */
    uint32_t fill_rows, above_tile, above_pal, below_tile, below_pal, side_tile, side_pal;
    /* the confirmation banner: tiles on one world row, repeated every banner_repeat columns across 256; 0xFFFF in
     * a cell leaves it as painted */
    int32_t banner_row;
    uint32_t banner_repeat, banner_pal, banner_len;
    uint16_t banner[PWDP_BANNER];
    /* camera: yrows 1 = y in rows of 240 lines, 2 = y fixed at 0 (with CAM_ROOMS, the program camera); CAM_HW the hardware camera as the config block sets it (shifts, rows of 240); CAM_ROOMS adds a room
     * index from a capture slot: x = slot(roomx_src) * room_px_w + hardware x, same for y; the program camera then
     * places the NES picture (a frame late) */
    uint32_t cam_mode, xsh, ysh, yrows, roomx_src, roomy_src, room_px_w, room_px_h;
    /* vertical view: 0 follow the camera (clamped to the level), 1 the level centred (short levels, banner above) */
    uint32_t view_y_mode;
    uint32_t xmask, ymask;                /* camera bits the RAM bytes give (0 = all 11) */
};
#endif
