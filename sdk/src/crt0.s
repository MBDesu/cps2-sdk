        section vectors,data
        xdef    _vectors

_vectors:
        dc.l    $01000000                       ; 0 ($00): Initial SSP (top of 64 KB WRAM)
        dc.l    _start                          ; 1 ($04): Initial PC (Reset entry)
        dc.l    _exc_bus                        ; 2 ($08): Bus Error
        dc.l    _exc_addr                       ; 3 ($0C): Address Error
        dc.l    _exc_illegal                    ; 4 ($10): Illegal Instruction
        dc.l    _exc_div0                       ; 5 ($14): Zero Divide
        dc.l    _exc_chk                        ; 6 ($18): CHK
        dc.l    _exc_trapv                      ; 7 ($1C): TRAPV
        dc.l    _exc_priv                       ; 8 ($20): Privilege Violation
        dc.l    _irq_ignore                     ; 9 ($24): Trace
        dc.l    _exc_linea                      ; 10 ($28): Line-A Emulator
        dc.l    _exc_linef                      ; 11 ($2C): Line-F Emulator
        dcb.l   14,_irq_ignore                  ; 12..25 ($30..$64): Reserved and Level 1 IRQ
        dc.l    _vblank_handler                 ; 26 ($68): Level 2 Autovector (CPS2 VBlank IRQ)
        dc.l    _vblank_handler                 ; 27 ($6C): Level 3 Autovector
        dc.l    _raster_handler                 ; 28 ($70): Level 4 Autovector (CPS-B Scanline IRQ)
        dcb.l   227,_irq_ignore                 ; 29..255 ($74..$3FC): Remaining vectors

        section bss,bss
        cnop    0,4
        xdef    __cps2_frame_count
        xdef    __cps2_dropped_frames
        xdef    __cps2_last_wait_frame
        xdef    __cps2_vblank_flag
        xdef    __cps2_raster_cb

__cps2_frame_count:
        ds.l    1
__cps2_dropped_frames:
        ds.l    1
__cps2_last_wait_frame:
        ds.l    1
__cps2_raster_cb:
        ds.l    1
__cps2_vblank_flag:
        ds.w    1

        section text,code
        xdef    _start
        xref    main
        xref    __cps2_on_exception
        xref    _etext
        xref    _sdata
        xref    _edata
        xref    _sbss
        xref    _ebss
        xref    __init_array_start
        xref    __init_array_end

_start:
        move.w  #$2700,sr                       ; Mask all interrupts during init
        lea     $01000000,sp                    ; Reset stack pointer

; Copy .data from ROM (_etext) to WRAM (_sdata.._edata)
        lea     _etext,a0
        lea     _sdata,a1
        lea     _edata,a2
.copy_data:
        cmpa.l  a2,a1
        bge.s   .copy_done
        move.l  (a0)+,(a1)+
        bra.s   .copy_data
.copy_done:

; Zero .bss (_sbss.._ebss)
        lea     _sbss,a0
        lea     _ebss,a1
.zero_bss:
        cmpa.l  a1,a0
        bge.s   .zero_done
        clr.l   (a0)+
        bra.s   .zero_bss
.zero_done:

; Run C++ global/static constructors (__init_array_start..__init_array_end)
        lea     __init_array_start,a2
        lea     __init_array_end,a3
.init_loop:
        cmpa.l  a3,a2
        bge.s   .init_done
        movea.l (a2)+,a0
        jsr     (a0)
        bra.s   .init_loop
.init_done:

        move.w  #$2000,sr                       ; Enable interrupts (Supervisor mode, IPL 0)
        jsr     main
.halt:
        stop    #$2000
        bra.s   .halt

_vblank_handler:
        addq.l  #1,__cps2_frame_count
        move.w  #1,__cps2_vblank_flag
        movem.l d0-d7/a0-a6,-(sp)
        jsr     _ZN4cps29on_vblankEv
        movem.l (sp)+,d0-d7/a0-a6
        rte

_raster_handler:
        movem.l d0-d1/a0-a1,-(sp)
        movea.l __cps2_raster_cb,a0
        move.l  a0,d0
        beq.s   .rh_weak
        jsr     (a0)
        bra.s   .rh_done
.rh_weak:
        jsr     _ZN4cps29on_rasterEv
.rh_done:
        movem.l (sp)+,d0-d1/a0-a1
        rte

_exc_bus:
        move.w  #2,-(sp)
        bra.s   _exc_common
_exc_addr:
        move.w  #3,-(sp)
        bra.s   _exc_common
_exc_illegal:
        move.w  #4,-(sp)
        bra.s   _exc_common
_exc_div0:
        move.w  #5,-(sp)
        bra.s   _exc_common
_exc_chk:
        move.w  #6,-(sp)
        bra.s   _exc_common
_exc_trapv:
        move.w  #7,-(sp)
        bra.s   _exc_common
_exc_priv:
        move.w  #8,-(sp)
        bra.s   _exc_common
_exc_linea:
        move.w  #10,-(sp)
        bra.s   _exc_common
_exc_linef:
        move.w  #11,-(sp)
_exc_common:
        move.w  #$2700,sr
        movem.l d0-d7/a0-a6,-(sp)
        move.l  sp,-(sp)
        jsr     __cps2_on_exception
        addq.l  #4,sp
.exc_halt:
        stop    #$2700
        bra.s   .exc_halt

_irq_ignore:
        rte

        weak    _ZN4cps29on_vblankEv
_ZN4cps29on_vblankEv:
        rts

        weak    _ZN4cps29on_rasterEv
_ZN4cps29on_rasterEv:
        rts
