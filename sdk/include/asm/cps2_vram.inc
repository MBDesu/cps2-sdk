; =============================================================================
; cps2_vram.inc - Scroll nametable, layer control, and palette macros
; Matches cps2_vram.h, cps2_palette.h, and cps2_scroll.h bit-for-bit.
; =============================================================================
        ifnd    CPS2_VRAM_INC
CPS2_VRAM_INC   equ     1

        incdir  ".."
        include "asm/cps2_hw.inc"

; --- Layer Enable Bitmasks ($800166 low 6 bits) ------------------------------
LAYER_MASK_OBJ          equ     $0001
LAYER_MASK_SCR1         equ     $0002
LAYER_MASK_SCR2         equ     $0004
LAYER_MASK_SCR3         equ     $0008
LAYER_MASK_STARS1       equ     $0010
LAYER_MASK_STARS2       equ     $0020
LAYER_MASK_ALL          equ     $000f

; --- Layer IDs (for CPSB_LAYER_CTRL priority slots) --------------------------
LAYER_ID_OBJ            equ     0
LAYER_ID_SCR1           equ     1
LAYER_ID_SCR2           equ     2
LAYER_ID_SCR3           equ     3

; --- Tile Attribute Bitmasks -------------------------------------------------
TILE_PAL_MASK           equ     $001f
TILE_FLIP_X             equ     $0020
TILE_FLIP_Y             equ     $0040
TILE_FLIP_XY            equ     $0060

; --- Built-in Scroll Font Tile Indices (cps2_packer builtin font) ------------
TILE_CHECKER_8          equ     $0001
TILE_SOLID_8            equ     $0002
TILE_TRANSPARENT_8      equ     $0020
TILE_SOLID_16           equ     $0008
TILE_TRANSPARENT_16     equ     $0011
TILE_TRANSPARENT_32     equ     $0001
TILE_SOLID_32           equ     $0002

; --- Palette Page Byte Offsets (within Bank 0 $900000 or Bank 1 $902000) -----
PAL_PAGE_OBJ            equ     $0000
PAL_PAGE_SCR1           equ     $0400
PAL_PAGE_SCR2           equ     $0800
PAL_PAGE_SCR3           equ     $0c00
PAL_SLOT_STRIDE         equ     $0020           ; 16 colors * 2 bytes = 32 bytes
PAL_BACKDROP_ADDR       equ     CPS2_GFX_RAM+$17fe

; --- Common 0xFRGB Palette Colors --------------------------------------------
COLOR_BLACK             equ     $f000
COLOR_WHITE             equ     $ffff
COLOR_RED               equ     $ff00
COLOR_GREEN             equ     $f0f0
COLOR_BLUE              equ     $f00f
COLOR_YELLOW            equ     $fff0
COLOR_CYAN              equ     $f0ff
COLOR_MAGENTA           equ     $ff0f
COLOR_GRAY              equ     $f888

; --- Banked 64x64 Scroll Nametable Byte Offset Macros ------------------------

; Compute Scroll 1 (8x8) banked byte offset:
;   out = ((row & $20) << 8) | ((row & $1f) << 2) | ((col & $3f) << 7)
; Args: \1 = col Dn, \2 = row Dn, \3 = out Dn, \4 = scratch Dn (all distinct)
cps2_scr1_offset macro
        move.w  \2,\3
        andi.w  #$001f,\3
        add.w   \3,\3
        add.w   \3,\3                           ; (row & $1f) << 2
        move.w  \2,\4
        andi.w  #$0020,\4
        lsl.w   #8,\4                           ; (row & $20) << 8
        or.w    \4,\3
        move.w  \1,\4
        andi.w  #$003f,\4
        lsl.w   #7,\4                           ; (col & $3f) << 7
        or.w    \4,\3
        andi.l  #$0000ffff,\3
        endm

; Compute Scroll 2 (16x16) banked byte offset:
;   out = ((row & $30) << 8) | ((row & $0f) << 2) | ((col & $3f) << 6)
; Args: \1 = col Dn, \2 = row Dn, \3 = out Dn, \4 = scratch Dn (all distinct)
cps2_scr2_offset macro
        move.w  \2,\3
        andi.w  #$000f,\3
        add.w   \3,\3
        add.w   \3,\3                           ; (row & $0f) << 2
        move.w  \2,\4
        andi.w  #$0030,\4
        lsl.w   #8,\4                           ; (row & $30) << 8
        or.w    \4,\3
        move.w  \1,\4
        andi.w  #$003f,\4
        lsl.w   #6,\4                           ; (col & $3f) << 6
        or.w    \4,\3
        andi.l  #$0000ffff,\3
        endm

; Compute Scroll 3 (32x32) banked byte offset:
;   out = ((row & $38) << 8) | ((row & $07) << 2) | ((col & $3f) << 5)
; Args: \1 = col Dn, \2 = row Dn, \3 = out Dn, \4 = scratch Dn (all distinct)
cps2_scr3_offset macro
        move.w  \2,\3
        andi.w  #$0007,\3
        add.w   \3,\3
        add.w   \3,\3                           ; (row & $07) << 2
        move.w  \2,\4
        andi.w  #$0038,\4
        lsl.w   #8,\4                           ; (row & $38) << 8
        or.w    \4,\3
        move.w  \1,\4
        andi.w  #$003f,\4
        lsl.w   #5,\4                           ; (col & $3f) << 5
        or.w    \4,\3
        andi.l  #$0000ffff,\3
        endm

; Write a 32-bit tile|attr entry at (base_a, off_d.l).
; Args: \1 = base An (e.g. CPS2_SCR1_VRAM), \2 = offset Dn.l, \3 = packed (tile<<16)|attr Dn
cps2_scr_put    macro
        move.l  \3,(\1,\2.l)
        endm

; Fast 16-color (32-byte) subpalette copy using 8 unrolled longword moves.
; Uses no extra registers beyond src/dst pointers.
; Args: \1 = src An (advanced by 32), \2 = dst An (advanced by 32)
; Cost: 160 cyc (vs ~800 cyc for naive word loop)
cps2_pal_load   macro
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        move.l  (\1)+,(\2)+
        endm

; Fast 16-color (32-byte) subpalette copy using movem.l (148 cyc).
; Args: \1 = src An (advanced by 32), \2 = dst An (unchanged)
; Clobbers: d0-d7
cps2_pal_load_movem macro
        movem.l (\1)+,d0-d7
        movem.l d0-d7,(\2)
        endm

; Commit palette bank 0 ($9000) or bank 1 ($9020) to CPSA_PAL_BASE.
; Args: \1 = bank (0 or 1, default 0)
cps2_pal_commit macro
        ifge    NARG-1
        ifeq    \1
        move.w  #$9000,CPSA_PAL_BASE
        else
        move.w  #$9020,CPSA_PAL_BASE
        endif
        else
        move.w  #$9000,CPSA_PAL_BASE
        endif
        endm

; Initialize CPS-A/CPS-B video registers to standard SDK defaults:
;   OBJ=$700000, SCR1=$904000, SCR2=$908000, SCR3=$90c000,
;   Order: SCR3(back), SCR2, SCR1, OBJ(top), all 4 layers enabled.
; Args: \1 = layer enable mask (optional, default LAYER_MASK_ALL = $000f)
; Clobbers: a0
cps2_video_init macro
        lea     CPS2_CPSA_BASE,a0
        move.w  #$7000,(CPSA_OFS_OBJ_BASE,a0)
        move.w  #$9040,(CPSA_OFS_SCR1_BASE,a0)
        move.w  #$9080,(CPSA_OFS_SCR2_BASE,a0)
        move.w  #$90c0,(CPSA_OFS_SCR3_BASE,a0)
        clr.l   (CPSA_OFS_SCR1_X,a0)            ; scr1_x + scr1_y
        clr.l   (CPSA_OFS_SCR2_X,a0)            ; scr2_x + scr2_y
        clr.l   (CPSA_OFS_SCR3_X,a0)            ; scr3_x + scr3_y
        move.w  #$003e,(CPSA_OFS_VIDEO_CTRL,a0)
        lea     CPS2_CPSB_BASE,a0
        ifge    NARG-1
        move.w  #($06c0|((\1)&$003f)),(CPSB_OFS_LAYER_CTRL,a0)
        else
        move.w  #($06c0|LAYER_MASK_ALL),(CPSB_OFS_LAYER_CTRL,a0)
        endif
        clr.l   (CPSB_OFS_PRI_MASK0,a0)         ; pri_mask[0..1]
        clr.l   (CPSB_OFS_PRI_MASK2,a0)         ; pri_mask[2..3]
        move.w  #$003f,(CPSB_OFS_PAL_CTRL,a0)
        move.w  #$6420,CPS2_OBJ_PRI_REG
        endm

        endif   ; CPS2_VRAM_INC
