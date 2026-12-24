; PWIDE DEMO: an original NES homebrew for testing PocketWIDE NES 3.0 game packages.
; NROM-256, vertical mirroring. A 128 x 30 tile world (four screens wide) scrolls sideways as you walk.
; Left/Right walk (hold B to run), Up/Down move. After three seconds without input it walks by itself.
; The game keeps its camera in RAM ($30/$31) like any NES game; the package reads it from there.

PPUCTRL = $2000
PPUMASK = $2001
PPUSTATUS = $2002
OAMADDR = $2003
PPUSCROLL = $2005
PPUADDR = $2006
PPUDATA = $2007
OAMDMA = $4014
JOY1 = $4016

T0 = $00
T1 = $01
PTR = $02          ; 2 bytes
NMIFLAG = $10
FRAME = $11
BTN = $12
IDLE = $14         ; 2 bytes: frames without input
AUTO = $16         ; 0 off, 1 walking right, 2 walking left
PEND = $20         ; a column waits for the NMI
PCOL = $21         ; its world column
CPTR = $22         ; 2 bytes: its map data
OLDTC = $24        ; camera tile column last frame
CTRLB = $25        ; PPUCTRL base: 0 while setting up (NMI off), $80 once running
CAMLO = $30
CAMHI = $31
CAMYF = $32        ; always 0 (one screen tall)
CAMYR = $33
AREA = $40
PXLO = $50
PXHI = $51
PY = $52
PZ = $53
OAM = $0200
MAPDATA = $C006    ; column-major tiles, 30 per column, after the "PWDM" header

.org $8000
reset:
  sei
  cld
  ldx #$40
  stx $4017
  ldx #$FF
  txs
  inx
  stx PPUCTRL
  stx PPUMASK
  stx $4010
vb1:
  bit PPUSTATUS
  bpl vb1
  lda #0
  tax
clr:
  sta $00,x
  sta $0100,x
  sta $0300,x
  sta $0400,x
  sta $0500,x
  sta $0600,x
  sta $0700,x
  inx
  bne clr
  lda #$F0
clroam:
  sta OAM,x
  inx
  bne clroam
vb2:
  bit PPUSTATUS
  bpl vb2

  ; palettes
  lda PPUSTATUS
  lda #$3F
  sta PPUADDR
  lda #$00
  sta PPUADDR
  ldx #0
pal:
  lda palettes,x
  sta PPUDATA
  inx
  cpx #32
  bne pal

  ; attribute tables of both nametables: palette by row band
  lda #$23
  jsr attrs
  lda #$27
  jsr attrs

  ; the first 64 world columns into both nametables
  lda #0
  sta PCOL
fill:
  jsr colptr
  jsr putcol
  inc PCOL
  lda PCOL
  cmp #64
  bne fill

  lda #1
  sta AREA
  lda #120
  sta PXLO
  lda #144
  sta PY
  lda #0
  sta CAMLO
  sta CAMHI
  sta OLDTC
  sta PEND

  ; scroll 0, NMI on, sprites from $1000, rendering on
  lda PPUSTATUS
  lda #0
  sta PPUSCROLL
  sta PPUSCROLL
  lda #$80
  sta CTRLB
  lda #%10001000
  sta PPUCTRL
  lda #%00011110
  sta PPUMASK

main:
  lda NMIFLAG
  beq main
  lda #0
  sta NMIFLAG
  jsr readpad
  jsr move
  jsr camera
  jsr sprites
  jmp main

; ---- controller: BTN bit 7 A, 6 B, 5 Select, 4 Start, 3 Up, 2 Down, 1 Left, 0 Right
readpad:
  lda #1
  sta JOY1
  lda #0
  sta JOY1
  ldx #8
rp1:
  lda JOY1
  lsr a
  rol BTN
  dex
  bne rp1
  rts

; ---- player movement, with the walk-by-itself mode after 180 idle frames
move:
  lda BTN
  and #%00001111
  beq mv_idle
  lda #0
  sta IDLE
  sta IDLE+1
  sta AUTO
  jmp mv_go
mv_idle:
  lda AUTO
  bne mv_auto
  inc IDLE
  lda IDLE
  cmp #180
  bcc mv_go
  lda #1
  sta AUTO
mv_auto:
  lda AUTO
  cmp #1
  bne mv_al
  lda #%00000001
  sta BTN
  lda PXHI
  cmp #3
  bcc mv_go
  lda PXLO
  cmp #$E8
  bcc mv_go
  lda #2
  sta AUTO
  jmp mv_go
mv_al:
  lda #%00000010
  sta BTN
  lda PXHI
  bne mv_go
  lda PXLO
  cmp #16
  bcs mv_go
  lda #1
  sta AUTO
mv_go:
  lda #2
  sta T0
  lda BTN
  and #%01000000
  beq mv_r
  lda #4
  sta T0
mv_r:
  lda BTN
  and #%00000001
  beq mv_l
  lda PXHI           ; right edge: x <= 1000
  cmp #3
  bcc mv_r_ok
  lda PXLO
  cmp #$E8
  bcs mv_l
mv_r_ok:
  clc
  lda PXLO
  adc T0
  sta PXLO
  lda PXHI
  adc #0
  sta PXHI
mv_l:
  lda BTN
  and #%00000010
  beq mv_u
  lda PXHI
  bne mv_l_ok
  lda PXLO
  cmp #8
  bcc mv_u
mv_l_ok:
  sec
  lda PXLO
  sbc T0
  sta PXLO
  lda PXHI
  sbc #0
  sta PXHI
mv_u:
  lda BTN
  and #%00001000
  beq mv_d
  lda PY
  cmp #48
  bcc mv_d
  dec PY
  dec PY
mv_d:
  lda BTN
  and #%00000100
  beq mv_x
  lda PY
  cmp #176
  bcs mv_x
  inc PY
  inc PY
mv_x:
  rts

; ---- camera follows the player: cam = px - 120, held to 0..768; a new column when its tile column changes
camera:
  sec
  lda PXLO
  sbc #120
  sta T0
  lda PXHI
  sbc #0
  sta T1
  bpl cam_pos
  lda #0
  sta T0
  sta T1
cam_pos:
  lda T1
  cmp #3
  bcc cam_ok
  lda #3
  sta T1
  lda #0
  sta T0
cam_ok:
  lda T0
  sta CAMLO
  lda T1
  sta CAMHI
  ; tile column = cam >> 3 (0..96)
  lda CAMHI
  sta T1
  lda CAMLO
  lsr T1
  ror a
  lsr T1
  ror a
  lsr T1
  ror a
  cmp OLDTC
  beq cam_done
  bcc cam_left
  sta OLDTC
  clc
  adc #32
  cmp #128
  bcs cam_done
  sta PCOL
  jmp cam_want
cam_left:
  sta OLDTC
  sta PCOL
cam_want:
  jsr colptr
  lda #1
  sta PEND
cam_done:
  rts

; ---- CPTR = MAPDATA + PCOL * 30
colptr:
  lda #0
  sta T1
  lda PCOL
  asl a
  rol T1
  asl a
  rol T1
  asl a
  rol T1
  asl a
  rol T1
  asl a
  rol T1
  sta T0              ; T1:T0 = col * 32
  lda PCOL
  asl a
  sta PTR             ; col * 2 (col < 128)
  sec
  lda T0
  sbc PTR
  sta T0
  lda T1
  sbc #0
  sta T1              ; col * 30
  clc
  lda T0
  adc #<MAPDATA
  sta CPTR
  lda T1
  adc #>MAPDATA
  sta CPTR+1
  rts

; ---- write world column PCOL (data at CPTR) down its nametable column (increment 32)
putcol:
  lda PCOL
  and #32
  beq pc_n0
  lda #$24
  jmp pc_hi
pc_n0:
  lda #$20
pc_hi:
  ldx PPUSTATUS
  sta PPUADDR
  lda PCOL
  and #31
  sta PPUADDR
  lda CTRLB
  ora #%00001100
  sta PPUCTRL
  ldy #0
pc_lp:
  lda (CPTR),y
  sta PPUDATA
  iny
  cpy #30
  bne pc_lp
  rts

; ---- attribute table at A:$C0 from the band table
attrs:
  ldx PPUSTATUS
  sta PPUADDR
  lda #$C0
  sta PPUADDR
  ldy #0
at_row:
  ldx #8
  lda attrband,y
at_col:
  sta PPUDATA
  dex
  bne at_col
  iny
  cpy #8
  bne at_row
  rts

; ---- player: four sprites at (px - cam, py)
sprites:
  sec
  lda PXLO
  sbc CAMLO
  sta T0
  ldy PY
  dey
  sty OAM+0
  sty OAM+4
  lda #0
  sta OAM+1
  lda #1
  sta OAM+5
  lda #0
  sta OAM+2
  sta OAM+6
  sta OAM+10
  sta OAM+14
  lda T0
  sta OAM+3
  sta OAM+11
  clc
  adc #8
  sta OAM+7
  sta OAM+15
  tya
  clc
  adc #8
  sta OAM+8
  sta OAM+12
  lda #2
  sta OAM+9
  lda #3
  sta OAM+13
  rts

nmi:
  pha
  txa
  pha
  tya
  pha
  lda PEND
  beq nm_np
  jsr putcol
  lda #0
  sta PEND
nm_np:
  lda #0
  sta OAMADDR
  lda #>OAM
  sta OAMDMA
  lda PPUSTATUS
  lda CAMLO
  sta PPUSCROLL
  lda #0
  sta PPUSCROLL
  lda CAMHI
  and #1
  ora #%10001000
  sta PPUCTRL
  inc FRAME
  lda #1
  sta NMIFLAG
  pla
  tay
  pla
  tax
  pla
irq:
  rti

palettes:
  .byte $21,$30,$10,$0F, $21,$1A,$2A,$09, $21,$17,$27,$07, $21,$16,$28,$30
  .byte $21,$0F,$16,$36, $21,$0F,$12,$30, $21,$0F,$16,$36, $21,$0F,$16,$36
; attribute rows (32 pixels each): sky, sky, features, features, hills, ground x3
attrband:
  .byte $00,$00,$FF,$FF,$55,$AA,$AA,$AA

.org $FFFA
  .word nmi, reset, irq
