# Castlevania II: Simon's Quest (USA): wide-view package

MMC1, 128 KB PRG, 128 KB CHR ROM. SHA-256 (no header) f014d4746b2c16f27f87330827091d28720199b5d9d9f5f41cb1fd9f6d97e3f6, device fingerprint 73B71F15.

| Fact | Where | Checked by |
|---|---|---|
| Set of maps $30 (0-5): 0 towns, 1 mansions, 2 to 4 the country, 5 the castle | RAM; place set up at $D15B | picture check in all sets |
| The map's header: pointer $70/$71: width and height in screens, then width x (height + 1) screen pointers, all in bank 2 or in $F7C0-$FBFF | $D195, $D40C, $D418 | picture and margins in all 79 maps |
| A screen: 8 x 7 blocks of 32 x 32 pixels, one byte each | bank 2 | same |
| Blocks: $F7D1 + 4 x set points into bank 4: byte 0 the distance to the tiles, from byte 1 an attribute byte a block, tiles 16 a block | $F7D1 | same |
| Camera: across $53/$54, down $56 + 224 x $57; the scroll given to the NES is $FD = $53 and $FC = (down - 13) mod 240 | $D2BE | every frame |
| Nametables: a ring; map row R is in row R mod 30, column C in column C mod 64 | $D2BE and the loaders | every frame |
| In a map: $18 = 5 with $2C = 3, or 4 to 7 while day turns to night or back, and $21 = 0. $2C = 1 is also the GAME START text after a lost life | $CC24 | restarts, exits, random play |
| Background tiles: a 4 KB CHR bank a set: 0, 8, 2, 4, 6, $B | $CCE9 | picture check |

**On screen.** Every town, mansion, wood and castle map widens to all sides, up to the map's edges. The view is 360 lines high, so it also shows
more above and below. A map smaller than the view stands in the middle on black. There is no status bar to move: the energy marks are sprites and stay where the normal
picture has them. Text windows and the menu are drawn by the game into the normal picture and show as they are.
Normal picture: title, name entry, GAME START, passwords, game over, and the short blank between maps.

**How it works.** A whole map (at most 128 x 112 tiles) fits the tile map, so it is painted once when a map is entered. Every frame the NES's own tiles are copied over it.
In maps higher than one screen the rows at the very top and bottom of the NES picture (up to 16 lines at the top, 23 at the bottom) are not copied, because the game leaves old rows
or wrong colors there (a TV hid them); the wide picture shows the map's own tiles there instead.
Maps one screen high don't move up or down, so all their rows are copied, with one exception: the upper way out of some 2 x 2 woods ($E7A3-$E7DA keeps the lines in $56)
leaves the camera up to 39 lines too low in the next maps. Then only the rows on the screen are copied, because the game hasn't loaded the ones above.

**Known.**
- Blocks that change (opened by holy water, for example) stay beside the normal picture as last seen, or as the map has them before you get there.
- Enemies and people appear at the edge of the normal picture, as the game makes them there.
- When the game runs late, the NES can show part of one frame out of place (seen once, set 2 map 14, the same with the first package). The wide picture is right there.
- One line of one frame in set 0, map 13 differs from the NES picture: the NES draws that line wrong itself.
- Entered by force with a low camera, set 4 map 7 shows leftover tiles under the map's end on the NES. The wide picture is black there.

**Checked** with `check/cv2check.cpp` (a model of the core, not the RTL, not a Pocket): all 79 maps walked from end to end with the game's own camera routines, docked and handheld;
random buttons through exits, restarts and the menu in all maps, docked and handheld; slow frames; state loads; lost lives; all 47 maps one screen high entered with the camera 17, 25 and 39 lines too low (`LOWY`).
