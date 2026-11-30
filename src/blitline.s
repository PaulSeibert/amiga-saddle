; blitline.s - wireframe edges as blitter lines (OCS line mode, one bitplane), pixel-identical to line_draw() in mesh.c.
;
;   void blit_setup(BlitCtx *c)                         wait for the blitter, set masks, texture, modulos (once per frame)
;   void blit_line (BlitCtx *c, int x0,y0,x1,y1)        one line, both ends inside the bitmap
;   void blit_edges(BlitCtx *c)                         every edge of the list c->edges, all vertices inside the bitmap;
;                                                       returns when the blitter has finished the last one
;   void blit_wait (BlitCtx *c)
; BlitCtx (src/fast.h; offsets below): 0 custom chip base, 4 sx[], 8 sy[], 12 edges (pairs of byte offsets, ends with -1),
; 16 row address table (long per y), 20 BLTCON0 per x (start bit and minterm), 24 byte offset of the word holding x, 28 bpr.
;
; The registers per line (mesh.c line_params() is the C twin; tests/run_asm_test.sh compares them):
;   l = long axis, s = short axis (pixels).  BLTCON0 = (x0 & 15) << 12 | $0BFA   (A C D, D = A or C: the C drawer ORs)
;   BLTCON1 = octant | LINE | SIGN        octant: x long: SUD $10 + AUL $04 (left) + SUL $08 (up); y long: SUL $08 (left) + AUL $04 (up)
;   BLTAPTL = 4s - 2l - 2 (the -2: the blitter steps the short axis when the term is >= 0, the C Bresenham when it is > 0)
;   BLTBMOD = 4s   BLTAMOD = 4s - 4l   BLTSIZE = (l+1) << 6 | 2   BLTCPT = BLTDPT = word holding the first pixel
; The CPU computes the next line while the blitter draws the last one: the only wait is just before the registers are written.

CX_CUST equ     0
CX_SX   equ     4
CX_SY   equ     8
CX_EDGES equ    12
CX_ROW  equ     16
CX_XCON equ     20
CX_XOFF equ     24
CX_BPR  equ     28

DMACONR equ     $002
BLTCON0 equ     $040
BLTCON1 equ     $042
BLTAFWM equ     $044
BLTCPT  equ     $048
BLTAPT  equ     $050
BLTDPT  equ     $054
BLTSIZE equ     $058
BLTCMOD equ     $060
BLTBMOD equ     $062
BLTAMOD equ     $064
BLTDMOD equ     $066
BLTBDAT equ     $072
BLTADAT equ     $074

        section .text,code
        xdef    _blit_setup
        xdef    _blit_line
        xdef    _blit_edges
        xdef    _blit_wait

WAITB   macro                           ; a5 = chip registers
        tst.b   DMACONR(a5)             ; (early Agnus: the first read can be early)
.w\@:   btst    #6,DMACONR(a5)          ; BBUSY
        bne.s   .w\@
        endm

WAITN   macro                           ; per line: the CPU spent hundreds of cycles since the last BLTSIZE, no dummy read
.w\@:   btst    #6,DMACONR(a5)
        bne.s   .w\@
        endm

SETUP   macro                           ; a0 = BlitCtx, a5 = chip registers
        WAITB
        moveq   #-1,d0
        move.l  d0,BLTAFWM(a5)          ; first and last word masks
        move.w  #$8000,BLTADAT(a5)      ; the pixel
        move.w  d0,BLTBDAT(a5)          ; solid texture
        move.w  CX_BPR+2(a0),d1
        move.w  d1,BLTCMOD(a5)
        move.w  d1,BLTDMOD(a5)
        endm

; d0 = x0, d1 = y0, d2 = x1, d3 = y1; a2 rows, a3 con0 table, a4 offset table, a5 chip. Trashes d0-d7.
LINE    macro
        move.w  d1,d4
        add.w   d4,d4
        add.w   d4,d4
        move.l  (a2,d4.w),d6            ; address of row y0
        move.w  d0,d4
        add.w   d4,d4
        moveq   #0,d5
        move.w  (a4,d4.w),d5            ; byte offset of the word holding x0
        add.l   d5,d6                   ; BLTCPT = BLTDPT
        move.w  (a3,d4.w),d4            ; BLTCON0
        sub.w   d0,d2                   ; dx
        sub.w   d1,d3                   ; dy
        moveq   #17,d0                  ; octant | LINE if x is the long axis (SUD)
        moveq   #1,d1                   ; ... if y is the long axis
        tst.w   d2
        bpl.s   .xp\@
        neg.w   d2
        addq.w  #4,d0                   ; x long, going left: AUL
        addq.w  #8,d1                   ; y long, going left: SUL
.xp\@:  tst.w   d3
        bpl.s   .yp\@
        neg.w   d3
        addq.w  #8,d0                   ; x long, going up: SUL
        addq.w  #4,d1                   ; y long, going up: AUL
.yp\@:  cmp.w   d2,d3
        ble.s   .xl\@                   ; |dy| <= |dx|: x is the long axis
        exg     d2,d3
        move.w  d1,d0
.xl\@:  add.w   d3,d3
        add.w   d3,d3                   ; 4s = BLTBMOD
        add.w   d2,d2                   ; 2l
        move.w  d3,d1
        sub.w   d2,d1
        subq.w  #2,d1                   ; 4s - 2l - 2 = BLTAPTL
        bpl.s   .sp\@
        or.w    #$40,d0                 ; SIGN
.sp\@:  move.w  d1,d5
        sub.w   d2,d5
        addq.w  #2,d5                   ; 4s - 4l = BLTAMOD
        addq.w  #2,d2
        lsl.w   #5,d2
        addq.w  #2,d2                   ; (l+1) << 6 | 2 = BLTSIZE
        WAITN
        swap    d4
        move.w  d0,d4
        move.l  d4,BLTCON0(a5)          ; BLTCON0, BLTCON1
        move.l  d6,BLTCPT(a5)
        move.l  d6,BLTDPT(a5)
        move.w  d1,BLTAPT+2(a5)
        move.w  d3,BLTBMOD(a5)
        move.w  d5,BLTAMOD(a5)
        move.w  d2,BLTSIZE(a5)          ; starts the blitter
        endm

_blit_setup:
        move.l  a5,-(sp)                ; a2-a6 belong to the caller
        move.l  8(sp),a0
        move.l  CX_CUST(a0),a5
        SETUP
        move.l  (sp)+,a5
        rts

_blit_wait:
        move.l  a5,-(sp)
        move.l  8(sp),a0
        move.l  CX_CUST(a0),a5
        WAITB
        move.l  (sp)+,a5
        rts

_blit_line:
        movem.l d2-d7/a2-a5,-(sp)       ; 40 bytes: return address at 40, the arguments from 44
        move.l  44(sp),a0
        move.l  CX_CUST(a0),a5
        move.l  CX_ROW(a0),a2
        move.l  CX_XCON(a0),a3
        move.l  CX_XOFF(a0),a4
        move.l  48(sp),d0
        move.l  52(sp),d1
        move.l  56(sp),d2
        move.l  60(sp),d3
        LINE
        movem.l (sp)+,d2-d7/a2-a5
        rts

_blit_edges:
        movem.l d2-d7/a2-a6,-(sp)       ; 44 bytes: argument at 48
        move.l  48(sp),a0
        move.l  CX_CUST(a0),a5
        SETUP
        move.l  CX_ROW(a0),a2
        move.l  CX_XCON(a0),a3
        move.l  CX_XOFF(a0),a4
        move.l  CX_EDGES(a0),a6
        move.l  CX_SY(a0),a1
        move.l  CX_SX(a0),a0
.next:  move.w  (a6)+,d6
        bmi     .done
        move.w  (a6)+,d7
        move.w  (a0,d6.w),d0
        move.w  (a1,d6.w),d1
        move.w  (a0,d7.w),d2
        move.w  (a1,d7.w),d3
        LINE
        bra     .next
.done:  WAITB
        movem.l (sp)+,d2-d7/a2-a6
        rts
