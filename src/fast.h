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

/* Argument block of opaque.s (the field offsets are equates there). */
typedef struct {
    const s16 *sx, *sy;            /*  0,  4 vertices */
    const s16 *list;               /*  8 edge list: pairs of byte offsets, -2 ends a strip, -1 the list */
    const long *rowaddr;           /* 12 y -> address of row y */
    s16 *hz;                       /* 16 the four hull arrays (Mesh.hz) */
    long bpr;                      /* 20 */
    long w;                        /* 24 columns in use */
} OpqCtx;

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
void opq_run(OpqCtx *c);
/* Opaque mode in assembly (src/opaque.s): the same pixels as mesh_draw_opaque_c. Frames with a vertex outside the area or behind the
 * camera go through the C reference. The blitter must be idle (nothing is drawn with it). Returns the edges walked. */
int  mesh_draw_opaque_fast(Mesh *m, int yaw, BlitDev *d, u8 *plane, int bpr, int w, int h);
int  mesh_draw_blit(const Mesh *m, BlitDev *d, u8 *plane, int bpr, int w, int h);

#endif
