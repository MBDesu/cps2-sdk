; =============================================================================
; cps2_abi.inc - Section, C/C++ ABI interop, and ROM patch hook macros
;
; GCC m68k ABI summary:
;   Scratch (caller-saved): d0-d1, a0-a1
;   Preserved (callee-saved): d2-d7, a2-a6
;   Patch mode (-ffixed-a5): a5 holds commercial game RAM base; do not clobber
;   Return value: d0 (32-bit int / pointer on m68k-elf; set a0=d0 too for SVR4)
;   Stack arguments at entry (before pushes):
;     (4,sp)  = arg 0
;     (8,sp)  = arg 1
;     (12,sp) = arg 2 ...
; =============================================================================
        ifnd    CPS2_ABI_INC
CPS2_ABI_INC    equ     1

; --- Patch Hook Flags (matches cps2::patch::HookFlags) -----------------------
CPS2_HOOK_NONE          equ     0
CPS2_HOOK_AFTER_ORIG    equ     1               ; Run stolen instruction(s) before handler
CPS2_HOOK_PRIVATE_STACK equ     2               ; Switch SP to dedicated PATCH_RAM stack
CPS2_HOOK_SAVE_ALL_REGS equ     4               ; Save/restore d0-d7/a0-a6
CPS2_HOOK_SKIP_INIT     equ     8               ; Omit per-call _cps2_patch_init_once check
CPS2_HOOK_PASS_REGS     equ     16              ; Pass HookRegs* in (4,sp)
CPS2_HOOK_SKIP_ORIG     equ     32              ; Replace stolen instruction(s)

; --- cps2::patch::HookRegs struct offsets (66 bytes) -------------------------
CPS2_HOOK_D0            equ     0
CPS2_HOOK_D1            equ     4
CPS2_HOOK_D2            equ     8
CPS2_HOOK_D3            equ     12
CPS2_HOOK_D4            equ     16
CPS2_HOOK_D5            equ     20
CPS2_HOOK_D6            equ     24
CPS2_HOOK_D7            equ     28
CPS2_HOOK_A0            equ     32
CPS2_HOOK_A1            equ     36
CPS2_HOOK_A2            equ     40
CPS2_HOOK_A3            equ     44
CPS2_HOOK_A4            equ     48
CPS2_HOOK_A5            equ     52
CPS2_HOOK_A6            equ     56
CPS2_HOOK_SR            equ     60
CPS2_HOOK_PC            equ     62
CPS2_HOOK_REGS_SIZE     equ     66

; --- Function and Data Section Macros (--gc-sections friendly) ---------------

; Begin an exported function in its own .text.<name> section so --gc-sections
; strips it automatically when unreferenced.
cps2_func       macro
        section .text.\1,code
        cnop    0,2
        xdef    \1
\1:
        endm

; Begin a file-local function in its own .text.<name> section.
cps2_func_local macro
        section .text.\1,code
        cnop    0,2
\1:
        endm

; End marker (no-op; aids readability and matching).
cps2_endfunc    macro
        endm

; Exported read-only data symbol in .rodata.<name> (long-aligned, non-executable).
; MUST use ,data (never ,code) so CPS2 encryption does not encrypt data as opcodes.
cps2_rodata     macro
        section .rodata.\1,data
        cnop    0,4
        xdef    \1
\1:
        endm

; Exported zero-initialized WRAM symbol in .bss.<name> (long-aligned).
cps2_bss        macro
        section .bss.\1,bss
        cnop    0,4
        xdef    \1
\1:
        endm

; Save / restore register lists on the stack.
cps2_save       macro
        movem.l \1,-(sp)
        endm

cps2_restore    macro
        movem.l (sp)+,\1
        endm

; Emit a 12-byte cps2_patcher hook descriptor into .cps2_hooks.
; Place at top level (switches active section back to .text afterwards).
; Args: \1 = target_rom_addr, \2 = handler_symbol, \3 = flags (default 0)
cps2_patch_hook macro
        section .cps2_hooks,data
        cnop    0,4
        dc.l    \1
        dc.l    \2
        ifge    NARG-3
        dc.l    \3
        else
        dc.l    CPS2_HOOK_NONE
        endif
        section .text,code
        endm

        endif   ; CPS2_ABI_INC
