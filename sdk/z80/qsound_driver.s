; ==============================================================================
; cps2-sdk Default 16-Channel QSound Z80 Driver (PCM + Bytecode Sequencer)
; ==============================================================================
; Z80 Memory Map on CPS2:
;   0x0000..0x0037 : Reset vector trampoline
;   0x0038..0x0050 : Mode 1 IRQ vector trampoline (252 Hz QSound timer)
;   0x0a00..0x17ff : Driver and Sequencer code
;   0x1800..0x18ff : Sequence Directory Table (64 entries x 4 bytes, populated by cps2_packer)
;                    +0: romBank (0..15), +1: addrLo, +2: addrHi, +3: flags
;   0x2000..0x3fff : Sample table (512 entries x 16 bytes, id = 1..511, populated by cps2_packer)
;                    +0..1: startAddr, +2..3: endAddr, +4..5: loopLen
;                    +6..7: pitch, +8..9: bank, +10: chunkCount
;                    +11..12: lastEndAddr, +13..14: lastTicks, +15: loopChunkIdx
;   0x4000..0x47ff : Extended BGM loop table (512 x 4 bytes, id = 1..511, populated by cps2_packer)
;                    +0..1: loopStartAddr, +2..3: loopFirstTicks
;   0x8000..0xbfff : Banked Z80 ROM window (controlled via 0xD003) -> Sequence bytecode
;   0xc000..0xcfff : 68000 Shared RAM (0x618000..0x619fff odd bytes)
;                    0xc000 = Command strobe
;                    0xc002 = cmd hi, 0xc003 = cmd lo
;                    0xc004 = param (pan, channel, or seq_id)
;                    0xc005 = per-SFX / channel vol (0 or 0x7f = 100%, 1..0x7e scaled)
;                    0xc006..0xc007 = pitch override (BE16; 0x0000 = table pitch)
;                    0xc008 = Master vol (0..0x7f)
;                    0xc009 = Status (bit0=BGM active, bit1=paused, bit2=fading, bit3=SEQ active)
;                    0xc00a = Last allocated SFX channel (1..15)
;   0xd000..0xd003 : QSound DSP write ports (0xd000=hi, 0xd001=lo, 0xd002=reg,
;                    0xd003=z80 bank [3:0] + DSP reset release bit 7 [1=run, 0=reset])
;   0xf000..0xf047 : Z80 private work RAM
;                    0xf000 = Next round-robin SFX channel (2..15)
;                    0xf001 = Paused flag (0 = running, 1 = paused)
;                    0xf002 = Fade speed (0 = off, >0 = IRQ ticks per volume step)
;                    0xf003 = Fade tick countdown
;                    0xf004 = Last applied master volume (0x00..0x7f)
;                    0xf005 = Active streaming BGM flag (0 = off, 1 = on)
;                    0xf006 = Current streaming chunk index (0..chunkCount-1)
;                    0xf007 = Total streaming chunkCount
;                    0xf008..0xf009 = 16-bit IRQ tick countdown for current chunk
;                    0xf00a = Custom-loop start override pending on current wrap chunk
;                    0xf00b = Active PCM BGM channel (0 or 1)
;                    0xf00c = Next PCM BGM channel scratch during chunk switch
;                    0xf00d..0xf00e = Active streaming BGM sample ID (1..511, 16-bit LE)
;                    0xf010..0xf02f = Channel active flags / base vol (16 x 2 bytes)
;                    0xf030..0xf03f = Per-channel relative volume (16 bytes, 0..0x7f)
;                    0xf040 = Sequencer active (0 = off, 1 = playing)
;                    0xf041 = Sequencer current Z80 ROM bank
;                    0xf042..0xf043 = Sequencer bytecode pointer (16-bit LE in 0x8000..0xbfff)
;                    0xf044..0xf045 = Sequencer wait tick countdown (16-bit LE)
;                    0xf046 = Active sequence ID (0..63)
; ==============================================================================

        org     0x0000

start:
        DI
        IM      1
        LD      sp, 0xFFF0
        JP      boot_init

; ------------------------------------------------------------------------------
; 252 Hz QSound IRQ (IM 1 vector at 0x0038)
; ------------------------------------------------------------------------------
        org     0x0038

irq_handler:
        PUSH    AF
        PUSH    BC
        PUSH    DE
        PUSH    HL
        JP      irq_body

; ------------------------------------------------------------------------------
; Driver Routines and Main Loop (0x0A00..0x17FF; Sequence Directory at 0x1800)
; ------------------------------------------------------------------------------
        org     0x0A00

irq_body:
        ; Skip streaming and sequencer ticks if paused (0xF001 != 0)
        LD      A, (0xF001)
        or      A
        JP      NZ, irq_fade_check

        ; --- Sequencer Tick (252 Hz) ---
        LD      A, (0xF040)
        or      A
        JR      Z, irq_no_seq
        CALL    seq_tick
irq_no_seq:

        ; --- PCM Streaming BGM Tick ---
        LD      A, (0xF005)
        or      A
        JP      Z, irq_fade_check

        ; Decrement 16-bit chunk tick counter at (0xF008)
        LD      HL, (0xF008)
        DEC     HL
        LD      (0xF008), HL
        LD      A, H
        or      L
        JP      NZ, irq_fade_check

        ; Chunk timer expired: advance chunk index (0xF006)
        LD      A, (0xF006)
        INC     A
        LD      B, A
        LD      A, (0xF007)                     ; chunkCount
        CP      B
        JR      NZ, bgm_store_chunk_zero_start

        ; Wrapped past final chunk: read loopChunkIdx (+15 in sample table)
        LD      HL, (0xF00D)
        add     HL, HL
        add     HL, HL
        add     HL, HL
        add     HL, HL
        LD      DE, 0x200F
        add     HL, DE
        LD      B, (HL)                         ; B = loopChunkIdx (0..chunkCount-1)
        LD      A, 1
        LD      (0xF00A), A
        JR      bgm_store_chunk

bgm_store_chunk_zero_start:
        XOR     A
        LD      (0xF00A), A

bgm_store_chunk:
        LD      A, B
        LD      (0xF006), A

        ; Toggle silent ping-pong BGM channel into (0xF00C) = ((0xF00B) + 1) & 1
        LD      A, (0xF00B)
        INC     A
        and     0x01
        LD      (0xF00C), A

        ; Look up sample table entry: HL = 0x2000 + (bgm_id * 16)
        LD      HL, (0xF00D)
        add     HL, HL
        add     HL, HL
        add     HL, HL
        add     HL, HL
        LD      DE, 0x2000
        add     HL, DE

        ; Read startBank (+8, +9) into DE and add chunkIndex (B)
        LD      DE, 8
        add     HL, DE
        LD      D, (HL)
        INC     HL
        LD      E, (HL)
        INC     HL
        INC     HL                              ; HL = +11 (lastEndAddr)

        LD      A, E
        add     A, B
        LD      E, A

        ; Write new Bank to silent next_ch (Reg 0x00 on ((next_ch + 15) & 0x0F))
        LD      A, (0xF00C)
        add     A, 15
        and     0x0F
        LD      C, A
        LD      A, 0x00
        CALL    write_qsound_ch

        ; Program endAddr/ticks on silent C = next_ch (reload B = chunkIndex)
        LD      A, (0xF00C)
        LD      C, A
        LD      A, (0xF006)
        LD      B, A

        ; Default ticks/endAddr: check if final chunk (B == chunkCount - 1)
        LD      A, (0xF007)
        DEC     A
        CP      B
        JR      NZ, bgm_full_chunk

        ; Final chunk: endAddr = (+11, +12), ticks = (+13, +14)
        LD      D, (HL)
        INC     HL
        LD      E, (HL)
        INC     HL
        LD      A, 0x05
        CALL    write_qsound_ch

        LD      D, (HL)
        INC     HL
        LD      E, (HL)
        EX      DE, HL
        LD      (0xF008), HL
        JR      bgm_prog_next_ch

bgm_full_chunk:
        ; Full chunk: endAddr = 0x7EE8 (-32768 + 65000 + 256 lookahead), ticks = 676 (0x02A4 @ 250 Hz)
        LD      DE, 0x7EE8
        LD      A, 0x05
        CALL    write_qsound_ch

        LD      HL, 0x02A4
        LD      (0xF008), HL

bgm_prog_next_ch:
        ; Program loopLen=1, pitch=0x1000, pan=center on silent C = next_ch
        LD      DE, 0x0001
        LD      A, 0x04
        CALL    write_qsound_ch

        LD      DE, 0x1000
        LD      A, 0x02
        CALL    write_qsound_ch

        LD      D, 0x01
        LD      E, 0x20
        LD      A, 0x80
        add     A, C
        CALL    write_qsound_raw

bgm_check_loop_start:
        LD      DE, 0x8000                      ; Default full-bank startAddr = 0x8000
        LD      A, (0xF00A)
        or      A
        JR      Z, bgm_retrigger

        ; Look up 0x4000 + bgm_id * 4 -> loopStartAddr (+0..1), loopFirstTicks (+2..3)
        LD      HL, (0xF00D)
        add     HL, HL
        add     HL, HL
        LD      DE, 0x4000
        add     HL, DE
        INC     HL
        INC     HL                              ; HL = +2 (loopFirstTicks)
        LD      D, (HL)
        INC     HL
        LD      E, (HL)
        LD      A, D
        or      E
        JR      Z, bgm_default_start

        EX      DE, HL
        LD      (0xF008), HL
        EX      DE, HL
        DEC     HL
        DEC     HL
        DEC     HL
        LD      D, (HL)
        INC     HL
        LD      E, (HL)
        JR      bgm_retrigger

bgm_default_start:
        LD      DE, 0x8000

bgm_retrigger:
        LD      A, 0x01
        CALL    write_qsound_ch

        LD      DE, 0x0000
        LD      A, 0x03
        CALL    write_qsound_ch

        ; Atomic handoff: mute old channel (0xF00B), unmute new channel (0xF00C)
        LD      A, (0xF00B)
        LD      C, A
        CALL    stop_single_channel

        LD      A, (0xF00C)
        LD      (0xF00B), A
        LD      C, A
        add     A, A
        add     A, 0x10
        LD      L, A
        LD      H, 0xF0
        LD      A, 0x0F
        LD      (HL), A
        INC     HL
        LD      A, 0xE0
        LD      (HL), A

        LD      A, (0xF001)
        or      A
        JR      NZ, irq_fade_check

        CALL    calc_ch_vol
        LD      A, 0x06
        CALL    write_qsound_ch

irq_fade_check:
        LD      A, (0xF002)                     ; Fade speed (0 = inactive)
        or      A
        JR      Z, irq_done

        LD      A, (0xF003)
        DEC     A
        LD      (0xF003), A
        JR      NZ, irq_done

        LD      A, (0xF002)
        LD      (0xF003), A

        LD      A, (0xC008)
        CP      3
        JR      C, fade_finished
        sub     2
        LD      (0xC008), A
        LD      (0xF004), A
        CALL    apply_master_vol
        JR      irq_done

fade_finished:
        XOR     A
        LD      (0xF002), A
        LD      (0xF005), A
        LD      (0xF040), A
        LD      (0xC008), A
        LD      (0xF004), A
        CALL    stop_all_channels
        CALL    update_status

irq_done:
        POP     HL
        POP     DE
        POP     BC
        POP     AF
        EI
        RET

; ------------------------------------------------------------------------------
; Bytecode Sequencer Tick (channels 0..7)
; ------------------------------------------------------------------------------
seq_tick:
        LD      HL, (0xF044)
        DEC     HL
        LD      (0xF044), HL
        LD      A, H
        or      L
        RET     NZ

        LD      A, (0xF041)
        or      0x80
        LD      (0xD003), A
        LD      HL, (0xF042)

seq_loop:
        LD      A, (HL)
        INC     HL
        or      A
        JR      Z, seq_op_stop
        CP      0x01
        JR      Z, seq_op_jump
        CP      0x02
        JR      Z, seq_op_wait8
        CP      0x03
        JR      Z, seq_op_wait16
        CP      0x04
        JR      Z, seq_op_bank_jump
        CP      0x20
        JP      C, seq_op_note
        CP      0x30
        JP      C, seq_op_off
        CP      0x40
        JP      C, seq_op_vol
        CP      0x50
        JP      C, seq_op_pitch
        JP      seq_op_pan

seq_op_stop:
        XOR     A
        LD      (0xF040), A
        CALL    stop_seq_channels
        CALL    update_status
        RET

seq_op_jump:
        LD      E, (HL)
        INC     HL
        LD      D, (HL)
        EX      DE, HL
        JR      seq_loop

seq_op_wait8:
        LD      A, (HL)
        INC     HL
        LD      (0xF042), HL
        LD      L, A
        LD      H, 0
        LD      (0xF044), HL
        RET

seq_op_wait16:
        LD      E, (HL)
        INC     HL
        LD      D, (HL)
        INC     HL
        LD      (0xF042), HL
        EX      DE, HL
        LD      (0xF044), HL
        RET

seq_op_bank_jump:
        LD      A, (HL)
        INC     HL
        LD      (0xF041), A
        or      0x80
        LD      (0xD003), A
        JR      seq_op_jump

seq_op_note:
        and     0x07
        LD      C, A                            ; C = ch 0..7
        LD      A, (HL)                         ; sample_id
        INC     HL
        LD      (0xF047), A
        LD      D, (HL)                         ; pitch_hi
        INC     HL
        LD      E, (HL)                         ; pitch_lo
        INC     HL
        LD      A, (HL)                         ; vol
        INC     HL
        LD      (0xF048), A
        LD      B, (HL)                         ; pan
        INC     HL
        PUSH    HL                              ; save bytecode ptr
        PUSH    DE                              ; save pitch
        PUSH    BC                              ; save pan(B) + ch(C)

        LD      L, C
        LD      H, 0
        LD      DE, 0xF030
        add     HL, DE
        LD      A, (0xF048)
        and     0x7F
        LD      (HL), A

        LD      A, (0xF047)                     ; sample_id (1..255)
        or      A
        JR      Z, seq_note_tie

        LD      L, A
        LD      H, 0
        POP     BC
        CALL    play_sample
        POP     DE
        LD      A, D
        or      E
        JR      Z, seq_note_done
        LD      A, 0x02
        CALL    write_qsound_ch
        JR      seq_note_done

seq_note_tie:
        POP     BC
        POP     DE
        LD      A, D
        or      E
        JR      Z, seq_tie_pan
        PUSH    BC
        LD      A, 0x02
        CALL    write_qsound_ch
        POP     BC
seq_tie_pan:
        LD      D, 0x01
        LD      A, 0x10
        add     A, B
        LD      E, A
        LD      A, 0x80
        add     A, C
        CALL    write_qsound_raw
        CALL    calc_ch_vol
        LD      A, 0x06
        CALL    write_qsound_ch

seq_note_done:
        POP     HL
        JP      seq_loop

; Note: replaced inline below so stack operations stay dead-simple
seq_op_off:
        and     0x07
        LD      C, A
        PUSH    HL
        CALL    stop_single_channel
        POP     HL
        JP      seq_loop

seq_op_vol:
        and     0x07
        LD      C, A
        LD      A, (HL)
        INC     HL
        PUSH    HL
        and     0x7F
        LD      L, C
        LD      H, 0
        LD      DE, 0xF030
        add     HL, DE
        LD      (HL), A
        LD      A, C
        add     A, A
        add     A, 0x10
        LD      L, A
        LD      H, 0xF0
        LD      A, (HL)
        INC     HL
        or      (HL)
        JR      Z, seq_vol_done
        CALL    calc_ch_vol
        LD      A, 0x06
        CALL    write_qsound_ch
seq_vol_done:
        POP     HL
        JP      seq_loop

seq_op_pitch:
        and     0x07
        LD      C, A
        LD      D, (HL)
        INC     HL
        LD      E, (HL)
        INC     HL
        PUSH    HL
        LD      A, 0x02
        CALL    write_qsound_ch
        POP     HL
        JP      seq_loop

seq_op_pan:
        and     0x07
        LD      C, A
        LD      B, (HL)
        INC     HL
        PUSH    HL
        LD      D, 0x01
        LD      A, 0x10
        add     A, B
        LD      E, A
        LD      A, 0x80
        add     A, C
        CALL    write_qsound_raw
        POP     HL
        JP      seq_loop

; ------------------------------------------------------------------------------
; Boot and Main Command Loop
; ------------------------------------------------------------------------------
boot_init:
        LD      A, 2
        LD      (0xF000), A                     ; Next SFX channel = 2 (0..1 reserved for BGM)
        XOR     A
        LD      (0xF001), A                     ; Paused = 0
        LD      (0xF002), A                     ; Fade = off
        LD      (0xF003), A
        LD      (0xF005), A                     ; Streaming BGM flag = 0 (off)
        LD      (0xF00A), A
        LD      (0xF00B), A                     ; Active BGM channel = 0
        LD      (0xF00C), A
        LD      (0xF00D), A                     ; Streaming BGM ID = 0
        LD      (0xF00E), A
        LD      (0xF040), A                     ; Sequencer off
        LD      (0xF041), A
        LD      (0xF046), A
        LD      (0xC005), A
        LD      (0xC006), A
        LD      (0xC007), A
        LD      (0xC009), A
        LD      (0xC00A), A

        LD      A, 0x7F
        LD      (0xC008), A                     ; Default master volume = 0x7F
        LD      (0xF004), A

        LD      HL, 0xF030
        LD      B, 16
init_rel_vol:
        LD      (HL), 0x7F
        INC     HL
        DJNZ    init_rel_vol

        LD      A, 0x80
        LD      (0xD003), A                     ; Release QSound DSP reset (bit 7 = 1), bank 0

        ; Initialize DL-1425 STATE_NORMAL2 wet and dry filter tables (dry = 0 delay)
        LD      DE, 0x0F73
        LD      A, 0xDA
        CALL    write_qsound_raw
        LD      DE, 0x0F73
        LD      A, 0xDB
        CALL    write_qsound_raw
        LD      DE, 0x0FA4
        LD      A, 0xDC
        CALL    write_qsound_raw
        LD      DE, 0x0FA4
        LD      A, 0xDD
        CALL    write_qsound_raw
        LD      DE, 0x0000
        LD      A, 0xE4
        CALL    write_qsound_raw
        LD      DE, 0x3FFF
        LD      A, 0xE5
        CALL    write_qsound_raw
        LD      DE, 0x0000
        LD      A, 0xE6
        CALL    write_qsound_raw
        LD      DE, 0x3FFF
        LD      A, 0xE7
        CALL    write_qsound_raw
        LD      DE, 0x0001
        LD      A, 0xDE
        CALL    write_qsound_raw
        LD      DE, 0x0000
        LD      A, 0xDF
        CALL    write_qsound_raw
        LD      DE, 0x0000
        LD      A, 0xE0
        CALL    write_qsound_raw
        LD      DE, 0x0000
        LD      A, 0xE1
        CALL    write_qsound_raw
        LD      DE, 0x0001
        LD      A, 0xE2
        CALL    write_qsound_raw
        LD      DE, 0x055A
        LD      A, 0xD9
        CALL    write_qsound_raw
        LD      DE, 0x0000
        LD      A, 0x93
        CALL    write_qsound_raw

        CALL    stop_all_channels
        CALL    update_status

        XOR     A
        LD      (0xC000), A                     ; Signal Z80 ready to 68000
        EI

main_loop:
        ; Check for live master volume changes from 68000 (0xC008)
        LD      A, (0xC008)
        and     0x7F
        LD      B, A
        LD      A, (0xF004)
        CP      B
        JR      Z, check_cmd
        LD      A, B
        LD      (0xF004), A
        CALL    apply_master_vol

check_cmd:
        LD      A, (0xC000)
        or      A
        JR      Z, main_loop

        DI
        LD      A, (0xC002)
        CP      0xFF
        JP      Z, handle_sys_cmd
        CP      0x04
        JP      NC, cmd_done                    ; Valid cmd_hi: 0x00..0x01=SFX, 0x02..0x03=BGM
        LD      B, A

        and     0x01                            ; Reject id == 0 (allow id == 256 -> hi bit 1, lo 0)
        LD      C, A
        LD      A, (0xC003)
        or      C
        JP      Z, cmd_done

        LD      A, B
        and     0x02
        JP      NZ, trigger_bgm

trigger_sfx:
        ; Restore full master volume if a previous fade-out reduced (0xC008) to 0
        LD      A, (0xC008)
        or      A
        JR      NZ, sfx_vol_ok
        LD      A, 0x7F
        LD      (0xC008), A
        LD      (0xF004), A
sfx_vol_ok:
        LD      A, (0xF000)
        ; Reserve ch 0..7 when sequencer active (0xF040 != 0)
        LD      B, A
        LD      A, (0xF040)
        or      A
        LD      A, B
        JR      Z, sfx_pick_ok
        CP      8
        JR      NC, sfx_pick_ok
        LD      A, 8
sfx_pick_ok:
        LD      C, A
        LD      (0xC00A), A
        INC     A
        CP      16
        JR      C, save_next_sfx
        LD      A, (0xF040)
        or      A
        LD      A, 2
        JR      Z, save_next_sfx
        LD      A, 8
save_next_sfx:
        LD      (0xF000), A

        ; Store per-SFX relative volume (0 or >=0x7F -> 0x7F) into 0xF030 + C
        LD      A, (0xC005)
        and     0x7F
        JR      NZ, sfx_store_rel
        LD      A, 0x7F
sfx_store_rel:
        LD      L, C
        LD      H, 0
        LD      DE, 0xF030
        add     HL, DE
        LD      (HL), A

        LD      A, (0xC004)
        LD      B, A
        LD      A, (0xC002)
        and     0x01
        LD      H, A
        LD      A, (0xC003)
        LD      L, A
        PUSH    BC
        CALL    play_sample
        POP     BC

        ; Apply pitch override from 0xC006..0xC007 if non-zero
        LD      A, (0xC006)
        LD      D, A
        LD      A, (0xC007)
        LD      E, A
        or      D
        JR      Z, sfx_done
        LD      A, 0x02
        CALL    write_qsound_ch
sfx_done:
        JP      cmd_done

trigger_bgm:
        ; If sequencer was running, stop it and free channels 0..7
        LD      A, (0xF040)
        or      A
        JR      Z, bgm_no_seq
        XOR     A
        LD      (0xF040), A
        CALL    stop_seq_channels
bgm_no_seq:
        XOR     A
        LD      (0xF002), A
        LD      (0xF005), A
        LD      (0xF00A), A
        LD      (0xF00B), A
        CALL    stop_bgm_channels
        LD      A, 0x7F
        LD      (0xF030), A
        LD      (0xF031), A
        LD      A, (0xC008)
        or      A
        JR      NZ, bgm_vol_ok
        LD      A, 0x7F
        LD      (0xC008), A
        LD      (0xF004), A
bgm_vol_ok:
        LD      C, 0
        LD      B, 0x10
        LD      A, (0xC002)
        and     0x01
        LD      H, A
        LD      A, (0xC003)
        LD      L, A
        PUSH    HL
        CALL    play_sample
        POP     HL

        ; Check if lastTicks (+13..+14 in sample table) != 0 -> enable streaming
        PUSH    HL
        add     HL, HL
        add     HL, HL
        add     HL, HL
        add     HL, HL
        LD      DE, 0x200A
        add     HL, DE
        LD      B, (HL)                         ; B = chunkCount (+10)
        INC     HL
        INC     HL
        INC     HL                              ; HL = +13 (lastTicks)
        LD      D, (HL)
        INC     HL
        LD      E, (HL)
        POP     HL
        LD      A, D
        or      E
        JP      Z, cmd_done

        LD      (0xF00D), HL
        LD      A, 1
        LD      (0xF005), A
        XOR     A
        LD      (0xF006), A
        LD      A, B
        LD      (0xF007), A
        CP      2
        JR      C, bgm_one_chunk_ticks
        LD      DE, 0x02A4
bgm_one_chunk_ticks:
        EX      DE, HL
        LD      (0xF008), HL
        JP      cmd_done

handle_sys_cmd:
        LD      A, (0xC003)
        CP      0x00                            ; 0xFF00 = StopAll
        JR      Z, do_stop_all
        CP      0x01                            ; 0xFF01 = FadeOut
        JR      Z, do_fade_out
        CP      0x02                            ; 0xFF02 = Pause
        JR      Z, do_pause
        CP      0x03                            ; 0xFF03 = Resume
        JP      Z, do_resume
        CP      0x04                            ; 0xFF04 = StopBgm
        JP      Z, do_stop_bgm
        CP      0x05                            ; 0xFF05 = StopChannel
        JP      Z, do_stop_ch
        CP      0x06                            ; 0xFF06 = SetChannelVol
        JP      Z, do_set_ch_vol
        CP      0x07                            ; 0xFF07 = SetChannelPitch
        JP      Z, do_set_ch_pitch
        CP      0x08                            ; 0xFF08 = PlaySeq
        JP      Z, do_play_seq
        CP      0x09                            ; 0xFF09 = StopSeq
        JP      Z, do_stop_seq
        JP      cmd_done

do_stop_all:
        XOR     A
        LD      (0xF002), A
        LD      (0xF005), A
        LD      (0xF040), A
        LD      A, 0x7F
        LD      (0xC008), A
        LD      (0xF004), A
        CALL    stop_all_channels
        JP      cmd_done

do_fade_out:
        LD      A, (0xC004)
        or      A
        JR      NZ, start_fade
        LD      A, 4
start_fade:
        LD      (0xF002), A
        LD      (0xF003), A
        JP      cmd_done

do_pause:
        LD      A, 1
        LD      (0xF001), A
        CALL    mute_all_hw
        JP      cmd_done

do_resume:
        XOR     A
        LD      (0xF001), A
        CALL    apply_master_vol
        JP      cmd_done

do_stop_bgm:
        XOR     A
        LD      (0xF005), A
        CALL    stop_bgm_channels
        JP      cmd_done

do_stop_ch:
        LD      A, (0xC004)
        and     0x0F
        LD      C, A
        LD      A, (0xF005)
        or      A
        JR      Z, do_stop_ch_go
        LD      A, (0xF00B)
        CP      C
        JR      NZ, do_stop_ch_go
        XOR     A
        LD      (0xF005), A
do_stop_ch_go:
        CALL    stop_single_channel
        JP      cmd_done

do_set_ch_vol:
        LD      A, (0xC004)
        and     0x0F
        LD      C, A
        LD      A, (0xC005)
        and     0x7F
        LD      L, C
        LD      H, 0
        LD      DE, 0xF030
        add     HL, DE
        LD      (HL), A

        LD      A, (0xF001)
        or      A
        JP      NZ, cmd_done
        LD      A, C
        add     A, A
        add     A, 0x10
        LD      L, A
        LD      H, 0xF0
        LD      A, (HL)
        INC     HL
        or      (HL)
        JP      Z, cmd_done
        CALL    calc_ch_vol
        LD      A, 0x06
        CALL    write_qsound_ch
        JP      cmd_done

do_set_ch_pitch:
        LD      A, (0xC004)
        and     0x0F
        LD      C, A
        LD      A, (0xC006)
        LD      D, A
        LD      A, (0xC007)
        LD      E, A
        LD      A, 0x02
        CALL    write_qsound_ch
        JP      cmd_done

do_play_seq:
        XOR     A
        LD      (0xF002), A
        LD      (0xF005), A
        LD      (0xF040), A
        CALL    stop_seq_channels

        LD      A, (0xC008)
        or      A
        JR      NZ, pseq_vol_ok
        LD      A, 0x7F
        LD      (0xC008), A
        LD      (0xF004), A
pseq_vol_ok:
        LD      A, (0xC004)
        and     0x3F
        LD      (0xF046), A
        LD      L, A
        LD      H, 0
        add     HL, HL
        add     HL, HL
        LD      DE, 0x1800
        add     HL, DE
        LD      B, (HL)                         ; bank
        INC     HL
        LD      E, (HL)                         ; addrLo
        INC     HL
        LD      D, (HL)                         ; addrHi
        LD      A, D
        or      E
        JP      Z, cmd_done                     ; empty slot

        LD      A, B
        LD      (0xF041), A
        or      0x80
        LD      (0xD003), A
        EX      DE, HL
        LD      (0xF042), HL
        LD      HL, 1
        LD      (0xF044), HL
        LD      A, 1
        LD      (0xF040), A
        JP      cmd_done

do_stop_seq:
        XOR     A
        LD      (0xF040), A
        CALL    stop_seq_channels

cmd_done:
        CALL    update_status
        XOR     A
        LD      (0xC005), A
        LD      (0xC006), A
        LD      (0xC007), A
        LD      (0xC000), A
        EI
        JP      main_loop

; ==============================================================================
; update_status: writes 0xC009 (bit0=PCM BGM, bit1=paused, bit2=fading, bit3=SEQ)
; ==============================================================================
update_status:
        LD      B, 0
        LD      A, (0xF040)
        or      A
        JR      Z, st_chk_bgm
        LD      B, 0x08
        JR      st_chk_pause
st_chk_bgm:
        LD      A, (0xF005)
        or      A
        JR      NZ, st_bgm_on
        LD      A, (0xF010)
        LD      C, A
        LD      A, (0xF011)
        or      C
        JR      Z, st_chk_pause
st_bgm_on:
        LD      A, B
        or      0x01
        LD      B, A
st_chk_pause:
        LD      A, (0xF001)
        or      A
        JR      Z, st_chk_fade
        LD      A, B
        or      0x02
        LD      B, A
st_chk_fade:
        LD      A, (0xF002)
        or      A
        JR      Z, st_write
        LD      A, B
        or      0x04
        LD      B, A
st_write:
        LD      A, B
        LD      (0xC009), A
        RET

; ==============================================================================
; stop_seq_channels: silences channels 0..7
; ==============================================================================
stop_seq_channels:
        LD      C, 0
ssc_loop:
        CALL    stop_single_channel
        INC     C
        LD      A, C
        CP      8
        JR      C, ssc_loop
        RET

; ==============================================================================
; play_sample: HL = sample ID (1..511), B = pan (0..0x20), C = channel (0..15)
; ==============================================================================
play_sample:
        add     HL, HL
        add     HL, HL
        add     HL, HL
        add     HL, HL
        LD      DE, 0x2000
        add     HL, DE

        PUSH    BC

        ; Reg 0x01: Start Address (+0, +1)
        LD      D, (HL)
        INC     HL
        LD      E, (HL)
        INC     HL
        LD      A, 0x01
        CALL    write_qsound_ch

        ; Reg 0x05: End Address (+2, +3)
        LD      D, (HL)
        INC     HL
        LD      E, (HL)
        INC     HL
        LD      A, 0x05
        CALL    write_qsound_ch

        ; Reg 0x04: Loop Length (+4, +5)
        LD      D, (HL)
        INC     HL
        LD      E, (HL)
        INC     HL
        LD      A, 0x04
        CALL    write_qsound_ch

        ; Reg 0x02: Pitch / Step (+6, +7)
        LD      D, (HL)
        INC     HL
        LD      E, (HL)
        INC     HL
        LD      A, 0x02
        CALL    write_qsound_ch

        ; Reg 0x00 on ((C + 15) & 0x0F): Bank (+8, +9)
        LD      D, (HL)
        INC     HL
        LD      E, (HL)
        POP     BC
        PUSH    BC
        LD      A, C
        add     A, 15
        and     0x0F
        LD      C, A
        LD      A, 0x00
        CALL    write_qsound_ch
        POP     BC
        PUSH    BC

        ; Reg 0x03: Phase / Key-on offset = 0x0000
        LD      DE, 0x0000
        LD      A, 0x03
        CALL    write_qsound_ch

        POP     BC

        ; Reg 0x80 + C: Pan = 0x0110 + B
        LD      D, 0x01
        LD      A, 0x10
        add     A, B
        LD      E, A
        LD      A, 0x80
        add     A, C
        CALL    write_qsound_raw

        ; Mark channel active (base volume = 0x0FE0) in work RAM (0xF010 + C * 2)
        LD      A, C
        add     A, A
        add     A, 0x10
        LD      L, A
        LD      H, 0xF0
        LD      A, 0x0F
        LD      (HL), A
        INC     HL
        LD      A, 0xE0
        LD      (HL), A

        ; If paused, keep hardware muted
        LD      A, (0xF001)
        or      A
        RET     NZ

        CALL    calc_ch_vol
        LD      A, 0x06
        CALL    write_qsound_ch
        RET

; ==============================================================================
; calc_ch_vol: returns scaled volume [0x0000..0x0FE0] in DE for channel C
; ==============================================================================
calc_ch_vol:
        PUSH    BC
        LD      A, C
        and     0x0F
        LD      L, A
        LD      H, 0
        LD      DE, 0xF030
        add     HL, DE
        LD      A, (HL)
        and     0x7F
        CP      0x7F
        JR      NZ, ccv_scale

        LD      A, (0xC008)
        and     0x7F
        JR      ccv_shift5

ccv_scale:
        or      A
        JR      Z, ccv_shift5
        LD      B, A
        LD      A, (0xC008)
        and     0x7F
        LD      E, A
        LD      D, 0
        LD      A, B
        RLA
        LD      HL, 0
        LD      B, 7
ccv_mul_loop:
        add     HL, HL
        RLA
        JR      NC, ccv_mul_next
        add     HL, DE
ccv_mul_next:
        DJNZ    ccv_mul_loop
        add     HL, HL
        LD      A, H

ccv_shift5:
        LD      L, A
        LD      H, 0
        add     HL, HL
        add     HL, HL
        add     HL, HL
        add     HL, HL
        add     HL, HL
        EX      DE, HL
        POP     BC
        RET

; ==============================================================================
; apply_master_vol: updates hardware volume on all active channels (unless paused)
; ==============================================================================
apply_master_vol:
        LD      A, (0xF001)
        or      A
        RET     NZ

        LD      C, 0
vol_loop:
        LD      A, C
        add     A, A
        add     A, 0x10
        LD      L, A
        LD      H, 0xF0
        LD      A, (HL)
        INC     HL
        or      (HL)
        JR      Z, vol_next

        CALL    calc_ch_vol
        LD      A, 0x06
        CALL    write_qsound_ch
vol_next:
        INC     C
        LD      A, C
        CP      16
        JR      C, vol_loop
        RET

; ==============================================================================
; stop_single_channel: silences channel C and clears its active flag
; ==============================================================================
stop_single_channel:
        LD      A, C
        add     A, A
        add     A, 0x10
        LD      L, A
        LD      H, 0xF0
        XOR     A
        LD      (HL), A
        INC     HL
        LD      (HL), A

        LD      DE, 0x0000
        LD      A, 0x06
        CALL    write_qsound_ch
        RET

; ==============================================================================
; stop_bgm_channels: silences both PCM BGM ping-pong channels (0 and 1)
; ==============================================================================
stop_bgm_channels:
        LD      C, 0
        CALL    stop_single_channel
        LD      C, 1
        CALL    stop_single_channel
        RET

; ==============================================================================
; stop_all_channels: silences all 16 QSound channels
; ==============================================================================
stop_all_channels:
        LD      C, 0
stop_loop:
        CALL    stop_single_channel
        INC     C
        LD      A, C
        CP      16
        JR      C, stop_loop
        RET

; ==============================================================================
; mute_all_hw: silences hardware volume without clearing active flags
; ==============================================================================
mute_all_hw:
        LD      C, 0
mute_loop:
        LD      DE, 0x0000
        LD      A, 0x06
        CALL    write_qsound_ch
        INC     C
        LD      A, C
        CP      16
        JR      C, mute_loop
        RET

; ==============================================================================
; write_qsound_ch / write_qsound_raw
; ==============================================================================
write_qsound_ch:
        PUSH    AF
        LD      A, C
        add     A, A
        add     A, A
        add     A, A
        LD      B, A
        POP     AF
        or      B

write_qsound_raw:
        PUSH    AF
        CALL    wait_qsound_ready
        LD      A, D
        LD      (0xD000), A
        LD      A, E
        LD      (0xD001), A
        POP     AF
        LD      (0xD002), A
        RET

wait_qsound_ready:
        LD      A, (0xD007)
        and     0x80
        JR      Z, wait_qsound_ready
        RET
