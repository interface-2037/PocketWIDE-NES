# Contra (USA): wide-view package

Mapper 2, 128 KB PRG, CHR RAM. SHA-256 (no header) d41e28b1...e1ca9, device fingerprint 9866CB3D.

| Fact | Where | Checked by |
|---|---|---|
| Level headers, 32 bytes a level | bank 2 $B319, copied to $40-$5F | RAM against ROM in all 8 levels |
| Header: 0 kind (1 = 3D base), 1 vertical, 2-3 screen table, 4-5 supertiles, 6-7 attributes, $18 stop screen | same | painted columns and rows against the nametables |
| Screens: run-length supertile numbers (< $80 literal, $80-$EF repeat, $F0 up copy a row), 8 x 7, or 8 x 8 with 30 tile rows in the climb | bank 2 | same |
| Supertiles 4 x 4 tiles, one attribute byte | bank 3 | same |
| Camera | $65 in the screen $64; $FC vertical scroll | picture check, every frame |
| In play | $18 = 5 and $2C (level routine) 4, 8, 9 or 10; 5-7 wipe the screen, and $40 = 0 | level ends 1, 5, 6, 7 and 8, the ending, game over with one and two players |
| Boss graphics | when the camera reaches the screen in $48 (header byte 8) the game loads new tiles (table at bank 7 $CD2C, $71 not 0 while loading) and palettes ($D19E), then $48 = $FF | margin pixels against what the NES shows later |
| End of the climb | the camera stops 16-17 lines into one more screen ($DCD8 on) | the boss scroll in level 3 |
| Slow frames | a frame whose work isn't done ($1B not 0) only sets the scroll, sometimes after the picture has started ($C0B6) | 47-107 forced slow frames a level |

**On screen.** Levels 1, 5, 6, 7 and 8 widen to both sides and stop at the level's ends. Level 3 (the climb) is one screen
wide, so it shows more above and below. Levels 2 and 4 (3D bases), title, stage cards, demos and game over: normal picture.

**The boss.** The screen the boss is on uses tiles and colours that aren't loaded until the camera reaches the screen before it.
Until then the view stops at the end of that screen; when they are in, it opens up by two pixels a frame.

**Known.**
- In the climb the game leaves its top row stale for up to 8 lines; the view shows the right row there.
- When the boss colours load, everything in view changes to them, also what lies behind (levels 6, 7 and 8 show it).
- The two tanks of level 5 are part of its map: they stand ahead in the snow before they start, in the palette of that
  moment. As a tank drives, the game swaps four of its tiles every other frame (turning wheels), so they can differ from the map
  when they come in. Level 6's energy beams (columns 310 and 311) are switched on and off by the game in the same
  way ($CC77 writes both). The map holds the wheels at rest and the beams off, which is what the view shows ahead.
- Demos (the port shows them wide) use the normal picture by choice.
