/* Amiga-side test of src/project.s (and src/blitline.s), run headless under vamos (tests/run_asm_test.sh).
 *  1. project.s against the C reference (mesh_project_c) for many grids, tilts, camera distances, curvatures, window sizes and yaws:
 *     sx, sy (of the visible vertices), ok and outside must be identical, on the table path and on the generic divs path.
 *  2. (blitline) the registers blit_line() writes against line_params(), and the pixels of the model blitter. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/mesh.h"
#include "../src/fast.h"

static Mesh a, b;
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; if (fails < 30) { printf("FAIL: " __VA_ARGS__); printf("\n"); } } } while (0)

static int scale = 1;
static long cases, frames, tabcases, gencases, vertcmp;

static void cmp_project(int n, int tilt, int d, int kmil, int w, int h, int step)
{
    int yaw, v;
    mesh_setup(&a, n, tilt, d, kmil, w, h);
    memcpy(&b, &a, sizeof a);
    cases++;
    if (a.zb) tabcases++; else gencases++;
    for (yaw = 0; yaw < 1024; yaw += step) {
        mesh_project_c(&b, yaw);
        mesh_project_asm(&a, yaw);
        frames++;
        CHECK(a.outside == b.outside, "outside %d vs %d (n %d tilt %d d %d kmil %d %dx%d yaw %d)", a.outside, b.outside, n, tilt, d, kmil, w, h, yaw);
        for (v = 0; v < a.nv; v++) {
            CHECK(a.ok[v] == b.ok[v], "ok[%d] %d vs %d (n %d tilt %d d %d yaw %d)", v, a.ok[v], b.ok[v], n, tilt, d, yaw);
            if (b.ok[v]) {
                vertcmp++;
                CHECK(a.sx[v] == b.sx[v] && a.sy[v] == b.sy[v], "vertex %d: asm (%d,%d) C (%d,%d) (n %d tilt %d d %d kmil %d %dx%d yaw %d zb %d)",
                      v, a.sx[v], a.sy[v], b.sx[v], b.sy[v], n, tilt, d, kmil, w, h, yaw, a.zb);
            }
        }
    }
}

static void test_project(void)
{
    static const int ns[] = { 6, 10, 18, 26, 40 }, tilts[] = { 0, 40, 85, 120, 200, 1000 }, ds[] = { 150, 200, 250, 350, 600 };
    static const int ks[] = { 1, 6, 30 };
    int i, j, k, l;
    /* the default setup (auto-fit runs the projection) gives the same pixq8 with the assembly and with the C reference */
    {
        int pq;
        mesh_force_c_project = 1;
        mesh_setup(&b, GRID_N, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232);
        pq = b.pixq8;
        mesh_force_c_project = 0;
        mesh_setup(&a, GRID_N, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232);
        CHECK(a.pixq8 == pq, "default pixq8 %d with the assembly, %d with the C reference", a.pixq8, pq);
        printf("info: default pixq8 %d (grid %d)\n", pq, GRID_N);
    }
    CHECK(a.zb > 0, "the default setup should use the perspective table");
    for (i = 0; i < 5; i++)
        for (j = 0; j < 6; j++)
            for (k = 0; k < 5; k++)
                for (l = 0; l < 3; l++)
                    cmp_project(ns[i], tilts[j], ds[k], ks[l], (i + j) & 1 ? 312 : 320, (k + l) & 1 ? 226 : 232, 127);
    cmp_project(GRID_N, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232, 1);               /* every yaw of the default */
    cmp_project(MAXGRID, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232, 1);              /* every yaw of the biggest mesh */
    cmp_project(GRID_N, TILT_DEFAULT, 160, K_MIL, 100, 80, 3);                      /* small window: vertices outside */
    printf("info: project.s vs C: %ld setups (%ld table, %ld generic), %ld frames, %ld visible vertices compared\n",
           cases, tabcases, gencases, frames, vertcmp);
}


/* ---- blitline.s: the registers it would write (the "chip" is a RAM block), and the pixels of the model blitter */
static u8 fake[256] __attribute__((aligned(4)));
static u8 plane[40 * 232], ref[40 * 232], got[40 * 232];
static BlitDev dev;
static unsigned rw(int off) { return (unsigned)((fake[off] << 8) | fake[off + 1]); }
static unsigned long rl(int off) { return ((unsigned long)rw(off) << 16) | rw(off + 2); }

static void model_blit_line(u8 *pl, int bpr, int x0, int y0, const BlitParams *p)
{
    int x = x0, y = y0, k, rows = p->size >> 6;
    short e = (short)p->aptl;
    int sud = (p->con1 >> 4) & 1, sul = (p->con1 >> 3) & 1, aul = (p->con1 >> 2) & 1;
    for (k = 0; k < rows; k++) {
        int sign = e < 0;
        pl[(long)y * bpr + (x >> 3)] |= (u8)(0x80 >> (x & 7));
        if (sud) { x += aul ? -1 : 1; if (!sign) y += sul ? -1 : 1; }
        else     { y += aul ? -1 : 1; if (!sign) x += sul ? -1 : 1; }
        e = (short)(e + (sign ? (short)p->bmod : (short)p->amod));
    }
}

static unsigned long rs = 12345;
static unsigned rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (unsigned)rs; }

static void check_line_regs(int x0, int y0, int x1, int y1)
{
    BlitParams p;
    unsigned long cpt = (unsigned long)plane + (unsigned long)y0 * 40 + ((x0 >> 3) & ~1);
    blit_line(&dev.c, x0, y0, x1, y1);
    line_params(x0, y0, x1, y1, &p);
    CHECK(rw(0x40) == p.con0 && rw(0x42) == p.con1 && rw(0x52) == p.aptl && rw(0x62) == p.bmod && rw(0x64) == p.amod && rw(0x58) == p.size,
          "regs for (%d,%d)-(%d,%d): con0 %04x/%04x con1 %04x/%04x aptl %04x/%04x bmod %04x/%04x amod %04x/%04x size %04x/%04x",
          x0, y0, x1, y1, rw(0x40), p.con0, rw(0x42), p.con1, rw(0x52), p.aptl, rw(0x62), p.bmod, rw(0x64), p.amod, rw(0x58), p.size);
    CHECK(rl(0x48) == cpt && rl(0x54) == cpt, "BLTCPT/BLTDPT %08lx %08lx, want %08lx", rl(0x48), rl(0x54), cpt);
}

static void test_blitline(void)
{
    int t, i, bad = 0;
    blit_init(&dev, plane, 40, 320, 232, fake);
    blit_setup(&dev.c);
    CHECK(rl(0x44) == 0xFFFFFFFFUL && rw(0x74) == 0x8000 && rw(0x72) == 0xFFFF && rw(0x60) == 40 && rw(0x66) == 40, "blit_setup registers");
    for (t = 0; t < 60000 / scale; t++) {                       /* registers: random lines, short lines, every direction */
        int x0 = (int)(rnd() % 320), y0 = (int)(rnd() % 232), x1 = (int)(rnd() % 320), y1 = (int)(rnd() % 232);
        if (t & 1) { x1 = x0 + (int)(rnd() % 41) - 20; y1 = y0 + (int)(rnd() % 41) - 20; x1 = x1 < 0 ? 0 : x1 > 319 ? 319 : x1; y1 = y1 < 0 ? 0 : y1 > 231 ? 231 : y1; }
        check_line_regs(x0, y0, x1, y1);
    }
    check_line_regs(0, 0, 0, 0);                        /* a single pixel */
    check_line_regs(319, 231, 0, 0);
    check_line_regs(0, 231, 319, 0);
    for (t = 0; t < 2500 / scale; t++) {                        /* the pixels the registers would draw, against line_draw */
        int x0 = (int)(rnd() % 320), y0 = (int)(rnd() % 232), x1 = x0 + (int)(rnd() % 121) - 60, y1 = y0 + (int)(rnd() % 121) - 60;
        BlitParams p;
        x1 = x1 < 0 ? 0 : x1 > 319 ? 319 : x1; y1 = y1 < 0 ? 0 : y1 > 231 ? 231 : y1;
        memset(ref, 0, sizeof ref); memset(got, 0, sizeof got);
        line_draw(ref, 40, 320, 232, x0, y0, x1, y1);
        blit_line(&dev.c, x0, y0, x1, y1);
        p.con0 = (unsigned short)rw(0x40); p.con1 = (unsigned short)rw(0x42); p.aptl = (unsigned short)rw(0x52);
        p.bmod = (unsigned short)rw(0x62); p.amod = (unsigned short)rw(0x64); p.size = (unsigned short)rw(0x58);
        model_blit_line(got, 40, x0, y0, &p);
        for (i = 0; i < (int)sizeof ref; i++) if (ref[i] != got[i]) { bad++; break; }
    }
    CHECK(bad == 0, "%d lines whose assembly registers draw different pixels than line_draw", bad);
    /* the edge loop: it ends on the last edge of the list with the right vertices */
    mesh_setup(&a, GRID_N, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232);
    mesh_project(&a, 100);
    CHECK(!a.outside, "the default frame is entirely inside");
    dev.c.sx = a.sx; dev.c.sy = a.sy; dev.c.edges = a.edges;
    memset(fake, 0, sizeof fake);
    blit_edges(&dev.c);
    {
        int v0 = a.edges[2 * (a.nedges - 1)] >> 1, v1 = a.edges[2 * (a.nedges - 1) + 1] >> 1;
        BlitParams p;
        line_params(a.sx[v0], a.sy[v0], a.sx[v1], a.sy[v1], &p);
        CHECK(a.nedges == 2 * GRID_N * (GRID_N + 1) && rw(0x42) == p.con1 && rw(0x58) == p.size && rw(0x62) == p.bmod, "blit_edges ends on the last edge of the list");
    }
    printf("info: blitline.s registers and pixels checked\n");
}


/* ---- opaque.s against mesh_opaque_c */
static u8 oplane[40 * 232], oref[40 * 232], oone[40 * 232];
static BlitDev odev;
static long op_cases, op_bad;

static int planes_equal(const u8 *x, const u8 *y) { return memcmp(x, y, 40 * 232) == 0; }

/* one mesh, one yaw: the assembly draws into oplane, the C reference into oref */
static void opaque_compare(Mesh *m, int yaw, const char *what)
{
    memset(oplane, 0, sizeof oplane);
    memset(oref, 0, sizeof oref);
    blit_init(&odev, oplane, 40, 320, 232, fake);
    mesh_draw_opaque_fast(m, yaw, &odev, oplane, 40, 320, 232);
    mesh_draw_opaque_c(m, yaw, oref, 40, 320, 232);
    op_cases++;
    if (!planes_equal(oplane, oref)) {
        long i, bad = 0;
        for (i = 0; i < (long)sizeof oplane; i++) { u8 d = oplane[i] ^ oref[i]; while (d) { bad += d & 1; d >>= 1; } }
        op_bad++;
        CHECK(0, "opaque asm differs from the C reference: %s yaw %d n %d: %ld pixels, outside %d", what, yaw, m->n, bad, m->outside);
    }
}

static void test_opaque_edges(void)
{
    /* single edges: the pixels the assembly walks are line_draw's, in every octant (exhaustive in a window, then random) */
    static Mesh m;
    int x0, y0, x1, y1, t;
    long lines = 0, bad = 0;
    memset(&m, 0, sizeof m);
    m.n = 1; m.nv = 4; m.w = 320; m.h = 232; m.nedges = 1;
    m.ok[0] = m.ok[1] = 1;
    m.olist[0] = 0; m.olist[1] = 2; m.olist[2] = -2; m.olist[3] = -1;
    blit_init(&odev, oplane, 40, 320, 232, fake);
    for (t = 0; t < 2 * 144 * 144 + 40000 / scale; t++) {
        if (t < 144 * 144) { x0 = (t % 144) % 12; y0 = (t % 144) / 12; x1 = (t / 144) % 12; y1 = (t / 144) / 12; x0 += 100; y0 += 100; x1 += 100; y1 += 100; }
        else if (t < 2 * 144 * 144) { int u = t - 144 * 144; x0 = 50 + (u % 144) % 12; y0 = 50 + (u % 144) / 12; x1 = x0 + (u / 144) % 12 - 6; y1 = y0 + (u / 144) / 12 - 6; }
        else { x0 = (int)(rnd() % 320); y0 = (int)(rnd() % 232); x1 = x0 + (int)(rnd() % 81) - 40; y1 = y0 + (int)(rnd() % 81) - 40;
               x1 = x1 < 0 ? 0 : x1 > 319 ? 319 : x1; y1 = y1 < 0 ? 0 : y1 > 231 ? 231 : y1; }
        m.sx[0] = (s16)x0; m.sy[0] = (s16)y0; m.sx[1] = (s16)x1; m.sy[1] = (s16)y1;
        m.oorient = 0;
        { int ya = y0 < y1 ? y0 : y1, yb = y0 < y1 ? y1 : y0, r;           /* clear only the rows the line touches (vamos is slow) */
          for (r = ya; r <= yb; r++) { memset(oplane + r * 40, 0, 40); memset(oone + r * 40, 0, 40); } }
        { OpqCtx c; c.sx = m.sx; c.sy = m.sy; c.list = m.olist; c.rowaddr = odev.rowaddr; c.hz = m.hz; c.bpr = 40; c.w = 320; opq_run(&c); }
        line_draw(oone, 40, 320, 232, x0, y0, x1, y1);
        lines++;
        if (!planes_equal(oplane, oone)) { bad++; CHECK(0, "opaque edge (%d,%d)-(%d,%d) differs from line_draw", x0, y0, x1, y1); }
    }
    printf("info: opaque.s single edges vs line_draw: %ld lines, %ld differ\n", lines, bad);
}

static void test_opaque_random(void)
{
    /* random vertex layouts (folds, overlaps, ties) in every orientation, and strips of different length */
    static Mesh m;
    int t, o, v, n;
    memset(&m, 0, sizeof m);
    for (t = 0; t < 400 / scale + 8; t++) {
        n = 2 + (int)(rnd() % 7);
        m.n = n; m.nv = (n + 1) * (n + 1); m.w = 320; m.h = 232; m.nedges = 2 * n * (n + 1); m.outside = 0;
        for (v = 0; v < m.nv; v++) {
            m.sx[v] = (s16)(20 + rnd() % 280); m.sy[v] = (s16)(10 + rnd() % 210); m.ok[v] = 1;
            if (t & 1) { m.sx[v] = (s16)(100 + (v % (n + 1)) * 12 + (int)(rnd() % 9)); m.sy[v] = (s16)(60 + (v / (n + 1)) * 9 + (int)(rnd() % 25)); }
        }
        for (o = 0; o < 4; o++) {
            mesh_build_olist(&m, o);
            memset(oplane, 0, sizeof oplane); memset(oref, 0, sizeof oref);
            blit_init(&odev, oplane, 40, 320, 232, fake);
            mesh_opaque_c(&m, oref, 40, 320, 232);
            { OpqCtx c; c.sx = m.sx; c.sy = m.sy; c.list = m.olist; c.rowaddr = odev.rowaddr; c.hz = m.hz; c.bpr = 40; c.w = 320; opq_run(&c); }
            op_cases++;
            if (!planes_equal(oplane, oref)) { op_bad++; CHECK(0, "random opaque layout %d orientation %d n %d differs", t, o, n); }
        }
    }
}

static void test_opaque(void)
{
    static const int ns[] = { 6, 10, 24, 40 }, tilts[] = { 0, 69, 77, 150, 400 }, ds[] = { 250, 350 };
    int i, j, k, surf, yaw;
    op_cases = op_bad = 0;
    test_opaque_edges();
    test_opaque_random();
    for (surf = 0; surf < NSURF; surf++) {
        mesh_surface = surf;
        for (i = 0; i < 4; i++)
            for (j = 0; j < 5; j++)
                for (k = 0; k < 2; k++) {
                    mesh_setup(&a, ns[i], tilts[j], ds[k], K_MIL, 320, 232);
                    for (yaw = 0; yaw < 1024; yaw += 61 * scale + (i + j + k) * 3) {
                        mesh_project(&a, yaw);
                        opaque_compare(&a, yaw, "grid");
                    }
                }
    }
    mesh_surface = SURF_DEFAULT;
    mesh_setup(&a, GRID_N, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232);
    for (yaw = 0; yaw < 1024; yaw += (scale > 1 ? 7 : 1)) {         /* every yaw of the default look */
        mesh_project(&a, yaw);
        CHECK(!a.outside, "the default look should be inside the window at yaw %d", yaw);
        opaque_compare(&a, yaw, "default");
    }
    mesh_setup(&a, GRID_N, TILT_DEFAULT, 160, K_MIL, 100, 80);      /* small window: the fallback to the C reference */
    for (yaw = 0; yaw < 1024; yaw += 97) { mesh_project(&a, yaw); opaque_compare(&a, yaw, "small window"); }
    mesh_surface = 0;
    printf("info: opaque.s vs C reference: %ld frames and layouts compared, %ld differ\n", op_cases, op_bad);
}

int main(int argc, char **argv)
{
    int only = argc > 1 ? argv[1][0] : 0;
    if (argc > 2) scale = atoi(argv[2]);
    setvbuf(stdout, NULL, _IONBF, 0);                   /* a crash must not lose the output */
    if (only != 98 && only != 79) test_project();      /* b: skip the projection test (slow); O: only the opaque test */
    if (only != 112 && only != 79) test_blitline();    /* p: skip the blitter test */
    if (only != 111) test_opaque();                     /* o: skip the opaque test */
    if (fails) { printf("%d FAILURES\n", fails); return 1; }
    printf("asm test PASS\n");
    return 0;
}
