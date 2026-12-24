# Mega Man 2 (USA, Legacy Collection file): wide-view package

Mapper 1, 256 KB PRG, CHR RAM. SHA-256 (no header) 42e2931d...24063, device fingerprint 110C1B30.
All 14 stages' maps (29 KB) sit in the PRG copy from the start: the package does no DMA while the game runs.

| Fact | Where | Checked by |
|---|---|---|
| Stage $2A (0-7 robots, 8-13 Wily); bank = stage & 7 | $C45D | all 14 stages |
| Blocks of 2 x 2 metatiles $8000, attributes $8400, pages of 8 x 8 blocks by column from $8500 | $C96B, $CA16 | cells painted ahead against the nametables |
| Metatile m = tiles 4m (upper left), +1 (lower left), +2 (upper right), +3 (lower right) | $C96B | same |
| Rooms $B400: pages - 1, next room $40 below, $80 above, $20 right | $C7A4, $82CC, $82D0 | every room change of 14 stages |
| Wily's stages start at a later room and page of the same banks | $BB33, $BB09 | same |
| Camera $1F in page $20; $22 vertical, 4 lines a frame over 240 lines, $37 = 1 up, 3 down | $D03B, $9185 | picture check, every frame |
| In a stage: the main loop's return address at $01FE is $8128-$8267, or $C1F0-$C213 after a boss | bank 14 $8104-$8265 | shown and hidden at the right frames |
| Wily's fifth stage has its own main loop, $8223-$8267; $2A is the rematch boss's stage for 48 frames on the way in ($839A) | bank 14 | all eight doors, in and out |
| The pause menu writes only sprite tiles (CHR $0000-$0FFF) | bank 13 | menu opened in all 14 stages |
| Slow frames: the NMI writes neither scroll nor tiles while $1D is not 0 | $CFF6 | 400-1,170 slow frames a stage |
| $B1 boss state | $C5A9 | Wily's bosses |

**On screen.** Rows of rooms widen to both sides, doors and boss corridor included; rooms one screen wide show the rooms
above and below. Changing rooms slides the view. The pause menu works over the wide view. Normal picture: title,
stage select, password, weapon and ending screens, and the bosses of Wily's castle ($B1 set), some of which are
drawn with a moving background.

**Known.** During an up or down change the game shows a half-drawn row at the edge; the view shows the finished one.
A door further on can look open or shut until the game draws it. Other releases of Mega Man 2 have another fingerprint and
are refused.
