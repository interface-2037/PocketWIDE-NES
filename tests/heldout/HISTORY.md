# Held-out runs

| # | Level set | Frozen at | Result | What it cost |
|---|---|---|---|---|
| 1 | `variants/heldout.json`: ISLAND (4 rooms) and MINES (7 rooms), new room designs | 7252e3b | 19 of 21 checks. Every tile map exact (ISLAND 3,840 cells, MINES 6,720), the view on the right camera on all 1,070 shown frames, banner and fill exact, nothing without the package. Failed: the check that ties the view's lag to the bench's extra replay frames | 27 lines of level data and 29 lines of facts, written in a few minutes; `pwnes make` accepted the facts on the first try; no change to the generator, decoder, FPGA or firmware; about 30 minutes of simulation |
| 2 | `variants/heldout2.json`: CAVE (2 rooms, 512 px, narrower than the docked view) then VALLEY (5 rooms), kinds swapped | 2399c7c | 20 of 21. Every tile map exact (CAVE 1,920 cells, VALLEY 4,800), handheld view exact on all 1,082 shown frames, the lag check passed. Failed: docked view in CAVE on 151 frames | 26 lines of level data, facts copied from run 1 and edited (5 values); `pwnes make` accepted them on the first try; no generator, decoder, FPGA or firmware change; about 20 minutes of simulation |
| 3 | `variants/heldout3.json`: SHORE (3 rooms), then GROTTO (1 room, narrower than both views) | 2072a9c | 19 of 21. Every tile map, the view on every shown frame, the lag, banner, fill and no-package checks passed. Failed: first wide frame 33, over the 30 allowed | level data and facts as before (5 values changed), accepted first try; about 20 minutes of simulation |
| 4 | `variants/heldout4.json`: TUNNEL (5 rooms), then FIELD (3 rooms) | 1ae93a3 | **21 of 21.** Tile maps exact (TUNNEL 4,800 cells, FIELD 2,880), the view on the game's camera on every shown frame docked and handheld, banner, fill, door transition, nothing without the package | 23 lines of level data, 5 facts values changed from run 1's file, accepted first try; no generator, decoder, FPGA or firmware change since the first freeze; about 20 minutes of simulation |

Cause of run 1's failure: a mistake in the test, not in the package. `check_rooms.py` assumed the bench's extra
replay frames all come after the first shown frame. In run 1, 2 of the 12 came at power-on, before it, so the
offset started at 4 instead of 2. The relation that holds in every run so far is offset = 2 + extra frames (PWIDE
DEMO and the synthetic game, whose replays add none, show 2). Fixed in `check_rooms.py`; with the fix run 1 passes
21 of 21 and the first PWIDE ROOMS run still passes 21 of 21. Then refrozen (generator, decoder and the test
harness) and a fresh level set added, as the Phase 2 rule asks.

Cause of run 2's failure: again the test, not the package. CAVE is 512 pixels wide, narrower than the 640-pixel docked
view. The decoder centres such a level (view x = -64), as designed and documented; `check_rooms.py`'s reference rule
clamped it to 0 instead. Fixed (`view_x` in `check_rooms.py`, the decoder's rule); with the fix runs 1 and 2 and the
first PWIDE ROOMS run all pass 21 of 21. Refrozen, and a third level set added.

Cause of run 3's failure: the test again. The 30-frame limit was compared with bench frames, which include the frames
the replay adds at power-on (8,192 CHR RAM writes). In the game's own frames the first wide frame was 28 (runs 1-2:
28 and 27, the first PWIDE ROOMS run 29). Fixed: the check subtracts the power-on replay frames it already measures.
With the fix all four runs pass 21 of 21. The rest of `check_rooms.py` was read again for any other comparison of
bench frames with game frames before refreezing.
