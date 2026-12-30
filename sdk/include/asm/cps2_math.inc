; =============================================================================
; cps2_math.inc - 68000 fixed-point and fast integer arithmetic macros
; =============================================================================
        ifnd    CPS2_MATH_INC
CPS2_MATH_INC   equ     1

; Unsigned 16x16 -> 32 multiply: \2 = (u16)\1 * (u16)\2
cps2_mulu16     macro
        mulu.w  \1,\2
        endm

; Signed 16x16 -> 32 multiply: \2 = (s16)\1 * (s16)\2
cps2_muls16     macro
        muls.w  \1,\2
        endm

; Q8.8 signed fixed-point multiply: \2.w = ((s16)\1 * (s16)\2) >> 8
; Clobbers: \2 (32-bit), cc
cps2_fx16_mul   macro
        muls.w  \1,\2
        asr.l   #8,\2
        endm

; Absolute value of signed 16-bit register in place.
; Args: \1 = Dn
; Clobbers: \1.w, cc
cps2_abs_w      macro
        tst.w   \1
        bpl.s   .absw_\@
        neg.w   \1
.absw_\@:
        endm

; Clamp signed 16-bit register \1 to [\2, \3] (immediates or Dn).
; Args: \1 = val Dn, \2 = lo, \3 = hi
; Clobbers: \1.w, cc
cps2_clamp_w    macro
        cmp.w   \2,\1
        bge.s   .cl_hi_\@
        move.w  \2,\1
        bra.s   .cl_done_\@
.cl_hi_\@:
        cmp.w   \3,\1
        ble.s   .cl_done_\@
        move.w  \3,\1
.cl_done_\@:
        endm

        endif   ; CPS2_MATH_INC
