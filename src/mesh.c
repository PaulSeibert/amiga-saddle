#include "mesh.h"

static short isin(int a) { return sintab[a & 1023]; }
static short icos(int a) { return sintab[(a + 256) & 1023]; }

/* 32/16 -> 16 divide. On the 68000 a 32-bit divide (__divsi3) costs ~570 cycles, divs.w ~160. */
static inline short div_q(long n, short d)
{
#ifdef __mc68000__
    __asm__("divs %2,%0" : "=d"(n) : "0"(n), "dmi"(d));
    return (short)n;
#else
    return (short)(n / d);
#endif
}

/* z = A*(x*x - y*y); x8, y8 and the result are Q3 world units: z8 = (x8*x8 - y8*y8)*A/8. Peaks at the
 * middles of the left/right edges, dips at the middles of the top/bottom edges, zero on the diagonals. */
long surface_z(long x8, long y8, int kmil)
{
    return ((x8 * x8 - y8 * y8) * kmil) / 8000L;
}

void mesh_setup(Mesh *m, int n, int tilt, int d, int kmil, int w, int h)
{
    int i, j, ext;
    if (n < 2) n = 2;
    if (n > MAXGRID) n = MAXGRID;
    m->n = n;
    m->nv = (n + 1) * (n + 1);
    m->tilt = tilt & 1023;
    m->d = d;
    m->kmil = kmil;
    m->cx = w / 2;
    m->cy = h / 2;
    for (i = 0; i <= n; i++) {
        m->xs[i] = (s16)(-H_WORLD * 8 + (2L * H_WORLD * 8 * i) / n);
        m->ys[i] = m->xs[i];
    }
    for (j = 0; j <= n; j++)
        for (i = 0; i <= n; i++)
            m->zz[j * (n + 1) + i] = (s16)surface_z(m->xs[i], m->ys[j], kmil);
    /* vertical half-extent of the view in world units: corner distance * sin(tilt) + z extent * cos(tilt) */
    ext = (int)(((long)(H_WORLD * 141 / 100) * isin(m->tilt) +
                 (long)(H_WORLD * kmil * H_WORLD / 1000) * icos(m->tilt)) >> 10);
    if (ext < 20) ext = 20;
    m->pixq8 = (int)(((long)h * SIZE_PCT * 256 / 200) / ext);

    /* Auto-fit: perspective magnifies the near corner, so measure the real projected height over a
     * full turn and scale until the tallest view is SIZE_PCT% of the drawing height. */
    {
        int yaw, v, range = 1;
        for (yaw = 0; yaw < 1024; yaw += 64) {
            int ymin = 32000, ymax = -32000;
            mesh_project(m, yaw);
            for (v = 0; v < m->nv; v++) {
                if (!m->ok[v]) continue;
                if (m->sy[v] < ymin) ymin = m->sy[v];
                if (m->sy[v] > ymax) ymax = m->sy[v];
            }
            if (ymax - ymin > range) range = ymax - ymin;
        }
        m->pixq8 = (int)((long)m->pixq8 * ((long)h * SIZE_PCT / 100) / range);
    }
}

void mesh_project(Mesh *m, int yaw)
{
    long Ax[MAXGRID + 1], Ay[MAXGRID + 1], Az[MAXGRID + 1], Bx[MAXGRID + 1], By[MAXGRID + 1], Bz[MAXGRID + 1];
    short cyw = icos(yaw), syw = isin(yaw), cxt = icos(m->tilt), sxt = (short)-isin(m->tilt);
    short M00 = cyw, M02 = syw;
    short M10 = (short)(((long)sxt * syw) >> 10), M11 = cxt, M12 = (short)(-(((long)sxt * cyw) >> 10));
    short M20 = (short)(-(((long)cxt * syw) >> 10)), M21 = sxt, M22 = (short)(((long)cxt * cyw) >> 10);
    int n = m->n, i, j, w1 = n + 1;
    long kbase = (long)m->pixq8 * m->d * 64;
    long d8 = 8L * m->d;

    for (i = 0; i <= n; i++) {
        Ax[i] = (long)M00 * m->xs[i];
        Ay[i] = (long)M10 * m->xs[i];
        Az[i] = (long)M20 * m->xs[i];
    }
    /* world axes: x = grid x, vertical (screen up) = surface height z, depth = grid y (a turntable spin) */
    for (j = 0; j <= n; j++) {
        Bx[j] = (long)M02 * m->ys[j];
        By[j] = (long)M12 * m->ys[j];
        Bz[j] = (long)M22 * m->ys[j];
    }
    for (j = 0; j <= n; j++)
        for (i = 0; i <= n; i++) {
            int v = j * w1 + i;
            short z = m->zz[v];
            short X = (short)((Ax[i] + Bx[j]) >> 10);
            short Y = (short)((Ay[i] + By[j] + (long)z * M11) >> 10);
            short Z = (short)((Az[i] + Bz[j] + (long)z * M21) >> 10);
            long den = Z + d8;
            if (den < 400) {
                m->ok[v] = 0;
                continue;
            }
            {
                short k2 = div_q(kbase, (short)den);
                m->sx[v] = (short)(m->cx + (((long)X * k2) >> 14));
                m->sy[v] = (short)(m->cy - (((long)Y * k2) >> 14));
                m->ok[v] = 1;
            }
        }
}

int mesh_edge_count(const Mesh *m)
{
    return 2 * m->n * (m->n + 1);
}

int mesh_draw(const Mesh *m, u8 *plane, int bpr, int w, int h)
{
    int n = m->n, i, j, w1 = n + 1, segs = 0;
    for (j = 0; j <= n; j++)
        for (i = 0; i <= n; i++) {
            int v = j * w1 + i;
            if (!m->ok[v])
                continue;
            if (i < n && m->ok[v + 1]) {
                line_draw(plane, bpr, w, h, m->sx[v], m->sy[v], m->sx[v + 1], m->sy[v + 1]);
                segs++;
            }
            if (j < n && m->ok[v + w1]) {
                line_draw(plane, bpr, w, h, m->sx[v], m->sy[v], m->sx[v + w1], m->sy[v + w1]);
                segs++;
            }
        }
    return segs;
}

unsigned long fnv_bytes(const u8 *p, long n, unsigned long h)
{
    while (n-- > 0) {
        h ^= *p++;
        h = (h * 16777619UL) & 0xFFFFFFFFUL;
    }
    return h;
}

void line_draw(u8 *plane, int bpr, int w, int h, int x0, int y0, int x1, int y1)
{
    int dx = x1 - x0, dy = y1 - y0, sxs = 1, sys = 1, err, e2, inside;
    if (dx < 0) { dx = -dx; sxs = -1; }
    if (dy < 0) { dy = -dy; sys = -1; }
    inside = x0 >= 0 && x0 < w && x1 >= 0 && x1 < w && y0 >= 0 && y0 < h && y1 >= 0 && y1 < h;
    err = dx - dy;
    if (inside) {
        /* fast path: no clipping, and no multiply per pixel (a 32-bit multiply is ~400 cycles on a 68000):
         * a byte pointer and a bit mask step along the line. Same pixels as the checked path below. */
        u8 *p = plane + (long)y0 * bpr + (x0 >> 3);
        unsigned mask = 0x80u >> (x0 & 7);
        long rowstep = sys > 0 ? bpr : -(long)bpr;
        for (;;) {
            *p |= (u8)mask;
            if (x0 == x1 && y0 == y1)
                break;
            e2 = 2 * err;
            if (e2 > -dy) {
                err -= dy; x0 += sxs;
                if (sxs > 0) { mask >>= 1; if (!mask) { mask = 0x80u; p++; } }
                else         { mask <<= 1; if (mask > 0x80u) { mask = 1u; p--; } }
            }
            if (e2 < dx) { err += dx; y0 += sys; p += rowstep; }
        }
        return;
    }
    for (;;) {
        if (x0 >= 0 && x0 < w && y0 >= 0 && y0 < h)
            plane[(long)y0 * bpr + (x0 >> 3)] |= (u8)(0x80 >> (x0 & 7));
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sxs; }
        if (e2 < dx) { err += dx; y0 += sys; }
    }
}
