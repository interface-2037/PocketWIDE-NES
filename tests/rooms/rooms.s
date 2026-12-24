; PWIDE ROOMS: a second original NES homebrew for testing PocketWIDE NES 3.0 game packages.
; UxROM (mapper 2), 64 KB PRG, 8 KB CHR RAM, vertical mirroring.
; Two areas built from 16 x 16 metatiles in screen-sized rooms (16 x 15 metatiles):
;   area 0 MEADOW, six rooms, its room list in PRG bank 1;  area 1 CAVERN, four rooms, its room list in bank 2.
;   The metatiles and the rooms themselves are in bank 1; the art is in bank 0 and goes to CHR RAM at power-on.
; Left/Right walk (hold B to run), Up/Down move. Walking into the door at an area's right end takes you to the
; other area. Left alone for three seconds, the walker paces the area on his own (he never takes the door).
; The camera is kept as a room number ($0311) and a pixel inside that room ($0312); the area is $0310.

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
T2 = $02
T3 = $03
PTR = $04          ; 2 bytes: the room's metatile column
DPTR = $06         ; 2 bytes: a metatile definition
TQ = $08
TI = $09
NT0 = $0A          ; NMI's own temporary
NMIFLAG = $10
FRAME = $11
BTN = $12
IDLE = $14
AUTO = $16         ; 0 off, 1 walking right, 2 walking left
DOOR = $17
PEND = $20         ; a column waits for the NMI
PCOL = $21         ; its tile column in the area
OLDTC = $24        ; camera tile column last frame
CTRLB = $25        ; PPUCTRL base: 0 while loading an area (NMI off), $80 while playing
CAMLO = $26
CAMHI = $27
AREAW = $28        ; the area's width in tiles (rooms x 32)
NROOMS = $29
MAXCAM = $2A       ; the last room (the camera's highest room number)
ACOL = $2B         ; attribute column address, low byte
ANT = $2C          ; its nametable's attribute page ($23 or $27)
PXLO = $50
PXHI = $51
PY = $52
AREA = $0310
CAMROOM = $0311
CAMFINE = $0312
GRID = $0320       ; the area's room list
COLBUF = $0340     ; 30 tiles of the column the NMI writes
ATTRBUF = $0360    ; its 8 attribute bytes
ATTRMIR = $0380    ; copies of both attribute tables (64 bytes each)
OAM = $0200
DEFS = $8000       ; bank 1: metatile definitions, 8 bytes each (4 tiles, palette, 3 spare)
ROOMS = $8400      ; bank 1: rooms, 240 bytes each (15 rows of 16 metatiles)
CHRDATA = $8000    ; bank 0: 8 KB of CHR

.org $C000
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

  ; the art: bank 0 into CHR RAM
  ldx #0
  jsr setbank
  lda PPUSTATUS
  lda #0
  sta PPUADDR
  sta PPUADDR
  lda #<CHRDATA
  sta PTR
  lda #>CHRDATA
  sta PTR+1
  ldx #32
  ldy #0
up:
  lda (PTR),y
  sta PPUDATA
  iny
  bne up
  inc PTR+1
  dex
  bne up

  lda #0
  sta AREA
  jsr loadarea

main:
  lda NMIFLAG
  beq main
  lda #0
  sta NMIFLAG
  jsr readpad
  jsr move
  lda DOOR
  beq main_cam
  lda #0
  sta DOOR
  lda AREA
  eor #1
  sta AREA
  jsr loadarea
  jmp main
main_cam:
  jsr camera
  jsr sprites
  jmp main

; ---- UxROM bank X at $8000 (the byte written equals the byte in ROM there: no bus conflict)
setbank:
  lda banktab,x
  sta banktab,x
  rts

; ---- load area AREA: rendering off, room list, palette, the first two screens, player at the left
loadarea:
  lda #0
  sta CTRLB
  sta PPUCTRL
  sta PPUMASK
  ldx AREA
  lda areabank,x
  tax
  jsr setbank
  ldx AREA
  lda areahdr_lo,x
  sta PTR
  lda areahdr_hi,x
  sta PTR+1
  ldy #0
  lda (PTR),y
  sta NROOMS
  tax
la_g:
  iny
  lda (PTR),y
  sta GRID-1,y
  dex
  bne la_g
  lda NROOMS
  asl a
  asl a
  asl a
  asl a
  asl a
  sta AREAW
  ldx NROOMS
  dex
  stx MAXCAM
  ldx #1
  jsr setbank
  lda PPUSTATUS
  lda #$3F
  sta PPUADDR
  lda #$00
  sta PPUADDR
  lda AREA
  asl a
  asl a
  asl a
  asl a
  asl a
  tax
  ldy #32
la_p:
  lda palettes,x
  sta PPUDATA
  inx
  dey
  bne la_p
  lda #0
  tax
la_c:
  sta ATTRMIR,x
  inx
  cpx #128
  bne la_c
  lda #0
  sta PCOL
la_f:
  jsr buildcol
  jsr putcol
  inc PCOL
  lda PCOL
  cmp #64
  bne la_f
  lda #40
  sta PXLO
  lda #0
  sta PXHI
  lda #160
  sta PY
  lda #0
  sta CAMLO
  sta CAMHI
  sta OLDTC
  sta PEND
  sta CAMROOM
  sta CAMFINE
  sta AUTO
  sta IDLE
  jsr sprites
la_v:
  bit PPUSTATUS
  bpl la_v
  lda #0
  sta PPUSCROLL
  sta PPUSCROLL
  lda #$80
  sta CTRLB
  lda #%10001000
  sta PPUCTRL
  lda #%00011110
  sta PPUMASK
  lda #0
  sta NMIFLAG
  rts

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

; ---- movement; after 180 idle frames he paces the area (and never takes the door)
move:
  lda BTN
  and #%00001111
  beq mv_idle
  lda #0
  sta IDLE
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
  cmp MAXCAM
  bcc mv_go
  lda PXLO
  cmp #$C0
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
  cmp #32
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
  lda PXHI
  cmp MAXCAM
  bcc mv_r_ok
  lda PXLO
  cmp #$E8
  bcc mv_r_ok
  lda AUTO            ; at the door: only a player takes it
  bne mv_l
  lda #1
  sta DOOR
  jmp mv_l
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
  cmp #96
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

; ---- camera = px - 120, held inside the area; kept as room number + pixel in the room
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
  cmp MAXCAM
  bcc cam_ok
  lda MAXCAM
  sta T1
  lda #0
  sta T0
cam_ok:
  lda T0
  sta CAMLO
  sta CAMFINE
  lda T1
  sta CAMHI
  sta CAMROOM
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
  cmp AREAW
  bcs cam_done
  sta PCOL
  jmp cam_want
cam_left:
  sta OLDTC
  sta PCOL
cam_want:
  jsr buildcol
  lda #1
  sta PEND
cam_done:
  rts

; ---- build tile column PCOL of the area into COLBUF, and its attribute column into ATTRBUF
buildcol:
  lda PCOL
  lsr a
  lsr a
  lsr a
  lsr a
  lsr a
  tax
  lda GRID,x
  sta T0                ; room
  clc
  adc #>ROOMS
  sta PTR+1
  lda #0
  sta T1
  lda T0
  asl a
  rol T1
  asl a
  rol T1
  asl a
  rol T1
  asl a
  rol T1
  sta T2                ; T1:T2 = room x 16
  sec
  lda #<ROOMS
  sbc T2
  sta PTR
  lda PTR+1
  sbc T1
  sta PTR+1             ; ROOMS + room x 240
  lda PCOL
  and #31
  lsr a
  clc
  adc PTR
  sta PTR
  lda PTR+1
  adc #0
  sta PTR+1             ; + metatile column
  lda PCOL
  and #1
  sta T3                ; left or right half of the metatile
  lda #0
  sta T2                ; metatile row
  ldx #0
bc_row:
  lda T2
  asl a
  asl a
  asl a
  asl a
  tay
  lda (PTR),y
  sta DPTR
  lda #0
  sta DPTR+1
  asl DPTR
  rol DPTR+1
  asl DPTR
  rol DPTR+1
  asl DPTR
  rol DPTR+1
  clc
  lda DPTR
  adc #<DEFS
  sta DPTR
  lda DPTR+1
  adc #>DEFS
  sta DPTR+1
  ldy T3
  lda (DPTR),y
  sta COLBUF,x
  iny
  iny
  lda (DPTR),y
  sta COLBUF+1,x
  ldy #4
  lda (DPTR),y
  sta T1
  jsr setattr
  inx
  inx
  inc T2
  lda T2
  cmp #15
  bne bc_row
  lda PCOL
  and #31
  lsr a
  lsr a
  sta TI
  ora #$C0
  sta ACOL
  lda PCOL
  and #32
  lsr a
  lsr a
  lsr a
  ora #$23
  sta ANT
  lda PCOL
  and #32
  asl a
  ora TI
  tay
  ldx #0
bc_a:
  lda ATTRMIR,y
  sta ATTRBUF,x
  tya
  clc
  adc #8
  tay
  inx
  cpx #8
  bne bc_a
  rts

; ---- palette T1 for metatile row T2 of column PCOL, into the attribute copy
setattr:
  txa
  pha
  lda T2
  and #1
  asl a
  sta TQ
  lda PCOL
  lsr a
  and #1
  ora TQ
  sta TQ                ; quadrant 0-3
  lda T2
  lsr a
  asl a
  asl a
  asl a
  sta TI
  lda PCOL
  and #31
  lsr a
  lsr a
  ora TI
  sta TI
  lda PCOL
  and #32
  asl a
  ora TI
  tay
  ldx TQ
  lda ATTRMIR,y
  and qmask,x
  sta TI
  lda TQ
  asl a
  asl a
  ora T1
  tax
  lda palsh,x
  ora TI
  sta ATTRMIR,y
  pla
  tax
  rts

; ---- write COLBUF down nametable column PCOL (increment 32), then its attribute bytes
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
  ldx #0
pc_lp:
  lda COLBUF,x
  sta PPUDATA
  inx
  cpx #30
  bne pc_lp
  lda CTRLB
  ora #%00001000
  sta PPUCTRL
  lda ACOL
  sta NT0
  ldx #0
pc_a:
  lda ANT
  sta PPUADDR
  lda NT0
  sta PPUADDR
  lda ATTRBUF,x
  sta PPUDATA
  lda NT0
  clc
  adc #8
  sta NT0
  inx
  cpx #8
  bne pc_a
  rts

; ---- the walker: four sprites at (px - cam, py)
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
  lda CTRLB
  beq nm_out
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
nm_out:
  pla
  tay
  pla
  tax
  pla
irq:
  rti

banktab:
  .byte 0,1,2,3
areabank:
  .byte 1,2
AREA0 = $B000      ; bank 1: area 0's header (room count, then its rooms left to right)
AREA1 = $8000      ; bank 2: area 1's header
areahdr_lo:
  .byte <AREA0,<AREA1
areahdr_hi:
  .byte >AREA0,>AREA1
qmask:
  .byte $FC,$F3,$CF,$3F
palsh:
  .byte $00,$01,$02,$03, $00,$04,$08,$0C, $00,$10,$20,$30, $00,$40,$80,$C0
palettes:
  .byte $21,$11,$31,$30, $21,$1A,$2A,$07, $21,$00,$10,$2D, $21,$16,$27,$38
  .byte $21,$0F,$16,$36, $21,$0F,$16,$36, $21,$0F,$16,$36, $21,$0F,$16,$36
  .byte $0F,$01,$11,$30, $0F,$08,$18,$07, $0F,$00,$10,$2D, $0F,$12,$2C,$3C
  .byte $0F,$0F,$16,$36, $0F,$0F,$16,$36, $0F,$0F,$16,$36, $0F,$0F,$16,$36

.org $FFFA
  .word nmi, reset, irq
