; =============================================================================
; cps2_hw.inc - CPS2 hardware memory map, register equates, and core macros
; Syntax: vasmm68k_mot (Motorola 68000, lowercase, parenthesized displacements)
; =============================================================================
        ifnd    CPS2_HW_INC
CPS2_HW_INC     equ     1

; --- Memory Map --------------------------------------------------------------
CPS2_ROM_BASE           equ     $000000
CPS2_OBJ_REGS           equ     $400000
CPS2_QSOUND_RAM         equ     $618000
CPS2_QSOUND_SIZE        equ     $002000
CPS2_EXTRA_RAM          equ     $660000
CPS2_OBJ_FRONT          equ     $700000
CPS2_OBJ_BACK           equ     $708000
CPS2_CPSA_BASE          equ     $800100
CPS2_CPSB_BASE          equ     $800140
CPS2_CPSA_MIRROR        equ     $804100         ; Commercial ROM CPS-A alias
CPS2_CPSB_MIRROR        equ     $804140         ; Commercial ROM CPS-B alias
CPS2_GFX_RAM            equ     $900000
CPS2_PAL_BANK0          equ     $900000
CPS2_PAL_BANK1          equ     $902000
CPS2_SCR1_VRAM          equ     $904000         ; Default video::init Scroll 1 base
CPS2_SCR2_VRAM          equ     $908000         ; Default video::init Scroll 2 base
CPS2_SCR3_VRAM          equ     $90c000         ; Default video::init Scroll 3 base
CPS2_ROWSCROLL_RAM      equ     $910000
CPS2_WRAM_BASE          equ     $ff0000
CPS2_WRAM_MID           equ     $ff8000         ; Capcom a5 base covering full 64 KB WRAM
CPS2_STACK_TOP          equ     $01000000

; --- CPS-A Register Offsets (relative to CPS2_CPSA_BASE = $800100) -----------
CPSA_OFS_OBJ_BASE       equ     $00
CPSA_OFS_SCR1_BASE      equ     $02
CPSA_OFS_SCR2_BASE      equ     $04
CPSA_OFS_SCR3_BASE      equ     $06
CPSA_OFS_ROWSCROLL_BASE equ     $08
CPSA_OFS_PAL_BASE       equ     $0a
CPSA_OFS_SCR1_X         equ     $0c
CPSA_OFS_SCR1_Y         equ     $0e
CPSA_OFS_SCR2_X         equ     $10
CPSA_OFS_SCR2_Y         equ     $12
CPSA_OFS_SCR3_X         equ     $14
CPSA_OFS_SCR3_Y         equ     $16
CPSA_OFS_STARS1_X       equ     $18
CPSA_OFS_STARS1_Y       equ     $1a
CPSA_OFS_STARS2_X       equ     $1c
CPSA_OFS_STARS2_Y       equ     $1e
CPSA_OFS_ROWSCROLL_START equ    $20
CPSA_OFS_VIDEO_CTRL     equ     $22

; --- CPS-A Absolute Addresses ------------------------------------------------
CPSA_OBJ_BASE           equ     CPS2_CPSA_BASE+CPSA_OFS_OBJ_BASE
CPSA_SCR1_BASE          equ     CPS2_CPSA_BASE+CPSA_OFS_SCR1_BASE
CPSA_SCR2_BASE          equ     CPS2_CPSA_BASE+CPSA_OFS_SCR2_BASE
CPSA_SCR3_BASE          equ     CPS2_CPSA_BASE+CPSA_OFS_SCR3_BASE
CPSA_ROWSCROLL_BASE     equ     CPS2_CPSA_BASE+CPSA_OFS_ROWSCROLL_BASE
CPSA_PAL_BASE           equ     CPS2_CPSA_BASE+CPSA_OFS_PAL_BASE
CPSA_SCR1_X             equ     CPS2_CPSA_BASE+CPSA_OFS_SCR1_X
CPSA_SCR1_Y             equ     CPS2_CPSA_BASE+CPSA_OFS_SCR1_Y
CPSA_SCR2_X             equ     CPS2_CPSA_BASE+CPSA_OFS_SCR2_X
CPSA_SCR2_Y             equ     CPS2_CPSA_BASE+CPSA_OFS_SCR2_Y
CPSA_SCR3_X             equ     CPS2_CPSA_BASE+CPSA_OFS_SCR3_X
CPSA_SCR3_Y             equ     CPS2_CPSA_BASE+CPSA_OFS_SCR3_Y
CPSA_STARS1_X           equ     CPS2_CPSA_BASE+CPSA_OFS_STARS1_X
CPSA_STARS1_Y           equ     CPS2_CPSA_BASE+CPSA_OFS_STARS1_Y
CPSA_STARS2_X           equ     CPS2_CPSA_BASE+CPSA_OFS_STARS2_X
CPSA_STARS2_Y           equ     CPS2_CPSA_BASE+CPSA_OFS_STARS2_Y
CPSA_ROWSCROLL_START    equ     CPS2_CPSA_BASE+CPSA_OFS_ROWSCROLL_START
CPSA_VIDEO_CTRL         equ     CPS2_CPSA_BASE+CPSA_OFS_VIDEO_CTRL

; --- CPS-B Register Offsets (relative to CPS2_CPSB_BASE = $800140) -----------
CPSB_OFS_MULT1          equ     $00
CPSB_OFS_MULT2          equ     $02
CPSB_OFS_MULT_LO        equ     $04
CPSB_OFS_MULT_HI        equ     $06
CPSB_OFS_RASTER_HPOS    equ     $0e
CPSB_OFS_RASTER_CNT0    equ     $10
CPSB_OFS_RASTER_CNT1    equ     $12
CPSB_OFS_LAYER_CTRL     equ     $26
CPSB_OFS_PRI_MASK0      equ     $28
CPSB_OFS_PRI_MASK1      equ     $2a
CPSB_OFS_PRI_MASK2      equ     $2c
CPSB_OFS_PRI_MASK3      equ     $2e
CPSB_OFS_PAL_CTRL       equ     $30
CPSB_OFS_BOARD_ID       equ     $32

; --- CPS-B Absolute Addresses ------------------------------------------------
CPSB_MULT1              equ     CPS2_CPSB_BASE+CPSB_OFS_MULT1
CPSB_MULT2              equ     CPS2_CPSB_BASE+CPSB_OFS_MULT2
CPSB_MULT_LO            equ     CPS2_CPSB_BASE+CPSB_OFS_MULT_LO
CPSB_MULT_HI            equ     CPS2_CPSB_BASE+CPSB_OFS_MULT_HI
CPSB_RASTER_HPOS        equ     CPS2_CPSB_BASE+CPSB_OFS_RASTER_HPOS
CPSB_RASTER_CNT0        equ     CPS2_CPSB_BASE+CPSB_OFS_RASTER_CNT0
CPSB_RASTER_CNT1        equ     CPS2_CPSB_BASE+CPSB_OFS_RASTER_CNT1
CPSB_LAYER_CTRL         equ     CPS2_CPSB_BASE+CPSB_OFS_LAYER_CTRL
CPSB_PRI_MASK0          equ     CPS2_CPSB_BASE+CPSB_OFS_PRI_MASK0
CPSB_PRI_MASK1          equ     CPS2_CPSB_BASE+CPSB_OFS_PRI_MASK1
CPSB_PRI_MASK2          equ     CPS2_CPSB_BASE+CPSB_OFS_PRI_MASK2
CPSB_PRI_MASK3          equ     CPS2_CPSB_BASE+CPSB_OFS_PRI_MASK3
CPSB_PAL_CTRL           equ     CPS2_CPSB_BASE+CPSB_OFS_PAL_CTRL
CPSB_BOARD_ID           equ     CPS2_CPSB_BASE+CPSB_OFS_BOARD_ID

; --- CPS2 OBJ Config Registers ($400000) -------------------------------------
CPS2_OBJ_OFS_BASE       equ     $00
CPS2_OBJ_OFS_PRI        equ     $04
CPS2_OBJ_OFS_X          equ     $08
CPS2_OBJ_OFS_Y          equ     $0a

CPS2_OBJ_BASE_REG       equ     CPS2_OBJ_REGS+CPS2_OBJ_OFS_BASE
CPS2_OBJ_PRI_REG        equ     CPS2_OBJ_REGS+CPS2_OBJ_OFS_PRI
CPS2_OBJ_X_OFS          equ     CPS2_OBJ_REGS+CPS2_OBJ_OFS_X
CPS2_OBJ_Y_OFS          equ     CPS2_OBJ_REGS+CPS2_OBJ_OFS_Y

; --- I/O and Board Latches ($804000+) ----------------------------------------
CPS2_REG_IN0            equ     $804000
CPS2_REG_IN1            equ     $804010
CPS2_REG_IN2            equ     $804020
CPS2_REG_IN3            equ     $804030
CPS2_REG_BOARD_OUT      equ     $804040
CPS2_REG_OBJ_BANK       equ     $8040e0

; --- Display Geometry and Raster Constants -----------------------------------
CPS2_SCREEN_W           equ     384
CPS2_SCREEN_H           equ     224
CPS2_SCR1_LEFT          equ     8
CPS2_SCR1_TOP           equ     2
CPS2_SCR1_COLS          equ     48
CPS2_SCR1_ROWS          equ     28

CPS2_RASTER_FRAME_START equ     259
CPS2_RASTER_VIS_OFFSET  equ     19
CPS2_RASTER_RELOAD_BIT  equ     $8000
CPS2_RASTER_DISABLE     equ     $81ff

; --- Interrupt and VBlank Macros ---------------------------------------------

; Mask all maskable interrupts (Supervisor IPL 7)
cps2_irq_off    macro
        move.w  #$2700,sr
        endm

; Enable all interrupts (Supervisor IPL 0)
cps2_irq_on     macro
        move.w  #$2000,sr
        endm

; Race-free sleep until next VBlank interrupt (Level 2/3 IRQ).
; Uses crt0.s __cps2_vblank_flag so Level 4 raster IRQs never cause false wakeups.
; Clobbers: cc
cps2_wait_vblank macro
        xref    __cps2_vblank_flag
        clr.w   __cps2_vblank_flag
.vbl_wait_\@:
        move.w  #$2300,sr
        tst.w   __cps2_vblank_flag
        bne.s   .vbl_done_\@
        stop    #$2000
        bra.s   .vbl_wait_\@
.vbl_done_\@:
        move.w  #$2000,sr
        endm

; Arm CPS-B raster counter 0 or 1 for a visible scanline (0..223) reloaded at
; frame_start (vdump 259).
; Args: \1 = visible_line (imm or Dn), \2 = counter (0 or 1, default 0)
; Clobbers: d0 (if \1 is not immediate)
cps2_set_raster_line macro
        ifge    NARG-2
        ifeq    \2
        move.w  #(((\1)+CPS2_RASTER_VIS_OFFSET)&$01ff),CPSB_RASTER_CNT0
        else
        move.w  #(((\1)+CPS2_RASTER_VIS_OFFSET)&$01ff),CPSB_RASTER_CNT1
        endif
        else
        move.w  #(((\1)+CPS2_RASTER_VIS_OFFSET)&$01ff),CPSB_RASTER_CNT0
        endif
        endm

; Re-arm CPS-B raster counter mid-frame relative to current scanline (immediate).
; Args: \1 = delta_lines (imm), \2 = counter (0 or 1, default 0)
cps2_set_raster_rel macro
        ifge    NARG-2
        ifeq    \2
        move.w  #(CPS2_RASTER_RELOAD_BIT|((\1)&$01ff)),CPSB_RASTER_CNT0
        else
        move.w  #(CPS2_RASTER_RELOAD_BIT|((\1)&$01ff)),CPSB_RASTER_CNT1
        endif
        else
        move.w  #(CPS2_RASTER_RELOAD_BIT|((\1)&$01ff)),CPSB_RASTER_CNT0
        endif
        endm

; Disable CPS-B raster counter (0 or 1, default 0).
cps2_disable_raster macro
        ifge    NARG-1
        ifeq    \1
        move.w  #CPS2_RASTER_DISABLE,CPSB_RASTER_CNT0
        else
        move.w  #CPS2_RASTER_DISABLE,CPSB_RASTER_CNT1
        endif
        else
        move.w  #CPS2_RASTER_DISABLE,CPSB_RASTER_CNT0
        endif
        endm

        endif   ; CPS2_HW_INC
