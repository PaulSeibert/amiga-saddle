/* Saddle: the 68000 fast path - blitter lines (src/blitline.s) and what they need. Amiga (and vamos) builds only. */
#ifndef FAST_H
#define FAST_H
#include "mesh.h"

#define BL_MAXW 320
#define BL_MAXH 256

/* Argument block of blitline.s (the field offsets are equates there). */
typedef struct {
    volatile u8 *custom;           /*  0 chip registers (0xDFF000; tests point it at a RAM block) */
    const s16 *sx, *sy;            /*  4,  8 vertices */
    const s16 *edges;              /* 12 pairs of byte offsets into sx/sy, ends with -1 */
    const long *rowaddr;           /* 16 y -> address of row y */
    const unsigned short *xcon;    /* 20 x -> BLTCON0 (start bit, USEA|USEC|USED, minterm A or C) */
    const unsigned short *xoff;    /* 24 x -> byte offset of the word holding pixel x */
    long bpr;                      /* 28 */
} BlitCtx;

typedef struct {
    BlitCtx c;
    long rowaddr[BL_MAXH];
    unsigned short xcon[BL_MAXW], xoff[BL_MAXW];
} BlitDev;

void blit_setup(BlitCtx *c);
void blit_line(BlitCtx *c, int x0, int y0, int x1, int y1);
void blit_edges(BlitCtx *c);
void blit_wait(BlitCtx *c);

/* Tables for a bitmap (plane, bytes per row, drawing size <= BL_MAXW x BL_MAXH). custom = 0xDFF000 on the real machine. */
void blit_init(BlitDev *d, u8 *plane, int bpr, int w, int h, volatile u8 *custom);
/* mesh_draw with the blitter: every edge whose vertices are inside the bitmap, in one assembly loop; with a vertex outside or
 * behind the camera the edge goes through the exact clipped C line. The caller owns the blitter (OwnBlitter) and
 * the bitmap is complete when this returns. Returns the number of segments drawn. */
int  mesh_draw_blit(const Mesh *m, BlitDev *d, u8 *plane, int bpr, int w, int h);

#endif
