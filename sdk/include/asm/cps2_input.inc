; =============================================================================
; cps2_input.inc - Active-low CPS2 arcade input equates and polling macros
; Matches cps2_input.h Button / In2Bit definitions.
; =============================================================================
        ifnd    CPS2_INPUT_INC
CPS2_INPUT_INC  equ     1

        incdir  ".."
        include "asm/cps2_hw.inc"

; --- Unpacked Player Button Bitmasks (active-high after invert) --------------
BTN_RIGHT       equ     $0001
BTN_LEFT        equ     $0002
BTN_DOWN        equ     $0004
BTN_UP          equ     $0008
BTN_B1          equ     $0010
BTN_B2          equ     $0020
BTN_B3          equ     $0040
BTN_B4          equ     $0080
BTN_B5          equ     $0100
BTN_B6          equ     $0200
BTN_START       equ     $0400
BTN_COIN        equ     $0800

; --- Button Bit Numbers (for btst #BTN_BIT_*,dn) -----------------------------
BTN_BIT_RIGHT   equ     0
BTN_BIT_LEFT    equ     1
BTN_BIT_DOWN    equ     2
BTN_BIT_UP      equ     3
BTN_BIT_B1      equ     4
BTN_BIT_B2      equ     5
BTN_BIT_B3      equ     6
BTN_BIT_B4      equ     7
BTN_BIT_B5      equ     8
BTN_BIT_B6      equ     9
BTN_BIT_START   equ     10
BTN_BIT_COIN    equ     11

; --- IN2 ($804020) System / Start / Coin Bit Numbers (after invert) ----------
IN2_BIT_EEPROM_DO equ   0
IN2_BIT_TEST      equ   1
IN2_BIT_P1_START  equ   8
IN2_BIT_P2_START  equ   9
IN2_BIT_SERVICE   equ   10
IN2_BIT_P1_COIN   equ   12
IN2_BIT_P2_COIN   equ   13

; Read raw active-high P1 button mask (Right..B6, Start, Coin) into \1.
; Args: \1 = out Dn (receives 12-bit Button mask), \2 = scratch Dn (distinct)
; Clobbers: \1, \2, cc
cps2_poll_p1    macro
        move.w  CPS2_REG_IN0,\1
        not.w   \1
        andi.w  #$007f,\1                       ; Right..B3
        move.w  CPS2_REG_IN1,\2
        not.w   \2
        andi.w  #$0007,\2                       ; B4..B6
        lsl.w   #7,\2
        or.w    \2,\1
        move.w  CPS2_REG_IN2,\2
        not.w   \2
        btst    #IN2_BIT_P1_START,\2
        beq.s   .p1_nost_\@
        ori.w   #BTN_START,\1
.p1_nost_\@:
        btst    #IN2_BIT_P1_COIN,\2
        beq.s   .p1_nocn_\@
        ori.w   #BTN_COIN,\1
.p1_nocn_\@:
        endm

; Compute rising-edge (pressed) mask from current (\1) and previous (\2),
; updating previous (\2) in place.
; Args: \1 = current Dn, \2 = prev Dn (updated to current), \3 = out_pressed Dn
; Clobbers: \2, \3, cc
cps2_edge_latch macro
        move.w  \2,\3
        not.w   \3
        and.w   \1,\3                           ; pressed = curr & ~prev
        move.w  \1,\2                           ; prev = curr
        endm

        endif   ; CPS2_INPUT_INC
