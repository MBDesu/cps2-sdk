; =============================================================================
; cps2_capcom.inc - Capcom CPS2 68000 idioms for homebrew and lifted disasm
;
; Patterns derived from commercial CPS2 binaries (vsav, ssf2t, sfa):
;   - PC-relative word jump and call tables (jpt)
;   - Word-strided state counters (0, 2, 4, ...)
;   - Stackless link-register calls (lea ret(pc),a6 + bra / jmp (a6))
;   - a5-centered 64 KB WRAM addressing ($ff8000) and 16-bit short WRAM ptrs
;   - Q16.16 fixed-point entity kinematics (pos += vel, vel += acc)
;   - Fixed-stride entity pool iteration and free-slot allocation
;   - CPS-B hardware 16x16 unsigned multiplier ($800140..$800146)
; =============================================================================
        ifnd    CPS2_CAPCOM_INC
CPS2_CAPCOM_INC equ     1

        incdir  ".."
        include "asm/cps2_hw.inc"

; --- PC-Relative Word Jump and Call Tables -----------------------------------

; Emit a single PC-relative jump table entry (word offset from table base).
; Args: \1 = target_label, \2 = table_label
cps2_jpt_entry  macro
        dc.w    \1-\2
        endm

; Jump through a PC-relative word jump table indexed by word offset in \2.
; Note: 68000 (d8,pc,Xn) requires \1 to sit within -128..+127 bytes (typically immediately after).
; Args: \1 = table_label, \2 = idx Dn (even word offset: 0, 2, 4, ...),
;       \3 = scratch Dn (default d1)
; Clobbers: \3, cc
cps2_jpt_jmp    macro
        ifge    NARG-3
        move.w  (\1,pc,\2.w),\3
        jmp     (\1,pc,\3.w)
        else
        move.w  (\1,pc,\2.w),d1
        jmp     (\1,pc,d1.w)
        endif
        endm

; Call through a PC-relative word jump table indexed by word offset in \2.
; Args: \1 = table_label, \2 = idx Dn (even word offset), \3 = scratch Dn (default d1)
; Clobbers: \3, cc
cps2_jpt_jsr    macro
        ifge    NARG-3
        move.w  (\1,pc,\2.w),\3
        jsr     (\1,pc,\3.w)
        else
        move.w  (\1,pc,\2.w),d1
        jsr     (\1,pc,d1.w)
        endif
        endm

; Capcom byte-state jump table dispatch (assumes upper byte of d0.w is 0,
; matching Capcom pool dispatchers that clear d0 before calling entity ticks).
; Args: \1 = entity An (e.g. a6), \2 = state_offset, \3 = table_label
; Clobbers: d0.b, d1.w, cc
cps2_jpt_dispatch_b macro
        move.b  (\2,\1),d0
        move.w  (\3,pc,d0.w),d1
        jmp     (\3,pc,d1.w)
        endm

; Standalone byte-state jump table dispatch (clears d0 first).
; Args: \1 = entity An (e.g. a6), \2 = state_offset, \3 = table_label
; Clobbers: d0, d1.w, cc
cps2_jpt_dispatch_b_safe macro
        moveq   #0,d0
        move.b  (\2,\1),d0
        move.w  (\3,pc,d0.w),d1
        jmp     (\3,pc,d1.w)
        endm

; Word-state jump table dispatch.
; Args: \1 = entity An (e.g. a6), \2 = state_offset, \3 = table_label
; Clobbers: d0.w, d1.w, cc
cps2_jpt_dispatch_w macro
        move.w  (\2,\1),d0
        move.w  (\3,pc,d0.w),d1
        jmp     (\3,pc,d1.w)
        endm

; Advance a word-strided Capcom byte state field by one step (+2).
; Args: \1 = entity An, \2 = state_offset
cps2_state_next macro
        addq.b  #2,(\2,\1)
        endm

; Set a word-strided Capcom byte state field to logical step index \3 (stored as \3*2).
; Args: \1 = entity An, \2 = state_offset, \3 = logical_step (imm)
cps2_state_set  macro
        move.b  #((\3)*2),(\2,\1)
        endm

; --- Stackless Link-Register Calls (Boot / POST / Hot Leaf Helpers) ----------

; Call \1 without touching the stack, saving return PC in link register \2 (default a6).
; Args: \1 = target_label, \2 = link An (optional, default a6)
cps2_link_call  macro
        ifge    NARG-2
        lea     (.lc_ret_\@,pc),\2
        else
        lea     (.lc_ret_\@,pc),a6
        endif
        bra.w   \1
.lc_ret_\@:
        endm

; Return from a cps2_link_call routine via link register \1 (default a6).
; Args: \1 = link An (optional, default a6)
cps2_link_ret   macro
        ifge    NARG-1
        jmp     (\1)
        else
        jmp     (a6)
        endif
        endm

; --- Capcom a5 WRAM Base and 16-Bit Signed Short WRAM Pointers ---------------

; Load Capcom's centered 64 KB WRAM base ($ff8000) into a5.
; Gives 16-bit signed displacement access (-$8000,a5)..($7fff,a5) to all WRAM.
cps2_wram_init_a5 macro
        lea     CPS2_WRAM_MID,a5
        endm

; Load a 16-bit signed WRAM pointer ($ff8000..$ffffff) stored as a word field
; into an address register (sign-extended by 68000 movea.w).
; Args: \1 = base An, \2 = field_offset, \3 = dst An
cps2_short_ptr_load macro
        movea.w (\2,\1),\3
        endm

; --- Q16.16 Fixed-Point Entity Kinematics ------------------------------------

; Integrate 32-bit Q16.16 position by velocity: (pos,base) += (vel,base).
; Args: \1 = entity An, \2 = pos_ofs, \3 = vel_ofs, \4 = scratch Dn (default d0)
cps2_fx32_step  macro
        ifge    NARG-4
        move.l  (\3,\1),\4
        add.l   \4,(\2,\1)
        else
        move.l  (\3,\1),d0
        add.l   d0,(\2,\1)
        endif
        endm

; Integrate 32-bit Q16.16 position and velocity: pos += vel, vel += acc.
; Args: \1 = entity An, \2 = pos_ofs, \3 = vel_ofs, \4 = acc_ofs,
;       \5 = scratch Dn (default d0)
cps2_fx32_kinematics macro
        ifge    NARG-5
        move.l  (\3,\1),\5
        add.l   \5,(\2,\1)
        move.l  (\4,\1),\5
        add.l   \5,(\3,\1)
        else
        move.l  (\3,\1),d0
        add.l   d0,(\2,\1)
        move.l  (\4,\1),d0
        add.l   d0,(\3,\1)
        endif
        endm

; --- Fixed-Stride Entity Pools and Timers ------------------------------------

; Advance pool pointer \1 by \2 bytes and loop via dbra \3,\4.
; Args: \1 = entity An (e.g. a6), \2 = stride_bytes, \3 = cnt Dn, \4 = loop_lbl
cps2_pool_next  macro
        lea     (\2,\1),\1
        dbra    \3,\4
        endm

; Scan a fixed-stride pool for the first slot where byte 0 (is_active) == 0.
; Branches to \5 with \1 pointing at the free slot (Z=1); falls through if full (Z=0).
; Args: \1 = pool_ptr An, \2 = stride_bytes, \3 = slot_count (imm >= 1),
;       \4 = scratch Dn, \5 = found_label
cps2_pool_alloc macro
        move.w  #((\3)-1),\4
.pa_loop_\@:
        tst.b   (\1)
        beq     \5
        lea     (\2,\1),\1
        dbra    \4,.pa_loop_\@
        endm

; Decrement a byte frame timer at (\2,\1); branch to \3 if still non-zero.
; Args: \1 = entity An, \2 = timer_ofs, \3 = still_active_lbl
cps2_timer_dec_b macro
        subq.b  #1,(\2,\1)
        bne     \3
        endm

; Decrement a word frame timer at (\2,\1); branch to \3 if still non-zero.
; Args: \1 = entity An, \2 = timer_ofs, \3 = still_active_lbl
cps2_timer_dec_w macro
        subq.w  #1,(\2,\1)
        bne     \3
        endm

; --- CPS-B Hardware 16x16 Unsigned Multiplier ($800140..$800146) -------------

; Compute 32-bit unsigned product via CPS-B hardware multiplier.
; Note: CPSB_MULT_LO is at +$04 and CPSB_MULT_HI is at +$06.
; Args: \1 = a16 (Dn/#imm), \2 = b16 (Dn/#imm), \3 = out32 Dn
cps2_cpsb_mulu  macro
        move.w  \1,CPSB_MULT1
        move.w  \2,CPSB_MULT2
        move.w  CPSB_MULT_HI,\3
        swap    \3
        move.w  CPSB_MULT_LO,\3
        endm

; Compute low 16 bits of unsigned product via CPS-B hardware multiplier.
; Args: \1 = a16 (Dn/#imm), \2 = b16 (Dn/#imm), \3 = out16 Dn
cps2_cpsb_mulu_lo macro
        move.w  \1,CPSB_MULT1
        move.w  \2,CPSB_MULT2
        move.w  CPSB_MULT_LO,\3
        endm

        endif   ; CPS2_CAPCOM_INC
