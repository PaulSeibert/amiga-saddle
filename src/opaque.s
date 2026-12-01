; opaque.s - opaque mode (hidden lines removed) in 68000 assembly: the same picture as mesh_opaque_c in opaque.c, bit for bit
; (tests/run_asm_test.sh compares them under vamos, `saddle BENCH` checksums the frames on the Amiga).
;
;   void opq_run(OpqCtx *c)        OpqCtx in src/fast.h; the offsets below must match
;
; The edge list (m->olist) is words: a pair (byte offset of vertex a, of b) per edge, -2 ends a strip, -1 ends the list.
; Every edge is walked from a to b by the same Bresenham as line_draw (a CPU pixel loop, one of eight, by octant); a pixel is
; visible iff y <= T[x] or y >= B[x] (the hull of the nearer strips, per screen column); a visible pixel is set in the plane and
; widens Tn[x], Bn[x]; at the end of a strip T := Tn, B := Bn. The four hull arrays are one block of s16, OQ_STRIDE bytes apart.
;
; The step logic, derived from line_draw (err = dx - dy, x steps when 2err > -dy, y steps when 2err < dx):
;   x is the long axis (dx >= dy):  E = 2err - dx, starts dx - 2dy; y steps iff E < 0; E += 2dx - 2dy then, else E -= 2dy; x steps every time
;   y is the long axis (dy > dx):   F = 2err + dy, starts 2dx - dy; x steps iff F > 0; F += 2dx - 2dy then, else F += 2dx; y steps every time
; tests/test_mesh.c checks these two forms against line_draw exhaustively; tests/asm_test.c checks the assembly on single edges.

CX_SX   equ     0
CX_SY   equ     4
CX_LIST equ     8
CX_ROW  equ     12
CX_HZ   equ     16
CX_BPR  equ     20
CX_W    equ     24

OQ_STRIDE equ   672                     ; bytes per hull array: (OQ_MAXW + 16) * 2 (mesh.h: OQ_STRIDE)
OQ_B    equ     OQ_STRIDE
OQ_TN   equ     2*OQ_STRIDE
OQ_BN   equ     3*OQ_STRIDE

LW      equ     2                       ; locals on the stack: word (low half of a long) at 2 = width, at 6 = bytes per row
LBPR    equ     6

        section .text,code
        xdef    _opq_run

; one pixel: d0 = y, d6 = mask, a2 = plane byte, a3 = &T[x]. Visible iff y <= T or y >= B.
PIX     macro
        cmp.w   (a3),d0
        ble.s   .v\@
        cmp.w   OQ_B(a3),d0
        blt.s   .h\@
.v\@:   or.b    d6,(a2)
        cmp.w   OQ_TN(a3),d0
        bge.s   .t\@
        move.w  d0,OQ_TN(a3)
.t\@:   cmp.w   OQ_BN(a3),d0
        ble.s   .h\@
        move.w  d0,OQ_BN(a3)
.h\@:
        endm

; x is the long axis. d2 = dx, d3 = dy (both >= 0), d0 = y.
; \1 rotate the mask (ror.b right / rol.b left), \2 step a pointer (addq.l / subq.l), \3 step y (addq.w / subq.w), \4 row step (adda.w / suba.w)
XMAJ    macro
        move.w  d2,d5                   ; pixels - 1
        move.w  d3,d4
        add.w   d4,d4
        neg.w   d4                      ; -2dy
        move.w  d2,d3
        add.w   d3,d3
        add.w   d4,d3                   ; 2dx - 2dy
        move.w  d2,d1
        add.w   d4,d1                   ; E = dx - 2dy
        move.w  LBPR(sp),d2
        PIX
        bra.s   .t\@
.l\@:   tst.w   d1
        bpl.s   .n\@
        \3      #1,d0
        \4      d2,a2
        add.w   d3,d1
        bra.s   .s\@
.n\@:   add.w   d4,d1
.s\@:   \1      #1,d6
        bcc.s   .c\@
        \2      #1,a2
.c\@:   \2      #2,a3
        PIX
.t\@:   dbra    d5,.l\@
        bra     .next
        endm

; y is the long axis. d2 = dx, d3 = dy (> dx), d0 = y.
YMAJ    macro
        move.w  d3,d5                   ; pixels - 1
        move.w  d2,d4
        add.w   d4,d4                   ; 2dx
        move.w  d4,d1
        sub.w   d3,d1                   ; F = 2dx - dy
        add.w   d3,d3
        neg.w   d3
        add.w   d4,d3                   ; 2dx - 2dy
        move.w  LBPR(sp),d2
        PIX
        bra.s   .t\@
.l\@:   \3      #1,d0
        \4      d2,a2
        tst.w   d1
        ble.s   .n\@
        add.w   d3,d1
        \1      #1,d6
        bcc.s   .c\@
        \2      #1,a2
.c\@:   \2      #2,a3
        bra.s   .p\@
.n\@:   add.w   d4,d1
.p\@:   PIX
.t\@:   dbra    d5,.l\@
        bra     .next
        endm

; the setup of one edge up to the direction: d6 = offset a, d7 = offset b; leaves d0 = y0, d2 = dx, d3 = dy (signed),
; a2 = plane byte of (x0,y0), d6 = mask, a3 = &T[x0]
_opq_run:
        movem.l d2-d7/a2-a6,-(sp)       ; 44 bytes, the argument is at 48
        move.l  48(sp),a0
        move.l  CX_BPR(a0),-(sp)
        move.l  CX_W(a0),-(sp)
        move.l  CX_SX(a0),a1
        move.l  CX_SY(a0),a5
        move.l  CX_LIST(a0),a6
        move.l  CX_HZ(a0),a4
        move.l  CX_ROW(a0),a0
        ; empty hull: T = Tn = 32767, B = Bn = -1
        move.l  #$7FFF7FFF,d0
        moveq   #-1,d1
        move.l  a4,a2
        lea     OQ_TN(a4),a3
        move.w  #OQ_STRIDE/4-1,d7
.ini:   move.l  d0,(a2)+
        move.l  d0,(a3)+
        dbra    d7,.ini
        lea     OQ_B(a4),a2
        lea     OQ_BN(a4),a3
        move.w  #OQ_STRIDE/4-1,d7
.inj:   move.l  d1,(a2)+
        move.l  d1,(a3)+
        dbra    d7,.inj

.next:  move.w  (a6)+,d6
        bmi     .mark
        move.w  (a6)+,d7
        move.w  0(a1,d6.w),d0           ; x0
        move.w  0(a5,d6.w),d1           ; y0
        move.w  0(a1,d7.w),d2           ; x1
        move.w  0(a5,d7.w),d3           ; y1
        move.w  d1,d4
        add.w   d4,d4
        add.w   d4,d4
        move.l  0(a0,d4.w),a2           ; row y0
        move.w  d0,d4
        lsr.w   #3,d4
        adda.w  d4,a2                   ; the byte holding x0
        move.w  d0,d4
        and.w   #7,d4
        moveq   #-128,d6
        lsr.b   d4,d6                   ; mask
        move.w  d0,d4
        add.w   d4,d4
        lea     0(a4,d4.w),a3           ; &T[x0]
        sub.w   d0,d2                   ; dx
        sub.w   d1,d3                   ; dy
        move.w  d1,d0                   ; y
        tst.w   d2
        bmi     .xn
        tst.w   d3
        bmi     .pn
        cmp.w   d2,d3                   ; (+,+): right, down
        bgt     .ypp
        XMAJ    ror.b,addq.l,addq.w,adda.w
.ypp:   YMAJ    ror.b,addq.l,addq.w,adda.w
.pn:    neg.w   d3                      ; (+,-): right, up
        cmp.w   d2,d3
        bgt     .ypn
        XMAJ    ror.b,addq.l,subq.w,suba.w
.ypn:   YMAJ    ror.b,addq.l,subq.w,suba.w
.xn:    neg.w   d2
        tst.w   d3
        bmi     .nn
        cmp.w   d2,d3                   ; (-,+): left, down
        bgt     .ynp
        XMAJ    rol.b,subq.l,addq.w,adda.w
.ynp:   YMAJ    rol.b,subq.l,addq.w,adda.w
.nn:    neg.w   d3                      ; (-,-): left, up
        cmp.w   d2,d3
        bgt     .ynn
        XMAJ    rol.b,subq.l,subq.w,suba.w
.ynn:   YMAJ    rol.b,subq.l,subq.w,suba.w

.mark:  addq.w  #1,d6                   ; -1 + 1 = 0: the end of the list; -2: the end of a strip
        beq     .done
        moveq   #0,d7
        move.w  LW(sp),d7
        add.w   #13,d7
        divu    #14,d7                  ; groups of 14 columns (the arrays have 16 columns of padding)
        subq.w  #1,d7
        lea     OQ_TN(a4),a2            ; T := Tn
        move.l  a4,a3
        move.w  d7,-(sp)
.cp1:   movem.l (a2)+,d0-d6
        movem.l d0-d6,(a3)
        lea     28(a3),a3
        dbra    d7,.cp1
        move.w  (sp),d7
        lea     OQ_BN(a4),a2            ; B := Bn
        lea     OQ_B(a4),a3
.cp2:   movem.l (a2)+,d0-d6
        movem.l d0-d6,(a3)
        lea     28(a3),a3
        dbra    d7,.cp2
        addq.l  #2,sp
        bra     .next

.done:  addq.l  #8,sp
        movem.l (sp)+,d2-d7/a2-a6
        rts
