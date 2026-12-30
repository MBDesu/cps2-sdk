; =============================================================================
; cps2_obj.inc - CPS2 hardware OBJ / sprite constants and emission macros
;
; Hardware 8-byte OBJ entry layout ($700000 front / $708000 back):
;   +0 (w0): [15:13]=priority (0..7), [9:0]=x (10-bit signed)
;   +2 (w1): [14:13]=tile[17:16],     [9:0]=y (10-bit signed)
;   +4 (w2): [15:0]=tile[15:0]
;   +6 (w3): [15:12]=(h_blocks-1), [11:8]=(w_blocks-1), [7]=use_offset,
;            [6]=flip_y, [5]=flip_x, [4:0]=palette (0..31)
; =============================================================================
        ifnd    CPS2_OBJ_INC
CPS2_OBJ_INC    equ     1

        incdir  ".."
        include "asm/cps2_hw.inc"

CPS2_MAX_SPRITES        equ     1024

; --- OBJ w3 Attribute Bitmasks -----------------------------------------------
OBJ_PAL_MASK            equ     $001f
OBJ_FLIP_X              equ     $0020
OBJ_FLIP_Y              equ     $0040
OBJ_FLIP_XY             equ     $0060
OBJ_USE_OFFSET          equ     $0080

; --- Sentinel Words ----------------------------------------------------------
OBJ_HIDE_W01            equ     $000001f0
OBJ_HIDE_W23            equ     $00000000
OBJ_END_W01             equ     $00008000
OBJ_END_W23             equ     $0000ff00

; Emit a single 8-byte OBJ entry from 4 words/regs and advance dst_a by 8.
; Args: \1 = dst An, \2 = w0 (x|pri), \3 = w1 (y|tile_hi), \4 = w2 (tile_lo), \5 = w3 (attr)
cps2_obj_emit_words macro
        move.w  \2,(\1)+
        move.w  \3,(\1)+
        move.w  \4,(\1)+
        move.w  \5,(\1)+
        endm

; Emit a single 8-byte OBJ entry from two pre-packed 32-bit longs (w01, w23).
; Args: \1 = dst An, \2 = w01 (Dn/imm), \3 = w23 (Dn/imm)
cps2_obj_emit_longs macro
        move.l  \2,(\1)+
        move.l  \3,(\1)+
        endm

; Emit a standard 16x16 sprite (tile < 65536, priority 7) directly into OBJ RAM.
; Args: \1 = dst An, \2 = x Dn (clobbered with masked+pri), \3 = y Dn (masked in place),
;       \4 = tile16 (Dn or #imm), \5 = attr (Dn or #imm, e.g. pal | OBJ_FLIP_X)
; Clobbers: \2, \3, \1 (+8), cc
cps2_obj_emit_16x16 macro
        andi.w  #$03ff,\2
        ori.w   #$e000,\2
        move.w  \2,(\1)+
        andi.w  #$03ff,\3
        move.w  \3,(\1)+
        move.w  \4,(\1)+
        move.w  \5,(\1)+
        endm

; Write the hardware OBJ list terminator at (\1) without advancing past end.
; Args: \1 = dst An
cps2_obj_end    macro
        move.l  #OBJ_END_W01,(\1)
        move.l  #OBJ_END_W23,(4,\1)
        endm

; Hide one OBJ entry at (\1) and advance \1 by 8.
; Args: \1 = dst An
cps2_obj_hide   macro
        move.l  #OBJ_HIDE_W01,(\1)+
        clr.l   (\1)+
        endm

; Toggle active CPS2 hardware OBJ RAM bank ($8040e0 bit 0).
; Clobbers: cc
cps2_obj_swap_banks macro
        eor.w   #1,CPS2_REG_OBJ_BANK
        endm

; Set CPS2 global sprite X/Y offset registers ($400008 / $40000a).
; Args: \1 = x_ofs (Dn or #imm), \2 = y_ofs (Dn or #imm)
cps2_obj_set_offset macro
        move.w  \1,CPS2_OBJ_X_OFS
        move.w  \2,CPS2_OBJ_Y_OFS
        endm

; 8x-unrolled hardware OBJ terminator scanner (y < 0 / bit 15 set).
; Preconditions:
;   \1 = An pointing to OBJ RAM base + 2 (y-word of slot 0, e.g. CPS2_OBJ_FRONT+2)
;   \2 = Dn holding (blocks_of_8 - 1), e.g. 127 for full 1024-slot bank
; Postconditions:
;   If found: \1 points to the matching slot's y-word, \3 = 1
;   If not found: \3 = 0
; Args: \1 = ptr An, \2 = blocks8_m1 Dn, \3 = found_flag Dn
cps2_obj_find_tail8 macro
        moveq   #0,\3
.ft_loop_\@:
        tst.w   (\1)
        bmi.s   .ft_hit0_\@
        tst.w   (8,\1)
        bmi.s   .ft_hit1_\@
        tst.w   (16,\1)
        bmi.s   .ft_hit2_\@
        tst.w   (24,\1)
        bmi.s   .ft_hit3_\@
        tst.w   (32,\1)
        bmi.s   .ft_hit4_\@
        tst.w   (40,\1)
        bmi.s   .ft_hit5_\@
        tst.w   (48,\1)
        bmi.s   .ft_hit6_\@
        tst.w   (56,\1)
        bmi.s   .ft_hit7_\@
        lea     (64,\1),\1
        dbra    \2,.ft_loop_\@
        bra.s   .ft_done_\@
.ft_hit7_\@:
        addq.l  #8,\1
.ft_hit6_\@:
        addq.l  #8,\1
.ft_hit5_\@:
        addq.l  #8,\1
.ft_hit4_\@:
        addq.l  #8,\1
.ft_hit3_\@:
        addq.l  #8,\1
.ft_hit2_\@:
        addq.l  #8,\1
.ft_hit1_\@:
        addq.l  #8,\1
.ft_hit0_\@:
        moveq   #1,\3
.ft_done_\@:
        endm

        endif   ; CPS2_OBJ_INC
