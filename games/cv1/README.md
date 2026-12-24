# Castlevania (USA): wide-view package

Mapper 2, 128 KB PRG, CHR RAM. SHA-256 (no header) 6d02738f2e95ec72506db759c2b9effbe84fcde3b9553b87e2d49bf555a83505, device fingerprint 8948390F.

| Fact | Where | Checked by |
|---|---|---|
| Stage $28 (0-18), area in the stage $46 (0 or 1), camera $2E and page $2F | RAM | picture check, every frame |
| Areas: pointer $FAFF + 2 x stage (bank 7) to the area pointers (bank 4); the columns start 24 bytes after each; 6 blocks of 32 x 32 pixels a column, tile rows 4-27, the first two rows under the status bar | bank 4, as $CFD4 and $F685 read it | painted columns against the nametables in all 19 stages |
| Blocks: $F9D6 + 2 x stage (bank 4), 17 bytes: attribute byte, then 4 x 4 tiles | $F6E4 | same |
| Ends: last page $FB8C (high digit area 0, low digit area 1), first page $FB9F + 1; a boss stops the camera earlier ($FC3A) | $9849, $9967 | camera limits reached in every area |
| Nametable of page 0: $FBB2 | $F8E5 | same |
| In play | $18 = 5, 8 (a door), 10 (the castle's gate), 12 (level end), with $1F = 0 | doors, gate, level end, death, stairs |
| The stage behind the next door: $C9BD + 2 x stage, bit 0 of the second byte is its area | $C962 | 12 doors |
| Status bar: nametable 0 rows 2-4, palette 3; its letters are tiles $D0-$FF, stored plain in the ROM (bank 1 $BA08) | $F844 | picture check |

The map facts agree with the notes of the Windows port (map of 106 screens proven there), which were compared after this was written.

**On screen.** All 19 stages widen to both sides and stop at the ends of the room, so near a door or an end wall one side is
black. Going through a door to the left is the exception: the room you leave stays visible beyond the door, in its right place. The status bar and the picture stay where the normal picture has them. The view stays wide through doors: the
next room is painted beforehand. Normal picture: title, story, map, game over, and for a moment after stairs, a death or a loaded state.

**How the status bar works.** The tile map scrolls as one, so its letters are redrawn every frame, shifted by the view's
sub-tile position, into background tiles that no area with the same graphics uses (80 or more; the bar needs at most 73).
Tiles $60-$67 are left alone because the doors use some of them.

**Known.**
- The crushers in stage 6 and the walls that can be broken are background tiles the game changes as it runs. Beside the
  normal picture they stay as they were last seen, or as the map has them before you get there.
- Enemies appear at the edge of the normal picture, as the game makes them there.
- The next room shows only once you are through the door.
- Forced slow frames can stop the game itself in any stage (seen in 0, 9, 16 and 17), at the same frame without the package: when a frame
  runs long, the game calls its sound code ($838A from $C0D2) without switching to the sound bank; five NOPs stand where that would be.
  It looks like a flaw of this version of the game; a package can't write to the NES.
- Random buttons in stage 15 stop the game in one run with the same crash, at the same frame with and without the package.
