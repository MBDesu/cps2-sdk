; =============================================================================
; cps2_mem.inc - High-throughput 68000 block copy, fill, and zero macros
; All default bursts are a5-safe (compatible with -ffixed-a5 ROM patches).
; =============================================================================
        ifnd    CPS2_MEM_INC
CPS2_MEM_INC    equ     1

; 64-byte movem.l burst copy loop (2x 32B using d0-d6/a2, a5-safe).
; Preconditions:
;   \1 = src address reg (e.g. a1) - even aligned, advanced by (cnt+1)*64
;   \2 = dst address reg (e.g. a0) - even aligned, advanced by (cnt+1)*64
;   \3 = loop counter Dn = (blocks64 - 1) (must be d7, not in d0-d6)
; Clobbers: d0-d6, a2, \1, \2, \3, cc
; Cost: ~318 cyc / 64B (~4.97 cyc/byte)
cps2_copy64_loop macro
.c64_\@:
        movem.l (\1)+,d0-d6/a2
        movem.l d0-d6/a2,(\2)
        movem.l (\1)+,d0-d6/a2
        movem.l d0-d6/a2,(32,\2)
        lea     (64,\2),\2
        dbra    \3,.c64_\@
        endm

; 32-byte movem.l single-block copy (d0-d6/a2, a5-safe).
; Args: \1 = src An, \2 = dst An (both advanced by 32)
; Clobbers: d0-d6, a2, \1, \2
cps2_copy32_once macro
        movem.l (\1)+,d0-d6/a2
        movem.l d0-d6/a2,(\2)
        lea     (32,\2),\2
        endm

; 64-byte pre-decrement movem.l fill loop (2x 32B using d0-d6/a1, a5-safe).
; Preconditions:
;   \1 = dst_end address reg (e.g. a0) - even aligned, decremented by (cnt+1)*64
;   \2 = loop counter Dn = (blocks64 - 1) (must be d7, not in d0-d6)
;   d0-d6 and a1 all pre-loaded with the 32-bit fill pattern
; Clobbers: \1, \2, cc
; Cost: ~154 cyc / 64B (~2.41 cyc/byte)
cps2_fill64_loop macro
.f64_\@:
        movem.l d0-d6/a1,-(\1)
        movem.l d0-d6/a1,-(\1)
        dbra    \2,.f64_\@
        endm

; 128-byte pre-decrement movem.l fill loop (4x 32B using d0-d6/a1, a5-safe).
; Preconditions:
;   \1 = dst_end address reg (e.g. a0) - even aligned, decremented by (cnt+1)*128
;   \2 = loop counter Dn = (blocks128 - 1) (must be d7, not in d0-d6)
;   d0-d6 and a1 all pre-loaded with the 32-bit fill pattern
; Clobbers: \1, \2, cc
; Cost: ~298 cyc / 128B (~2.33 cyc/byte)
cps2_fill128_loop macro
.f128_\@:
        movem.l d0-d6/a1,-(\1)
        movem.l d0-d6/a1,-(\1)
        movem.l d0-d6/a1,-(\1)
        movem.l d0-d6/a1,-(\1)
        dbra    \2,.f128_\@
        endm

; Splat 32-bit pattern in d0 into d1-d6 and a1 for cps2_fill64/128_loop.
; Clobbers: d1-d6, a1, cc
cps2_splat_fill_regs macro
        move.l  d0,d1
        move.l  d0,d2
        move.l  d0,d3
        move.l  d0,d4
        move.l  d0,d5
        move.l  d0,d6
        movea.l d0,a1
        endm

; Zero d0-d6 and a1 for cps2_fill64/128_loop.
; Clobbers: d0-d6, a1, cc
cps2_zero_fill_regs macro
        moveq   #0,d0
        moveq   #0,d1
        moveq   #0,d2
        moveq   #0,d3
        moveq   #0,d4
        moveq   #0,d5
        moveq   #0,d6
        suba.l  a1,a1
        endm

; 4x-unrolled 8-byte pair copy (32 bytes / 4 OBJ sprites per iter).
; Uses no callee-saved registers.
; Args: \1 = src An, \2 = dst An, \3 = cnt Dn = (blocks_of_4_pairs - 1)
; Clobbers: \1, \2, \3, cc
; Cost: 170 cyc / 32B (42.5 cyc per 8-byte pair)
cps2_copy_pairs4_loop macro
.cp4_\@:
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        dbra    \3,.cp4_\@
        endm

        endif   ; CPS2_MEM_INC
