; =============================================================================
; asm_hello - Pure Motorola 68000 CPS2 example using cps2.inc and Capcom idioms
;
; Demonstrates:
;   - Zero C/C++ code (exports `main` directly for crt0.s)
;   - Auto-generated assets.inc (HERO_FIRST_TILE, HERO_PALETTE_DATA)
;   - a5-centered WRAM ($ff8000) and 16-bit signed short WRAM pointers
;   - PC-relative word jump table state machine (grounded / airborne / landing)
;   - Q16.16 fixed-point kinematics (gravity hop on B1)
;   - Fixed-stride entity pool allocation, timer tick, and iteration (sparks)
;   - Stackless link-register leaf call (cps2_link_call / cps2_link_ret)
;   - Fast 16 KB Scroll 1 clear via cps2_asm_fill32_reg
; =============================================================================

        incdir  "../../include"
        incdir  "../../build/examples/asm_hello"
        include "cps2.inc"
        include "assets.inc"

; --- Entity Struct Layout (32-byte stride, shared by hero and spark pool) ----
ENT_ACTIVE      equ     0                       ; byte: 0 = free, 1 = active
ENT_STATE       equ     1                       ; byte: word-strided state (0, 2, 4)
ENT_TIMER       equ     2                       ; byte: frame countdown timer
ENT_TILE        equ     3                       ; byte: tile offset from HERO_FIRST_TILE
ENT_X           equ     4                       ; long: Q16.16 screen X
ENT_Y           equ     8                       ; long: Q16.16 screen Y
ENT_VX          equ     12                      ; long: Q16.16 X velocity
ENT_VY          equ     16                      ; long: Q16.16 Y velocity
ENT_AY          equ     20                      ; long: Q16.16 Y acceleration
ENT_STRIDE      equ     32

; --- a5-Relative WRAM Layout ($ff8000..$ff81ff, zeroed at startup) -----------
G_PREV_INPUT    equ     $0000                   ; word: previous frame P1 mask
G_HERO_SHORTPTR equ     $0002                   ; word: signed 16-bit WRAM ptr ($8010 -> $ff8010)
G_HELD_INPUT    equ     $0004                   ; word: current frame P1 held mask
G_PRESSED_INPUT equ     $0006                   ; word: current frame P1 rising-edge mask
G_HERO          equ     $0010                   ; 32-byte hero entity at $ff8010
G_SPARK_POOL    equ     $0040                   ; 8 x 32-byte spark pool at $ff8040..$ff813f
G_WRAM_LONGS    equ     128                     ; 512 bytes cleared at startup

SPARK_COUNT     equ     8
GROUND_Y        equ     144

; --- Read-Only Data (non-executable ROM for CPS2 encryption safety) ----------
        cps2_rodata hero_palette
        HERO_PALETTE_DATA

        cps2_rodata str_title
        dc.b    "CPS2-SDK PURE 68000 ASSEMBLY",0
        cnop    0,2

        cps2_rodata str_hint
        dc.b    "D-PAD: MOVE  B1: JUMP  FRAME:",0
        cnop    0,2

; --- Main Entry Point (called by crt0.s) -------------------------------------
        cps2_func main
        xref    cps2_asm_fill32_reg
        xref    __cps2_frame_count

        ; Set Capcom a5 WRAM base ($ff8000) and zero our 512-byte workspace
        cps2_wram_init_a5
        movea.l a5,a0
        moveq   #0,d0
        move.l  #G_WRAM_LONGS,d1
        jsr     cps2_asm_fill32_reg

        ; Configure CPS-A/CPS-B with Scroll 1 and OBJ enabled
        cps2_video_init (LAYER_MASK_OBJ|LAYER_MASK_SCR1)

        ; Clear OBJ list
        lea     CPS2_OBJ_FRONT,a0
        cps2_obj_end a0

        ; Clear Scroll 1 nametable (4,096 tiles = 16 KB) via fast movem.l fill
        lea     CPS2_SCR1_VRAM,a0
        move.l  #(TILE_TRANSPARENT_8<<16)|0,d0
        move.l  #4096,d1
        jsr     cps2_asm_fill32_reg

        ; Set backdrop and Scroll 1 text palettes (pal 0 = white, pal 1 = gold)
        move.w  #$f113,PAL_BACKDROP_ADDR
        move.w  #COLOR_WHITE,CPS2_PAL_BANK0+PAL_PAGE_SCR1+(0*PAL_SLOT_STRIDE)+2
        move.w  #COLOR_YELLOW,CPS2_PAL_BANK0+PAL_PAGE_SCR1+(1*PAL_SLOT_STRIDE)+2

        ; Load packed HERO sprite palette into OBJ palette slot 0
        lea     (hero_palette,pc),a1
        lea     CPS2_PAL_BANK0+PAL_PAGE_OBJ,a0
        cps2_pal_load a1,a0
        cps2_pal_commit 0

        ; Draw title and controls on Scroll 1
        lea     (str_title,pc),a0
        moveq   #CPS2_SCR1_LEFT+10,d0
        moveq   #CPS2_SCR1_TOP+5,d1
        moveq   #1,d2                           ; palette 1 (gold)
        bsr.w   print_str

        lea     (str_hint,pc),a0
        moveq   #CPS2_SCR1_LEFT+6,d0
        moveq   #CPS2_SCR1_TOP+8,d1
        moveq   #0,d2                           ; palette 0 (white)
        bsr.w   print_str

        ; Store 16-bit signed short WRAM pointer to G_HERO ($ff8010 -> $8010)
        move.w  #(CPS2_WRAM_MID+G_HERO)&$ffff,(G_HERO_SHORTPTR,a5)

        ; Initialize hero entity via short-pointer load
        cps2_short_ptr_load a5,G_HERO_SHORTPTR,a6
        move.b  #1,(ENT_ACTIVE,a6)
        cps2_state_set a6,ENT_STATE,0
        move.l  #(184<<16),(ENT_X,a6)
        move.l  #(GROUND_Y<<16),(ENT_Y,a6)

.main_loop:
        cps2_wait_vblank

        ; Poll P1 arcade controls and latch rising edges
        cps2_poll_p1 d0,d1
        move.w  (G_PREV_INPUT,a5),d2
        cps2_edge_latch d0,d2,d3
        move.w  d2,(G_PREV_INPUT,a5)
        move.w  d0,(G_HELD_INPUT,a5)
        move.w  d3,(G_PRESSED_INPUT,a5)

        ; Tick hero state machine (a6 = hero entity via 16-bit short pointer)
        cps2_short_ptr_load a5,G_HERO_SHORTPTR,a6
        bsr.w   tick_hero

        ; Build hardware OBJ list (hero first, then active sparks)
        lea     CPS2_OBJ_FRONT,a0
        cps2_short_ptr_load a5,G_HERO_SHORTPTR,a6
        move.w  (ENT_X,a6),d6                   ; integer part of Q16.16 X
        move.w  (ENT_Y,a6),d7                   ; integer part of Q16.16 Y
        cps2_obj_emit_16x16 a0,d6,d7,#HERO_FIRST_TILE,#0

        bsr.w   tick_and_draw_sparks
        cps2_obj_end a0

        ; Update 4-digit hex frame counter via stackless link-register call
        move.l  __cps2_frame_count,d3
        moveq   #CPS2_SCR1_LEFT+36,d0
        moveq   #CPS2_SCR1_TOP+8,d1
        moveq   #1,d2
        cps2_link_call print_hex16_leaf,a4

        bra.w   .main_loop
        cps2_endfunc

; -----------------------------------------------------------------------------
; tick_hero: 3-state Capcom PC-relative jump table dispatcher
; In: a5 = WRAM mid, a6 = hero entity
; -----------------------------------------------------------------------------
        cps2_func_local tick_hero
        cps2_jpt_dispatch_b_safe a6,ENT_STATE,hero_state_jpt
hero_state_jpt:
        cps2_jpt_entry hero_grounded,hero_state_jpt
        cps2_jpt_entry hero_airborne,hero_state_jpt
        cps2_jpt_entry hero_landing,hero_state_jpt

; State 0: walk left/right, B1 launches jump and spawns 2 sparks
hero_grounded:
        bsr.s   hero_move_horiz
        move.w  (G_PRESSED_INPUT,a5),d0
        btst    #BTN_BIT_B1,d0
        beq.s   .hg_done
        move.l  #-$00050000,(ENT_VY,a6)         ; -5.0 px/frame
        move.l  #$00004800,(ENT_AY,a6)          ; +0.28125 px/frame^2 gravity
        cps2_state_next a6,ENT_STATE            ; 0 -> 2 (airborne)
        move.l  #-$00018000,d2                  ; left spark vx
        bsr.w   spawn_spark
        move.l  #$00018000,d2                   ; right spark vx
        bsr.w   spawn_spark
.hg_done:
        rts

; State 2: integrate Q16.16 vertical kinematics until touching ground
hero_airborne:
        bsr.s   hero_move_horiz
        cps2_fx32_kinematics a6,ENT_Y,ENT_VY,ENT_AY
        cmpi.w  #GROUND_Y,(ENT_Y,a6)
        blt.s   .ha_done
        move.l  #(GROUND_Y<<16),(ENT_Y,a6)
        clr.l   (ENT_VY,a6)
        clr.l   (ENT_AY,a6)
        move.b  #6,(ENT_TIMER,a6)               ; 6-frame landing pause
        cps2_state_next a6,ENT_STATE            ; 2 -> 4 (landing)
.ha_done:
        rts

; State 4: brief landing recovery timer before returning to grounded
hero_landing:
        cps2_timer_dec_b a6,ENT_TIMER,.hl_done
        cps2_state_set a6,ENT_STATE,0           ; 4 -> 0 (grounded)
.hl_done:
        rts

; Shared horizontal D-pad step with clamping
hero_move_horiz:
        move.w  (G_HELD_INPUT,a5),d0
        move.w  (ENT_X,a6),d4
        btst    #BTN_BIT_LEFT,d0
        beq.s   .hm_right
        subq.w  #2,d4
.hm_right:
        btst    #BTN_BIT_RIGHT,d0
        beq.s   .hm_clamp
        addq.w  #2,d4
.hm_clamp:
        cps2_clamp_w d4,#16,#(CPS2_SCREEN_W-32)
        move.w  d4,(ENT_X,a6)
        rts
        cps2_endfunc

; -----------------------------------------------------------------------------
; spawn_spark: allocate a free slot from G_SPARK_POOL and initialize kinematics
; In: a5 = WRAM mid, a6 = hero entity, d2.l = Q16.16 initial vx
; -----------------------------------------------------------------------------
        cps2_func_local spawn_spark
        lea     (G_SPARK_POOL,a5),a2
        cps2_pool_alloc a2,ENT_STRIDE,SPARK_COUNT,d7,.sp_found
        rts                                     ; pool full
.sp_found:
        move.b  #1,(ENT_ACTIVE,a2)
        move.b  #24,(ENT_TIMER,a2)
        move.b  #1,(ENT_TILE,a2)
        move.l  (ENT_X,a6),(ENT_X,a2)
        move.l  (ENT_Y,a6),(ENT_Y,a2)
        move.l  d2,(ENT_VX,a2)
        move.l  #-$00028000,(ENT_VY,a2)
        move.l  #$00003000,(ENT_AY,a2)
        rts
        cps2_endfunc

; -----------------------------------------------------------------------------
; tick_and_draw_sparks: iterate fixed-stride pool, step physics, emit OBJ
; In: a0 = OBJ cursor (advanced), a5 = WRAM mid
; -----------------------------------------------------------------------------
        cps2_func_local tick_and_draw_sparks
        lea     (G_SPARK_POOL,a5),a6
        moveq   #(SPARK_COUNT-1),d5
.sp_loop:
        tst.b   (ENT_ACTIVE,a6)
        beq.s   .sp_next
        cps2_fx32_step a6,ENT_X,ENT_VX
        cps2_fx32_kinematics a6,ENT_Y,ENT_VY,ENT_AY
        cps2_timer_dec_b a6,ENT_TIMER,.sp_draw
        clr.b   (ENT_ACTIVE,a6)                 ; timer expired: free slot
        bra.s   .sp_next
.sp_draw:
        move.w  (ENT_X,a6),d6
        move.w  (ENT_Y,a6),d7
        cps2_obj_emit_16x16 a0,d6,d7,#(HERO_FIRST_TILE+1),#0
.sp_next:
        cps2_pool_next a6,ENT_STRIDE,d5,.sp_loop
        rts
        cps2_endfunc

; -----------------------------------------------------------------------------
; print_str: write NUL-terminated ASCII string to Scroll 1
; In:  a0 = string ptr, d0.w = col, d1.w = row, d2.w = palette (0..31)
; Clobbers: d0-d5, a0-a1
; -----------------------------------------------------------------------------
        cps2_func_local print_str
        lea     CPS2_SCR1_VRAM,a1
.ps_loop:
        moveq   #0,d3
        move.b  (a0)+,d3
        beq.s   .ps_done
        cps2_scr1_offset d0,d1,d4,d5
        swap    d3
        move.w  d2,d3
        cps2_scr_put a1,d4,d3
        addq.w  #1,d0
        bra.s   .ps_loop
.ps_done:
        rts
        cps2_endfunc

; -----------------------------------------------------------------------------
; print_hex16_leaf: print 4-digit hex word on Scroll 1 (stackless via a4)
; In:  d0.w = col, d1.w = row, d2.w = palette, d3.w = value, a4 = return PC
; Clobbers: d0-d7, a1
; -----------------------------------------------------------------------------
        cps2_func_local print_hex16_leaf
        lea     CPS2_SCR1_VRAM,a1
        moveq   #3,d6
.ph_loop:
        rol.w   #4,d3
        move.w  d3,d4
        andi.w  #$000f,d4
        cmpi.w  #10,d4
        blo.s   .ph_digit
        addi.w  #('A'-10),d4
        bra.s   .ph_put
.ph_digit:
        addi.w  #'0',d4
.ph_put:
        swap    d4
        move.w  d2,d4
        cps2_scr1_offset d0,d1,d5,d7
        cps2_scr_put a1,d5,d4
        addq.w  #1,d0
        dbra    d6,.ph_loop
        cps2_link_ret a4
        cps2_endfunc
