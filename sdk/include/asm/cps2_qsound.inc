; =============================================================================
; cps2_qsound.inc - CPS2 QSound Z80 shared-RAM mailbox constants and macros
; 68000 sees Z80 shared RAM bytes at odd addresses: $618000 + (z80_ofs*2) + 1
; Matches cps2_sound.h protocol bit-for-bit.
; =============================================================================
        ifnd    CPS2_QSOUND_INC
CPS2_QSOUND_INC equ     1

        incdir  ".."
        include "asm/cps2_hw.inc"

; --- Shared-RAM Mailbox 68000 Addresses --------------------------------------
QSOUND_BUSY_ADDR        equ     CPS2_QSOUND_RAM+($0000*2)+1
QSOUND_CMD_HI_ADDR      equ     CPS2_QSOUND_RAM+($0002*2)+1
QSOUND_CMD_LO_ADDR      equ     CPS2_QSOUND_RAM+($0003*2)+1
QSOUND_PARAM_ADDR       equ     CPS2_QSOUND_RAM+($0004*2)+1
QSOUND_VOL_ADDR         equ     CPS2_QSOUND_RAM+($0005*2)+1
QSOUND_PITCH_HI_ADDR    equ     CPS2_QSOUND_RAM+($0006*2)+1
QSOUND_PITCH_LO_ADDR    equ     CPS2_QSOUND_RAM+($0007*2)+1
QSOUND_MASTER_VOL_ADDR  equ     CPS2_QSOUND_RAM+($0008*2)+1
QSOUND_STATUS_ADDR      equ     CPS2_QSOUND_RAM+($0009*2)+1
QSOUND_ALLOC_CH_ADDR    equ     CPS2_QSOUND_RAM+($000a*2)+1

; --- Standard System Command IDs ---------------------------------------------
QSOUND_CMD_STOP_ALL     equ     $ff00
QSOUND_CMD_FADE_OUT     equ     $ff01
QSOUND_CMD_PAUSE        equ     $ff02
QSOUND_CMD_RESUME       equ     $ff03
QSOUND_CMD_STOP_BGM     equ     $ff04
QSOUND_CMD_STOP_CH      equ     $ff05
QSOUND_CMD_SET_CH_VOL   equ     $ff06
QSOUND_CMD_SET_CH_PITCH equ     $ff07
QSOUND_CMD_PLAY_SEQ     equ     $ff08
QSOUND_CMD_STOP_SEQ     equ     $ff09

QSOUND_PAN_LEFT         equ     $00
QSOUND_PAN_CENTER       equ     $10
QSOUND_PAN_RIGHT        equ     $20

; Release Z80 sound CPU from reset (marks mailbox busy until Z80 boots).
cps2_qsound_init macro
        move.b  #1,QSOUND_BUSY_ADDR
        move.w  #$0808,CPS2_REG_BOARD_OUT
        endm

; Write a byte to a constant Z80 shared-RAM offset.
; Args: \1 = z80_offset (imm), \2 = value (Dn or #imm)
cps2_qsound_write macro
        move.b  \2,CPS2_QSOUND_RAM+((\1)*2)+1
        endm

; Bounded spin waiting for Z80 mailbox busy flag ($0000) to clear.
; Args: \1 = scratch Dn (loop counter)
; Clobbers: \1, cc
cps2_qsound_wait macro
        move.w  #2047,\1
.qsw_\@:
        tst.b   QSOUND_BUSY_ADDR
        beq.s   .qsw_done_\@
        dbra    \1,.qsw_\@
.qsw_done_\@:
        endm

; Send a 16-bit command + 8-bit param to Z80 and strobe mailbox ready.
; Args: \1 = cmd16 (Dn), \2 = param8 (Dn or #imm), \3 = scratch Dn
; Clobbers: \1, \3, cc
cps2_qsound_cmd macro
        cps2_qsound_wait \3
        move.b  \1,QSOUND_CMD_LO_ADDR
        lsr.w   #8,\1
        move.b  \1,QSOUND_CMD_HI_ADDR
        move.b  \2,QSOUND_PARAM_ADDR
        move.b  #1,QSOUND_BUSY_ADDR
        endm

        endif   ; CPS2_QSOUND_INC
