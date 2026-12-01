#include "fast.h"

void blit_init(BlitDev *d, u8 *plane, int bpr, int w, int h, volatile u8 *custom)
{
    int x, y;
    if (w > BL_MAXW) w = BL_MAXW;
    if (h > BL_MAXH) h = BL_MAXH;
    d->c.custom = custom;
    d->c.rowaddr = d->rowaddr;
    d->c.xcon = d->xcon;
    d->c.xoff = d->xoff;
    d->c.bpr = bpr;
    for (y = 0; y < h; y++)
        d->rowaddr[y] = (long)plane + (long)y * bpr;
    for (x = 0; x < w; x++) {
        d->xcon[x] = (unsigned short)(((x & 15) << 12) | 0x0BFA);
        d->xoff[x] = (unsigned short)((x >> 3) & ~1);
    }
}

int mesh_draw_blit(const Mesh *m, BlitDev *d, u8 *plane, int bpr, int w, int h)
{
    BlitCtx *c = &d->c;
    int k, segs = 0;
    c->sx = m->sx;
    c->sy = m->sy;
    c->edges = m->edges;
    if (!m->outside) {                                  /* every vertex is in front of the camera and inside the bitmap */
        blit_edges(c);
        return m->nedges;
    }
    blit_setup(c);
    for (k = 0; k < m->nedges; k++) {
        int a = m->edges[2 * k] >> 1, b = m->edges[2 * k + 1] >> 1;
        int x0, y0, x1, y1;
        if (!m->ok[a] || !m->ok[b])
            continue;
        x0 = m->sx[a]; y0 = m->sy[a]; x1 = m->sx[b]; y1 = m->sy[b];
        if (x0 >= 0 && x0 < w && x1 >= 0 && x1 < w && y0 >= 0 && y0 < h && y1 >= 0 && y1 < h)
            blit_line(c, x0, y0, x1, y1);
        else {
            blit_wait(c);                               /* the CPU draws into the plane the blitter writes */
            line_draw(plane, bpr, w, h, x0, y0, x1, y1);
        }
        segs++;
    }
    blit_wait(c);
    return segs;
}

int mesh_draw_opaque_fast(Mesh *m, int yaw, BlitDev *d, u8 *plane, int bpr, int w, int h)
{
    OpqCtx c;
    mesh_prepare_opaque(m, yaw);
    if (m->outside || w > OQ_MAXW)
        return mesh_opaque_c(m, plane, bpr, w, h);
    c.sx = m->sx; c.sy = m->sy; c.list = m->olist; c.rowaddr = d->rowaddr; c.hz = m->hz; c.bpr = bpr; c.w = w;
    opq_run(&c);
    return m->nedges;
}
