; =============================================================================
; cps2.inc - Umbrella Motorola 68000 include for cps2-sdk (vasmm68k_mot)
;
; Usage:
;   include "cps2.inc"
;
; Conventions:
;   - Motorola 68000 syntax (vasmm68k_mot -Felf -m68000)
;   - Lowercase mnemonics/registers and parenthesized displacements (disp,a0)
;   - All bulk macros are a5-safe for -ffixed-a5 commercial ROM patches
; =============================================================================
        ifnd    CPS2_INC
CPS2_INC        equ     1

        include "asm/cps2_hw.inc"
        include "asm/cps2_abi.inc"
        include "asm/cps2_mem.inc"
        include "asm/cps2_obj.inc"
        include "asm/cps2_vram.inc"
        include "asm/cps2_input.inc"
        include "asm/cps2_qsound.inc"
        include "asm/cps2_math.inc"
        include "asm/cps2_capcom.inc"

        endif   ; CPS2_INC
