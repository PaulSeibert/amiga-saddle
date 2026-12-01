/* Saddle: opaque mode (hidden lines removed), the C reference. Pure C (no Amiga headers); src/opaque.s must equal it bit for bit.
 * The definition is in docs/SPEC.md, milestone 3: strips of edges near to far, a per-column hull [T,B], a pixel is visible iff
 * y <= T[x] or y >= B[x] of the hull as it was at the start of its strip. */
#include "mesh.h"

static short isin(int a) { return sintab[a & 1023]; }
static short icos(int a) { return sintab[(a + 256) & 1023]; }

int mesh_orient(const Mesh *m, int yaw)
{
    short cyw = icos(yaw), syw = isin(yaw), cxt = icos(m->tilt);
    long m20 = -(((long)cxt * syw) >> 10), m22 = ((long)cxt * cyw) >> 10, a20 = m20 < 0 ? -m20 : m20, a22 = m22 < 0 ? -m22 : m22;
    int byi = a22 >= a20 ? 0 : 1;                       /* strips along the axis most aligned with the view direction */
    long g = byi ? m20 : m22;                           /* depth grows with the index when g > 0: the low index is near */
    return byi | (g > 0 ? 0 : 2);
}

void mesh_build_olist(Mesh *m, int orient)
{
    int n = m->n, w1 = n + 1, r, k, byi = orient & 1, desc = (orient >> 1) & 1;
    s16 *p = m->olist;
    for (r = 0; r <= n; r++) {
        int cur = desc ? n - r : r, prev = desc ? n - r + 1 : r - 1;
        if (r > 0) {                                    /* depth edges: from the previous row to this one, low index first */
            int lo = cur < prev ? cur : prev;
            for (k = 0; k <= n; k++) {
                int a = byi ? k * w1 + lo : lo * w1 + k, b = byi ? a + 1 : a + w1;
                *p++ = (s16)(2 * a); *p++ = (s16)(2 * b);
            }
        }
        for (k = 0; k < n; k++) {                       /* lateral edges of the row */
            int a = byi ? k * w1 + cur : cur * w1 + k, b = byi ? a + w1 : a + 1;
            *p++ = (s16)(2 * a); *p++ = (s16)(2 * b);
        }
        *p++ = -2;                                      /* end of the strip: the hull takes in what the strip drew */
    }
    *p = -1;
    m->oorient = orient;
}

int mesh_prepare_opaque(Mesh *m, int yaw)
{
    int o = mesh_orient(m, yaw);
    if (m->oorient != o) mesh_build_olist(m, o);
    return o;
}

/* The reference. Pixel walk = line_draw's (so an edge's pixels are its see-through pixels); per pixel: visible iff y <= T[x] or
 * y >= B[x] (the hull as it was at the start of the strip); visible pixels are set and widen Tn/Bn; a strip's end copies them back. */
int mesh_opaque_c(Mesh *m, u8 *plane, int bpr, int w, int h)
{
    s16 *T = m->hz, *B = T + OQ_COLS, *Tn = B + OQ_COLS, *Bn = Tn + OQ_COLS;
    const s16 *p = m->olist;
    int x, edges = 0;
    if (w > OQ_MAXW) w = OQ_MAXW;
    for (x = 0; x < OQ_MAXW; x++) { T[x] = Tn[x] = 32767; B[x] = Bn[x] = -1; }
    for (;;) {
        int a, b, x0, y0, x1, y1, dx, dy, sxs = 1, sys = 1, err, e2;
        if (*p == -1) break;
        if (*p == -2) {
            for (x = 0; x < w; x++) { T[x] = Tn[x]; B[x] = Bn[x]; }
            p++;
            continue;
        }
        a = p[0] >> 1; b = p[1] >> 1; p += 2;
        if (!m->ok[a] || !m->ok[b]) continue;
        edges++;
        x0 = m->sx[a]; y0 = m->sy[a]; x1 = m->sx[b]; y1 = m->sy[b];
        dx = x1 - x0; dy = y1 - y0;
        if (dx < 0) { dx = -dx; sxs = -1; }
        if (dy < 0) { dy = -dy; sys = -1; }
        err = dx - dy;
        for (;;) {
            if (x0 >= 0 && x0 < w && y0 >= 0 && y0 < h && (y0 <= T[x0] || y0 >= B[x0])) {
                plane[(long)y0 * bpr + (x0 >> 3)] |= (u8)(0x80 >> (x0 & 7));
                if (y0 < Tn[x0]) Tn[x0] = (s16)y0;
                if (y0 > Bn[x0]) Bn[x0] = (s16)y0;
            }
            if (x0 == x1 && y0 == y1)
                break;
            e2 = 2 * err;
            if (e2 > -dy) { err -= dy; x0 += sxs; }
            if (e2 < dx) { err += dx; y0 += sys; }
        }
    }
    return edges;
}

int mesh_draw_opaque_c(Mesh *m, int yaw, u8 *plane, int bpr, int w, int h)
{
    mesh_prepare_opaque(m, yaw);
    return mesh_opaque_c(m, plane, bpr, w, h);
}
