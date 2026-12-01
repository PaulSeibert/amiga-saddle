#include "mesh.h"

static short isin(int a) { return sintab[a & 1023]; }
static short icos(int a) { return sintab[(a + 256) & 1023]; }

/* 32/16 -> 16 divide. On the 68000 a 32-bit divide (__divsi3) costs ~570 cycles, divs.w ~160. */
static short div_q(long n, short d)
{
#if defined(__GNUC__) && defined(__mc68000__)   /* vbcc / SAS/C: the plain divide below (this is only the C reference path) */
    __asm__("divs %2,%0" : "=d"(n) : "0"(n), "dmi"(d));
    return (short)n;
#else
    return (short)(n / d);
#endif
}

/* z = A*(x*x - y*y); x8, y8 and the result are Q3 world units: z8 = (x8*x8 - y8*y8)*A/8. Peaks at the
 * middles of the left/right edges, dips at the middles of the top/bottom edges, zero on the diagonals. */
int mesh_surface = 0;
const char *const surface_name[NSURF] = {
    "HYPERBOLIC PARABOLOID", "CROSSED DOUBLE SADDLE", "PEAK AND RIPPLE       ", "INVERTED RIMMED BOWL ", "DRAPED OVER AN X      "
};

static long isqrt_l(long v);   /* defined below */

long surface_z(long x8, long y8, int kmil)
{
    long amp = (long)kmil * 80;                    /* Q3 height scale: +-60 world units at kmil 6 */
    switch (mesh_surface) {
    case 1:                                         /* sin(pi x) sin(pi y): four lobes, saddles crossing at 90 degrees */
        return (long)isin((int)(x8 * 512 / 800)) * isin((int)(y8 * 512 / 800)) / 1024 * amp / 1024;
    case 2: {                                       /* cos(1.5 pi r) fading outwards: peak, valley ring, rim */
        long r8 = isqrt_l(x8 * x8 + y8 * y8);
        long c = icos((int)(r8 * 768 / 800));
        return c * amp / 1024 * (1600 - r8) / 1600;
    }
    case 3:                                         /* the rimmed bowl upside down: central dome, corners drooping */
        return ((long)icos((int)(x8 * 512 / 800)) + icos((int)(y8 * 512 / 800))) * amp / 2048;
    case 4: {                                       /* tablecloth over an X: flat on the diagonals, sagging between the arms */
        long t = (x8 * x8 - y8 * y8) * 1024 / 640000L;      /* Q10, 0 on the diagonals, +-1 at the edge middles */
        long t2 = t * t / 1024;
        return amp * (1024 - 2 * t2) / 1024;
    }
    default:
        return ((x8 * x8 - y8 * y8) * kmil) / 8000L;
    }
}

/* The Amiga build sets USE_ASM_PROJECT: mesh_project is project.s then, mesh_project_c stays the reference. */
#ifdef USE_ASM_PROJECT
extern void mesh_project_run(ProjArgs *a);          /* project.s */
#endif

/* Everything the 68000 code reads that does not change from frame to frame: z*cos/sin(tilt) per vertex, the edge list. */
static void mesh_prepare_static(Mesh *m)
{
    int n = m->n, w1 = n + 1, i, j, k = 0;
    short cxt = icos(m->tilt), sxt = (short)-isin(m->tilt);
    for (j = 0; j <= n; j++)
        for (i = 0; i <= n; i++) {
            int v = j * w1 + i;
            m->zc[2 * v]     = (long)((unsigned long)((long)m->zz[v] * cxt) << 6);
            m->zc[2 * v + 1] = (long)((unsigned long)((long)m->zz[v] * sxt) << 6);
            if (i < n) { m->edges[k++] = (s16)(2 * v); m->edges[k++] = (s16)(2 * (v + 1)); }
            if (j < n) { m->edges[k++] = (s16)(2 * v); m->edges[k++] = (s16)(2 * (v + w1)); }
        }
    m->edges[k] = -1;
    m->nedges = k / 2;
    m->zb = 0;
}

static long isqrt_l(long v)
{
    long r = 0, bit = 1L << 30;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}

/* The perspective divide as a table (kbase/den for every possible depth), when it can be proven that no vertex gets behind the
 * camera and the 16-bit quotient cannot overflow. The rows of the rotation are unit vectors, so |Z| <= the distance of the
 * farthest corner from the centre (plus 3% for the rounded trig values). */
static void mesh_prepare_table(Mesh *m)
{
    int n = m->n, i, v, zb, z;
    long kbase = (long)m->pixq8 * m->d * 64, d8 = 8L * m->d, xm = 0, ym = 0, zm = 0, r;
    for (i = 0; i <= n; i++) {
        long a = m->xs[i] < 0 ? -m->xs[i] : m->xs[i], b = m->ys[i] < 0 ? -m->ys[i] : m->ys[i];
        if (a > xm) xm = a;
        if (b > ym) ym = b;
    }
    for (v = 0; v < m->nv; v++) {
        long a = m->zz[v] < 0 ? -m->zz[v] : m->zz[v];
        if (a > zm) zm = a;
    }
    m->xmax = (int)(xm > ym ? xm : ym);
    m->zmax = (int)zm;
    r = isqrt_l(xm * xm + ym * ym + zm * zm);
    zb = (int)(r + r / 32 + 8);
    m->zb = 0;
    if (2 * zb + 1 > KTAB_MAX || d8 - zb < 400 || kbase / (d8 - zb) > 32767)
        return;
    for (z = -zb; z <= zb; z++)
        m->ktab[z + zb] = div_q(kbase, (short)(z + d8));
    for (v = 0; v < m->nv; v++)
        m->ok[v] = 1;
    m->zb = zb;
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
    m->w = w;
    m->h = h;
    m->oorient = -1;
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
    mesh_prepare_static(m);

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
    mesh_prepare_table(m);
}

void mesh_project_c(Mesh *m, int yaw)
{
    long Ax[MAXGRID + 1], Ay[MAXGRID + 1], Az[MAXGRID + 1], Bx[MAXGRID + 1], By[MAXGRID + 1], Bz[MAXGRID + 1];
    short cyw = icos(yaw), syw = isin(yaw), cxt = icos(m->tilt), sxt = (short)-isin(m->tilt);
    short M00 = cyw, M02 = syw;
    short M10 = (short)(((long)sxt * syw) >> 10), M11 = cxt, M12 = (short)(-(((long)sxt * cyw) >> 10));
    short M20 = (short)(-(((long)cxt * syw) >> 10)), M21 = sxt, M22 = (short)(((long)cxt * cyw) >> 10);
    int n = m->n, i, j, w1 = n + 1;
    long kbase = (long)m->pixq8 * m->d * 64;
    long d8 = 8L * m->d;

    m->outside = 0;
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
                m->outside = 1;
                continue;
            }
            {
                short k2 = div_q(kbase, (short)den);
                m->sx[v] = (short)(m->cx + (((long)X * k2) >> 14));
                m->sy[v] = (short)(m->cy - (((long)Y * k2) >> 14));
                m->ok[v] = 1;
                if (m->sx[v] < 0 || m->sx[v] >= m->w || m->sy[v] < 0 || m->sy[v] >= m->h)
                    m->outside = 1;
            }
        }
}

#ifdef USE_ASM_PROJECT
/* The same arithmetic as mesh_project_c, in project.s. Offsets of sy/ok from sx are equates there. */
_Static_assert(sizeof(s16) * MAXV == 3362, "project.s: SYD");
void mesh_project_asm(Mesh *m, int yaw)
{
    ProjArgs *a = &m->pa;
    short cyw = icos(yaw), syw = isin(yaw), cxt = icos(m->tilt), sxt = (short)-isin(m->tilt);
    a->xs = m->xs; a->ys = m->ys;
    a->arec = m->arec; a->brec = m->brec;
    a->zc = m->zc;
    a->sx = m->sx; a->sy = m->sy; a->ok = m->ok;
    a->ktab = m->zb ? m->ktab + m->zb : 0;
    a->n = m->n; a->cx = m->cx; a->cy = m->cy; a->w = m->w; a->h = m->h;
    a->kbase = (long)m->pixq8 * m->d * 64;
    a->d8 = 8L * m->d;
    a->m00 = cyw;
    a->m02 = syw;
    a->m10 = (short)(((long)sxt * syw) >> 10);
    a->m12 = (short)(-(((long)sxt * cyw) >> 10));
    a->m20 = (short)(-(((long)cxt * syw) >> 10));
    a->m22 = (short)(((long)cxt * cyw) >> 10);
    /* Can any vertex leave the window this frame? Box bounds from this frame's matrix (16x16 multiplies), with the
     * largest scale the table gives for the nearest possible depth. If not, the loop skips the window test. */
    a->nocheck = 0;
    if (m->zb) {
        short xm = (short)m->xmax, zm = (short)m->zmax;
        short am00 = cyw < 0 ? -cyw : cyw, am02 = syw < 0 ? -syw : syw, acx = cxt < 0 ? -cxt : cxt, asx = sxt < 0 ? -sxt : sxt;
        short am10 = (short)(a->m10 < 0 ? -a->m10 : a->m10), am12 = (short)(a->m12 < 0 ? -a->m12 : a->m12);
        short am20 = (short)(a->m20 < 0 ? -a->m20 : a->m20), am22 = (short)(a->m22 < 0 ? -a->m22 : a->m22);
        short xb = (short)((((long)(short)(am00 + am02) * xm) >> 10) + 2);
        short yb = (short)((((long)(short)(am10 + am12) * xm + (long)acx * zm) >> 10) + 2);
        short zb2 = (short)((((long)(short)(am20 + am22) * xm + (long)asx * zm) >> 10) + 2);
        short k2max, qx, qy, mx, my;
        if (zb2 > m->zb) zb2 = (short)m->zb;
        k2max = m->ktab[m->zb - zb2];                   /* the smallest depth: the largest scale */
        qx = (short)((((long)xb * k2max) >> 14) + 2);
        qy = (short)((((long)yb * k2max) >> 14) + 2);
        mx = (short)(m->cx < m->w - 1 - m->cx ? m->cx : m->w - 1 - m->cx);
        my = (short)(m->cy < m->h - 1 - m->cy ? m->cy : m->h - 1 - m->cy);
        a->nocheck = (qx < mx && qy < my) ? 1 : 0;
    }
    mesh_project_run(a);
    m->outside = (int)a->outside;
}
#endif

int mesh_force_c_project = 0;

void mesh_project(Mesh *m, int yaw)
{
#ifdef USE_ASM_PROJECT
    if (mesh_force_c_project) mesh_project_c(m, yaw);
    else mesh_project_asm(m, yaw);
#else
    mesh_project_c(m, yaw);
#endif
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

/* Blitter line registers. s = the short and l = the long axis (in pixels); the blitter's error term is kept in BLTAPTL
 * scaled by two: it steps along the short axis while the term is >= 0 and adds 4s - 4l then, else 4s.
 * The C Bresenham above steps on error > 0 (strict), so the initial term is 4s - 2l - 2: tie = no step. */
void line_params(int x0, int y0, int x1, int y1, BlitParams *p)
{
    int dx = x1 - x0, dy = y1 - y0, l, s, code, apt;
    int left = dx < 0, up = dy < 0;
    if (left) dx = -dx;
    if (up) dy = -dy;
    if (dx >= dy) { l = dx; s = dy; code = 16 | (left ? 4 : 0) | (up ? 8 : 0); }      /* x is the long axis: SUD */
    else          { l = dy; s = dx; code = (left ? 8 : 0) | (up ? 4 : 0); }          /* y is the long axis */
#ifndef BLT_TIE_FIX
#define BLT_TIE_FIX 1
#endif
    apt = 4 * s - 2 * l - 2 * BLT_TIE_FIX;
    p->con0 = (unsigned short)(((x0 & 15) << 12) | 0x0BFA);
    p->con1 = (unsigned short)(code | 1 | (apt < 0 ? 0x40 : 0));
    p->aptl = (unsigned short)apt;
    p->bmod = (unsigned short)(4 * s);
    p->amod = (unsigned short)(4 * s - 4 * l);
    p->size = (unsigned short)(((l + 1) << 6) | 2);
}
