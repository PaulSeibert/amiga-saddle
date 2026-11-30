; project.s - mesh_project in 68000 assembly: the same arithmetic as mesh_project_c in mesh.c, so sx, sy, ok and
; outside are identical (tests/run_asm_test.sh compares them under vamos; `saddle BENCH` checksums the frames).
;
;   void mesh_project_run(ProjArgs *a)         (ProjArgs in src/mesh.h; the offsets below must match)
;
; Per vertex the C code does   X = (Ax[i] + Bx[j]) >> 10          Y = (Ay[i] + By[j] + z*M11) >> 10
;                              Z = (Az[i] + Bz[j] + z*M21) >> 10  den = Z + d8      k = kbase / den  (divs.w)
;                              sx = cx + (X*k >> 14)              sy = cy - (Y*k >> 14)
; Here every long is kept shifted left by 6, so ">> 10" is a SWAP (bits 16..31 of x<<6 = bits 10..25 of x), and the
; ">> 14" of the 16x16 product is (product << 2) then SWAP. z*M11 and z*M21 come precomputed (a->zc). With a->ktab
; the divide is a table lookup indexed by Z (built with the same divs, proven safe by mesh_prepare_table: no vertex can be
; behind the camera, the quotient cannot overflow), otherwise the generic loop does the divs and the den < 400 test.

PA_XS   equ     0
PA_YS   equ     4
PA_AREC equ     8
PA_BREC equ     12
PA_ZC   equ     16
PA_SX   equ     20
PA_SY   equ     24
PA_OK   equ     28
PA_KTAB equ     32
PA_N    equ     36
PA_CX   equ     40
PA_CY   equ     44
PA_W    equ     48
PA_H    equ     52
PA_KBASE equ    56
PA_D8   equ     60
PA_M00  equ     64
PA_M02  equ     68
PA_M10  equ     72
PA_M12  equ     76
PA_M20  equ     80
PA_M22  equ     84
PA_OUT  equ     88
PA_NOCHK equ    92

SYD     equ     3362            ; sy[] - sx[] in bytes: (MAXGRID+1)^2 * 2 (mesh.c asserts it)

; stack locals (the 28 byte frame, below the 11 saved registers)
LW      equ     0
LH      equ     2
LOUT    equ     4
LROWS   equ     6
LKB     equ     8
LPA     equ     12
LBREC   equ     16
LAREC   equ     20
LN      equ     24              ; word: columns - 1 (dbra form)

        section .text,code
        xdef    _mesh_project_run

; ---- one vertex, shared tail: d3 = k, d5/d6 = Bx6/By6, a0 = column record, a1 = zc, a2 = cx, a3 = cy
XY      macro
        move.l  (a0),d0
        add.l   d5,d0
        swap    d0
        muls    d3,d0
        asl.l   #2,d0
        swap    d0
        add.w   a2,d0                   ; sx
        move.l  4(a0),d1
        add.l   d6,d1
        add.l   (a1),d1
        swap    d1
        muls    d3,d1
        asl.l   #2,d1
        swap    d1
        neg.w   d1
        add.w   a3,d1                   ; sy
        move.w  d0,(a5)+
        move.w  d1,SYD-2(a5)
        endm

_mesh_project_run:
        movem.l d2-d7/a2-a6,-(sp)
        lea     -28(sp),sp              ; locals; return address at 72(sp), argument at 76(sp)
        move.l  76(sp),a6
        move.l  a6,LPA(sp)
        move.w  PA_W+2(a6),LW(sp)
        move.w  PA_H+2(a6),LH(sp)
        clr.w   LOUT(sp)
        move.l  PA_KBASE(a6),LKB(sp)
        move.l  PA_AREC(a6),LAREC(sp)
        move.l  PA_BREC(a6),LBREC(sp)
        move.l  PA_N(a6),d7
        move.w  d7,LN(sp)

        ; ---- per-column contributions (x * M00, M10, M20) << 6
        move.l  PA_XS(a6),a0
        move.l  PA_AREC(a6),a1
        move.w  PA_M00+2(a6),d1
        move.w  PA_M10+2(a6),d2
        move.w  PA_M20+2(a6),d3
        move.w  d7,d6
.al:    move.w  (a0)+,d0
        move.w  d1,d4
        muls    d0,d4
        asl.l   #6,d4
        move.l  d4,(a1)+
        move.w  d2,d4
        muls    d0,d4
        asl.l   #6,d4
        move.l  d4,(a1)+
        move.w  d3,d4
        muls    d0,d4
        asl.l   #6,d4
        move.l  d4,(a1)+
        dbra    d6,.al
        ; ---- per-row contributions (y * M02, M12, M22) << 6
        move.l  PA_YS(a6),a0
        move.l  PA_BREC(a6),a1
        move.w  PA_M02+2(a6),d1
        move.w  PA_M12+2(a6),d2
        move.w  PA_M22+2(a6),d3
        move.w  d7,d6
.bl:    move.w  (a0)+,d0
        move.w  d1,d4
        muls    d0,d4
        asl.l   #6,d4
        move.l  d4,(a1)+
        move.w  d2,d4
        muls    d0,d4
        asl.l   #6,d4
        move.l  d4,(a1)+
        move.w  d3,d4
        muls    d0,d4
        asl.l   #6,d4
        move.l  d4,(a1)+
        dbra    d6,.bl

        move.l  PA_ZC(a6),a1
        move.l  PA_SX(a6),a5
        move.l  PA_CX(a6),a2
        move.l  PA_CY(a6),a3
        move.w  d7,LROWS(sp)
        move.l  PA_KTAB(a6),d0
        bne     .tab

        ; ---- generic loop: divs, den < 400 test, ok[] written
        move.l  PA_D8(a6),a4
        move.l  PA_OK(a6),a6
.grow:  move.l  LBREC(sp),a0
        movem.l (a0)+,d5-d7
        move.l  a0,LBREC(sp)
        move.l  LAREC(sp),a0
        move.w  LN(sp),d4
.gcol:  move.l  8(a0),d2
        add.l   d7,d2
        add.l   4(a1),d2
        swap    d2
        add.w   a4,d2                   ; den = Z + d8
        cmp.w   #400,d2
        blt.s   .behind
        move.l  LKB(sp),d3
        divs    d2,d3                   ; low word = the quotient (or kbase's low word on overflow, as the C code's divs)
        XY
        move.b  #1,(a6)+
        cmp.w   LW(sp),d0
        bhs.s   .gout
        cmp.w   LH(sp),d1
        bhs.s   .gout
.gnext: lea     12(a0),a0
        addq.l  #8,a1
        dbra    d4,.gcol
        subq.w  #1,LROWS(sp)
        bpl.s   .grow
        bra     .done
.gout:  move.w  #1,LOUT(sp)
        bra.s   .gnext
.behind: clr.b  (a6)+
        addq.l  #2,a5
        move.w  #1,LOUT(sp)
        bra.s   .gnext

        ; ---- table loop: k = ktab[Z]; every vertex is in front of the camera (ok[] was set when the table was built)
.tab:   move.l  d0,a4
        tst.l   PA_NOCHK(a6)
        bne.s   .nrow
.trow:  move.l  LBREC(sp),a0
        movem.l (a0)+,d5-d7
        move.l  a0,LBREC(sp)
        move.l  LAREC(sp),a0
        move.w  LN(sp),d4
.tcol:  move.l  8(a0),d2
        add.l   d7,d2
        add.l   4(a1),d2
        swap    d2
        add.w   d2,d2                   ; 2*Z
        move.w  (a4,d2.w),d3
        XY
        cmp.w   LW(sp),d0
        bhs.s   .tout
        cmp.w   LH(sp),d1
        bhs.s   .tout
.tnext: lea     12(a0),a0
        addq.l  #8,a1
        dbra    d4,.tcol
        subq.w  #1,LROWS(sp)
        bpl.s   .trow
        bra     .done
.tout:  move.w  #1,LOUT(sp)
        bra.s   .tnext

        ; ---- table loop without the window test: C proved every vertex lands inside (a->nocheck)
.nrow:  move.l  LBREC(sp),a0
        movem.l (a0)+,d5-d7
        move.l  a0,LBREC(sp)
        move.l  LAREC(sp),a0
        move.w  LN(sp),d4
.ncol:  move.l  8(a0),d2
        add.l   d7,d2
        add.l   4(a1),d2
        swap    d2
        add.w   d2,d2
        move.w  (a4,d2.w),d3
        XY
        lea     12(a0),a0
        addq.l  #8,a1
        dbra    d4,.ncol
        subq.w  #1,LROWS(sp)
        bpl.s   .nrow

.done:  moveq   #0,d0
        move.w  LOUT(sp),d0
        move.l  LPA(sp),a0
        move.l  d0,PA_OUT(a0)
        lea     28(sp),sp
        movem.l (sp)+,d2-d7/a2-a6
        rts
