; nr2_disp.asm - the DNR dispatcher: the routine that switches between
; Yaesu's DNR and the spectral filter.
;
; Part of the FTDX10 Spectral DNR project.
; Copyright (C) 2026 the FTDX10 Spectral DNR project contributors.
; SPDX-License-Identifier: GPL-3.0-or-later
;
; One patched word in the stock DSP firmware calls this routine in place
; of Yaesu's DNR entry. The dispatcher decides per call whether the
; spectral filter runs, then tail-branches either to our gate or to the
; Yaesu DNR entry. It is linked FIRST on the link line. The build links
; twice: pass A fixes addresses, then GATE_ADDR and CTL_ADDR below are
; rewritten from the pass-A map, this file is re-assembled, and pass B
; must produce identical sizes and addresses (the build asserts that).
;
; Entry contract of this routine:
;   B3  - return address. Must not be written.
;   A4  - pointer to the float buffer the filter processes. Must not be
;         written.
;   A11 - the current radio mode halfword; read here and passed to the
;         gate as its mode argument.
;   B15 - stack pointer (SP). Must not be written.
;   B14 - data page register (DP). Must not be written.
; There is no stack frame: nothing is saved, so nothing is restored.
;
; Assembler behaviour this file depends on (TMS320C6740, asm6x):
;   - condition registers are legal ONLY as {A0,A1,A2,B0,B1,B2}; the
;     predicates here use A0/A2;
;   - no MVKD mnemonic: 32-bit addresses need MVK.S1/MVKH.S1 pairs;
;   - NOP max count is 9;
;   - CMP immediates: the U forms take small positive immediates
;     (CMPGTU 16 is legal), and CMPLTU reg,imm folds to CMPGTU imm,reg;
;   - C6000 has NO interlock for branch-register writes AND no load
;     interlock at all. The NOP floors below (between the D loads and
;     their first consumers, and a 13-slot floor after the last B0
;     writer) are what makes this dispatcher correct on real hardware.
;     They must stay deliberate; do not "clean them up".
;
; Register plan (scratch only; NEVER A4,B3,B12,B13,B14,B15; B4/A6 are
; written only as gate arguments at the end):
;   A5 = level (single read)      A3 = ctl cell pointer
;   A6 = level-cell pointer, then mode flag, then mode argument
;   A8 = DNR TYPE cell (the value of the DNR TYPE menu item)
;   A0 = GO predicate   A1 = last level   A2 = flags   A7 = seen flag
;   B0 = branch target  B1 = constant 1
;
; Control cells (nr2_ctl, defined in nr2_gate.c, placed in .const; the
; zero-initialised state written by the boot loader is the boot state, so
; armed = 0 and NR2 is OFF at boot):
;   CTL+0  armed: the dispatcher sets 1 (monotonic) when a call shows
;              level 0, or a level CHANGE against CTL+8 with CTL+12 seen.
;              Until armed, every call takes the Yaesu DNR path.
;   CTL+4  gap:  set 1 on every Yaesu-path call; the gate clears it and
;              re-primes its state (dry ring, port state cleared, ramp
;              restarting from 0).
;   CTL+8  last: level of the most recent call (written every call; inert
;              while armed because armed never clears).
;   CTL+12 seen: 1 once any call recorded a level; suppresses arming on
;              the FIRST observation of a nonzero level (the level that
;              was already set when the radio booted is not "a change
;              since boot").
;
; Routing policy: the spectral filter runs only when ALL of:
;   - armed == 1;
;   - level in 1..15;
;   - mode is 0 or 1 (the SSB mode pair - the only modes this filter is
;     for; every other mode value, including boot residue, takes the
;     Yaesu path);
;   - DNR TYPE cell == 1 (SPECTRAL);
; A DNR TYPE flip is a non-GO call in between, i.e. exactly the gap the
; gate re-primes from - a filter change behaves like a level change.
;
; Gate call ABI (TI C6740 calling convention on this compiler):
;   arg0 A4 = buffer, arg1 B4 = level (read ONCE), arg2 A6 = mode.

; Layout constants (the build script rewrites both after link pass A):
GATE_ADDR .equ    0xDEADBEEF
CTL_ADDR  .equ    0xDEADBEE0

LVL_CELL  .equ    0x118265DE      ; DNR level cell (DSP halfword)
STOCK_DNR .equ    0x1180A7CC      ; Yaesu's DNR entry (default branch target)

        .text
        .global _nr2_disp
_nr2_disp:
        MVK.S2      (STOCK_DNR & 0xFFFF) - 0x10000,B0
                                        ; low half as a signed literal:
                                        ; avoids the MVK zero-sign
                                        ; ambiguity, same bit pattern
        MVKH.S2     (STOCK_DNR & 0xFFFF0000),B0 ; default target: Yaesu's
                                        ; DNR entry
        MVK.S1      (LVL_CELL & 0xFFFF),A6
        MVKH.S1     (LVL_CELL & 0xFFFF0000),A6  ; A6 = level cell pointer
        MVK.S1      (CTL_ADDR & 0xFFFF),A3
        MVKH.S1     (CTL_ADDR & 0xFFFF0000),A3  ; A3 = control cell pointer
        LDHU.D1     *+A6[0],A5          ; A5 = DNR level (halfword)
        LDHU.D1     *+A6[20],A8         ; A8 = DNR TYPE cell (level cell +
                                        ;   20 halfwords: the saved DNR
                                        ;   TYPE item; its first consumer
                                        ;   is 20+ slots below, see the
                                        ;   no-interlock note above)
        LDW.D1      *+A3[0],A2          ; armed cell (0/1)
        LDW.D1      *+A3[2],A1          ; last recorded level
        LDW.D1      *+A3[3],A7          ; seen flag (0/1)
        MVK.S2      1,B1                ; constant 1 for the cell stores
        NOP         2                   ; D-load spacing floor
        CMPEQ.L1    1,A2,A2             ; armed == 1
        CMPGTU.L1   16,A5,A0            ; A0 = (16 >u level) = level <= 15
                                        ;   (U form is also the safe choice
                                        ;   for stale-RAM levels > 15)
        AND.L1      A0,A2,A0
        CMPLT.L1    0,A5,A2             ; A2 = (0 <s level) = level >= 1
        AND.L1      A0,A2,A0
        CMPEQ.L1    0,A11,A2            ; mode == 0 (SSB pair member)
        CMPEQ.L1    1,A11,A6            ; mode == 1 (A6 free: pointer done)
        OR.L1       A2,A6,A2
        AND.L1      A0,A2,A0            ; A0 = GO (level, mode, armed all ok)
        CMPEQ.L1    1,A8,A2             ; DNR TYPE == SPECTRAL (A8 load was
                                        ;   issued 20+ slots up - spacing
                                        ;   kept deliberately)
        AND.L1      A0,A2,A0            ; A0 = GO, final
        CMPEQ.L1    A1,A5,A2            ; level vs last recorded: equal?
        XOR.L1      A2,-1,A2            ; invert -> "changed" ({-1,0}; the
                                        ;   assembler folds this to NOT.L1)
        AND.L1      A2,A7,A2            ; ... and one was ever recorded
        CMPEQ.L1    0,A5,A6             ; level == 0 (arms unconditionally)
        OR.L1       A2,A6,A2            ; A2 = arm-now flag
        STW.D1      A5,*+A3[2]          ; last = level (every call; inert
                                        ;   while armed - armed never clears)
        STW.D1      B1,*+A3[3]          ; seen = 1 (idempotent)
        [!A0]       STW.D1 B1,*+A3[1]   ; gap = 1 on every Yaesu-path call
        [A2]        STW.D1 B1,*+A3[0]   ; armed = 1 (arming, monotonic)
        [A0]        MVK.S2  (GATE_ADDR & 0xFFFF) - 0x10000,B0
        [A0]        MVKH.S2 (GATE_ADDR & 0xFFFF0000),B0
        MV.L2       A5,B4               ; gate arg1 = level (single read)
        MV.L1       A11,A6              ; gate arg2 = mode
        NOP         9                   ; 13-slot floor after the last B0
        NOP         4                   ;   writer (branch regs are NOT
        B           .S2 B0              ;   interlocked by HW or assembler);
        NOP         5                   ;   tail branch, B3/A4/B15 as entered
        .end
