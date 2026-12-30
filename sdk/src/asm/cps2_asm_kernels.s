; =============================================================================
; cps2_asm_kernels.s - Hand-tuned, a5-safe 68000 fast-path kernels for cps2-sdk
;
; Every kernel lives in its own .text.<name> section so -Wl,--gc-sections
; strips any unreferenced kernel to 0 bytes.
;
; ABI contract:
;   - Standard C entrypoints read arguments from stack and fall through to
;     zero-stack *_reg entrypoints usable from C++ inline wrappers and .s code.
;   - Callee-saved registers d2-d7/a2-a6 are always preserved.
;   - a5 is NEVER modified (safe for -ffixed-a5 commercial ROM patches).
; =============================================================================

        incdir  "../../include"
        include "cps2.inc"

; -----------------------------------------------------------------------------
; cps2_asm_pal_load(volatile void *dst, const void *src)
; cps2_asm_pal_load_reg: a0 = dst (even), a1 = src (even)
; Copies one 16-color subpalette (32 bytes) via 8 unrolled longword moves.
; Clobbers: a0, a1, cc  |  Cost: ~176 cycles (vs ~800 cycles in C++)
; -----------------------------------------------------------------------------
        cps2_func cps2_asm_pal_load
        movea.l (4,sp),a0
        movea.l (8,sp),a1
        xdef    cps2_asm_pal_load_reg
cps2_asm_pal_load_reg:
        cps2_pal_load a1,a0
        rts
        cps2_endfunc

; -----------------------------------------------------------------------------
; cps2_asm_pal_brightness(volatile uint16_t *dst, uint16_t count, uint8_t level)
; cps2_asm_pal_brightness_reg: a0 = dst (even), d0.w = count, d1.b = level
; Sets hardware 4-bit brightness nibble [15:12] across `count` palette words.
; Clobbers: d0, d1, a0, cc  |  Cost: ~21.3 cyc/color (~43.6k vs ~155.6k for 2048)
; -----------------------------------------------------------------------------
        cps2_func cps2_asm_pal_brightness
        movea.l (4,sp),a0
        move.w  (10,sp),d0
        move.b  (15,sp),d1
        xdef    cps2_asm_pal_brightness_reg
cps2_asm_pal_brightness_reg:
        tst.w   d0
        beq.s   .pbr_exit
        movem.l d2-d4,-(sp)
        move.w  d0,d4                           ; d4.w = original count
        andi.w  #$00ff,d1
        cmpi.w  #15,d1
        bls.s   .pbr_clamped
        moveq   #15,d1
.pbr_clamped:
        moveq   #12,d2
        lsl.w   d2,d1                           ; d1.w = level << 12
        move.w  d1,d2
        swap    d1
        move.w  d2,d1                           ; d1.l = (level<<28)|(level<<12)
        move.l  #$0fff0fff,d3
        move.w  d4,d2
        lsr.w   #3,d2                           ; groups of 8 colors (4 longs)
        beq.s   .pbr_tail_pairs
        subq.w  #1,d2
.pbr_loop8:
        move.l  (a0),d0
        and.l   d3,d0
        or.l    d1,d0
        move.l  d0,(a0)+
        move.l  (a0),d0
        and.l   d3,d0
        or.l    d1,d0
        move.l  d0,(a0)+
        move.l  (a0),d0
        and.l   d3,d0
        or.l    d1,d0
        move.l  d0,(a0)+
        move.l  (a0),d0
        and.l   d3,d0
        or.l    d1,d0
        move.l  d0,(a0)+
        dbra    d2,.pbr_loop8
.pbr_tail_pairs:
        move.w  d4,d2
        andi.w  #6,d2
        lsr.w   #1,d2                           ; 0..3 remaining pairs
        beq.s   .pbr_tail_odd
        subq.w  #1,d2
.pbr_loop2:
        move.l  (a0),d0
        and.l   d3,d0
        or.l    d1,d0
        move.l  d0,(a0)+
        dbra    d2,.pbr_loop2
.pbr_tail_odd:
        btst    #0,d4
        beq.s   .pbr_restore
        move.w  (a0),d0
        and.w   d3,d0
        or.w    d1,d0
        move.w  d0,(a0)+
.pbr_restore:
        movem.l (sp)+,d2-d4
.pbr_exit:
        rts
        cps2_endfunc

; -----------------------------------------------------------------------------
; cps2_asm_fill32(volatile void *dst, uint32_t value32, uint32_t long_count)
; cps2_asm_fill32_reg: a0 = dst (even), d0.l = value32, d1.l = long_count
; Fills `long_count` 32-bit longwords with `value32` using 128B movem.l bursts.
; Postcondition: a0 = dst + long_count*4, d0.l = value32 preserved.
; Clobbers: d1, a0, a1, cc  |  Cost: ~2.33 cyc/byte (~38.3k for 16KB Scroll clear)
; -----------------------------------------------------------------------------
        cps2_func cps2_asm_fill32
        movea.l (4,sp),a0
        move.l  (8,sp),d0
        move.l  (12,sp),d1
        xdef    cps2_asm_fill32_reg
cps2_asm_fill32_reg:
        tst.l   d1
        beq.s   .f32_exit
        cmpi.l  #16,d1                          ; < 64 bytes? avoid movem save
        bhs.s   .f32_bulk
        subq.w  #1,d1
.f32_small:
        move.l  d0,(a0)+
        dbra    d1,.f32_small
.f32_exit:
        rts
.f32_bulk:
        movem.l d2-d7,-(sp)
        move.l  d1,-(sp)                        ; save original long_count
        move.l  d1,d7
        lsr.l   #4,d7                           ; d7 = blocks64 (>= 1)
        move.l  d7,d1
        lsl.l   #6,d1                           ; d1 = blocks64 * 64 bytes
        adda.l  d1,a0                           ; a0 = end of 64B-aligned region
        cps2_splat_fill_regs                    ; d1-d6, a1 = d0
        btst    #0,d7                           ; odd 64B block?
        beq.s   .f32_even64
        movem.l d0-d6/a1,-(a0)
        movem.l d0-d6/a1,-(a0)
.f32_even64:
        lsr.l   #1,d7                           ; d7 = blocks128
        beq.s   .f32_bulk_done
        subq.l  #1,d7
.f32_outer128:
        cps2_fill128_loop a0,d7
        swap    d7
        subq.w  #1,d7
        bcs.s   .f32_bulk_done
        swap    d7
        bra.s   .f32_outer128
.f32_bulk_done:
        move.l  (sp)+,d7                        ; pop original long_count
        move.l  d7,d1
        andi.l  #$fffffff0,d1
        lsl.l   #2,d1                           ; bulk_bytes = (long_count & ~15) * 4
        adda.l  d1,a0                           ; advance a0 to start of tail
        andi.w  #15,d7                          ; 0..15 remaining longs
        beq.s   .f32_restore
        subq.w  #1,d7
.f32_tail:
        move.l  d0,(a0)+
        dbra    d7,.f32_tail
.f32_restore:
        movem.l (sp)+,d2-d7
        rts
        cps2_endfunc

; -----------------------------------------------------------------------------
; void *cps2_asm_memset(void *dst, int val, unsigned long n)
; Standard C memset semantics backed by cps2_asm_fill32_reg.
; Returns original `dst` in both d0 (m68k-elf) and a0 (SVR4).
; -----------------------------------------------------------------------------
        cps2_func cps2_asm_memset
        xref    cps2_asm_fill32_reg
        movea.l (4,sp),a0                       ; dst
        move.l  (12,sp),d1                      ; n
        beq.s   .ms_ret_orig
        move.l  a0,-(sp)                        ; save original dst (sp -= 4)
        move.b  (15,sp),d0                      ; val (was at 11,sp)
        move.l  a0,d1
        btst    #0,d1                           ; odd start address?
        beq.s   .ms_even
        move.b  d0,(a0)+
        move.l  (16,sp),d1                      ; n (was at 12,sp)
        subq.l  #1,d1
        beq.s   .ms_done
        bra.s   .ms_have_n
.ms_even:
        move.l  (16,sp),d1
.ms_have_n:
        cmpi.l  #4,d1
        blo.s   .ms_tail_bytes
        move.l  d1,-(sp)                        ; save remaining n
        andi.w  #$00ff,d0
        move.w  d0,d1
        lsl.w   #8,d0
        or.w    d1,d0                           ; d0.w = vv
        move.w  d0,d1
        swap    d0
        move.w  d1,d0                           ; d0.l = vvvv
        move.l  (sp),d1                         ; reload remaining n
        lsr.l   #2,d1                           ; long_count = n >> 2 (>= 1)
        jsr     cps2_asm_fill32_reg             ; fills longs, advances a0, keeps d0
        move.l  (sp)+,d1                        ; pop remaining n
        andi.w  #3,d1
        beq.s   .ms_done
.ms_tail_bytes:
        subq.w  #1,d1
.ms_b_loop:
        move.b  d0,(a0)+
        dbra    d1,.ms_b_loop
.ms_done:
        move.l  (sp)+,d0                        ; original dst in d0
        movea.l d0,a0                           ; and in a0
        rts
.ms_ret_orig:
        move.l  a0,d0
        rts
        cps2_endfunc

; -----------------------------------------------------------------------------
; cps2_asm_copy32(volatile void *dst, const volatile void *src, uint32_t bytes)
; cps2_asm_copy32_reg: a0 = dst (even), a1 = src (even), d0.l = byte_len
; Copies `byte_len & ~3` bytes using a5-safe 64B movem.l bursts (4.97 cyc/B).
; Postcondition: a0 and a1 advanced by (byte_len & ~3).
; Clobbers: d0, d1, a0, a1, cc
; -----------------------------------------------------------------------------
        cps2_func cps2_asm_copy32
        movea.l (4,sp),a0
        movea.l (8,sp),a1
        move.l  (12,sp),d0
        xdef    cps2_asm_copy32_reg
cps2_asm_copy32_reg:
        cmpi.l  #64,d0                          ; < 64 bytes? avoid movem save
        bhs.s   .c32_bulk
        lsr.w   #2,d0
        beq.s   .c32_exit
        subq.w  #1,d0
.c32_small:
        move.l  (a1)+,(a0)+
        dbra    d0,.c32_small
.c32_exit:
        rts
.c32_bulk:
        movem.l d2-d7/a2,-(sp)
        move.l  d0,-(sp)                        ; save original byte_len
        move.l  d0,d7
        lsr.l   #6,d7                           ; blocks64 (>= 1)
        subq.l  #1,d7
.c32_outer64:
        cps2_copy64_loop a1,a0,d7
        swap    d7
        subq.w  #1,d7
        bcs.s   .c32_after64
        swap    d7
        bra.s   .c32_outer64
.c32_after64:
        move.l  (sp)+,d7                        ; pop original byte_len
        btst    #5,d7                           ; +32 bytes?
        beq.s   .c32_tail_longs
        cps2_copy32_once a1,a0
.c32_tail_longs:
        andi.w  #28,d7
        lsr.w   #2,d7                           ; 0..7 remaining longs
        beq.s   .c32_restore
        subq.w  #1,d7
.c32_tail_loop:
        move.l  (a1)+,(a0)+
        dbra    d7,.c32_tail_loop
.c32_restore:
        movem.l (sp)+,d2-d7/a2
        rts
        cps2_endfunc
