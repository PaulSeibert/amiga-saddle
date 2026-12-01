/* Host tests for src/mesh.c. Exit 0 = pass. Prints the frame checksum that `saddle BENCH` must reproduce. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/mesh.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static int popcount_plane(const u8 *p, long n)
{
    int c = 0; long i;
    for (i = 0; i < n; i++) { u8 b = p[i]; while (b) { c += b & 1; b >>= 1; } }
    return c;
}

static void test_counts(void)
{
    static Mesh m;
    static u8 plane[40 * 232];
    mesh_setup(&m, 18, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232);
    CHECK(m.nv == 361, "vertex count %d", m.nv);
    CHECK(mesh_edge_count(&m) == 684, "edge count %d", mesh_edge_count(&m));
    mesh_project(&m, 100);
    memset(plane, 0, sizeof plane);
    CHECK(mesh_draw(&m, plane, 40, 320, 232) == 684, "segments drawn");
}

static void test_steps(void)
{
    /* 1024*256/(15.5*fps), rounded (a full turn is two 7.75 s visible repeats) */
    long pal = (1024L * 256 * 100 * 2 + 1550L * 50) / (1550L * 50 * 2);   /* rounded */
    long ntsc = (1024L * 256 * 100) / (1550L * 60);
    CHECK(STEP_PAL == pal || STEP_PAL == pal + 1 || STEP_PAL == pal - 1, "PAL step %d vs %ld", STEP_PAL, pal);
    CHECK(STEP_NTSC >= ntsc - 1 && STEP_NTSC <= ntsc + 1, "NTSC step %d vs %ld", STEP_NTSC, ntsc);
    /* one turn at 50 Hz: 1024*256/338 = 775.5 frames = 15.5 s */
    CHECK((1024L * 256 / STEP_PAL) >= 770 && (1024L * 256 / STEP_PAL) <= 780, "PAL turn length");
    CHECK((1024L * 256 / STEP_NTSC) >= 926 && (1024L * 256 / STEP_NTSC) <= 934, "NTSC turn length");
}

static void test_surface(void)
{
    CHECK(surface_z(800, 0, K_MIL) == 480, "edge midpoint z = %ld (want 480 = +60 world units in Q3)", surface_z(800, 0, K_MIL));
    CHECK(surface_z(-800, 0, K_MIL) == 480, "opposite peak");
    CHECK(surface_z(0, 800, K_MIL) == -480 && surface_z(0, -800, K_MIL) == -480, "dips on the other pair of edges");
    CHECK(surface_z(800, 800, K_MIL) == 0 && surface_z(-800, 800, K_MIL) == 0 && surface_z(300, -300, K_MIL) == 0, "diagonals are the zero contour");
    CHECK(surface_z(0, 0, K_MIL) == 0, "centre");
}

static void test_projection(void)
{
    static Mesh m;
    int n = 18, c = (n / 2) * (n + 1) + n / 2, j;
    mesh_setup(&m, n, 0, D_DEFAULT, K_MIL, 320, 232);
    mesh_project(&m, 0);
    CHECK(m.ok[c] && m.sx[c] == 160 && m.sy[c] == 116, "centre vertex at (%d,%d)", m.sx[c], m.sy[c]);
    {   /* height is screen-vertical: the x peak is above the centre, the y dip below it (tilt 0, yaw 0) */
        int peak = (n / 2) * (n + 1) + n, dip = n * (n + 1) + n / 2;
        CHECK(m.sy[peak] < m.sy[c], "peak at sy %d not above centre %d", m.sy[peak], m.sy[c]);
        CHECK(m.sy[dip] > m.sy[c], "dip at sy %d not below centre %d", m.sy[dip], m.sy[c]);
    }
    /* looking down (tilt > 0): the far edge of the sheet (y = +H) rises on screen relative to the near edge */
    mesh_setup(&m, n, TILT_DEFAULT, D_DEFAULT, 0 + 1, 320, 232);
    mesh_project(&m, 0);
    CHECK(m.sy[n * (n + 1) + n / 2] < m.sy[n / 2], "far edge not higher on screen than near edge");
    mesh_setup(&m, n, 0, D_DEFAULT, K_MIL, 320, 232);
    /* with tilt 57 the whole mesh fits the drawing area for every yaw */
    mesh_setup(&m, n, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232);
    {   /* the tallest view over a full turn is SIZE_PCT% of the height (+-3%) */
        int yw, range = 0;
        for (yw = 0; yw < 1024; yw += 16) {
            int v, ymin = 9999, ymax = -9999;
            mesh_project(&m, yw);
            for (v = 0; v < m.nv; v++) {
                if (m.sy[v] < ymin) ymin = m.sy[v];
                if (m.sy[v] > ymax) ymax = m.sy[v];
            }
            if (ymax - ymin > range) range = ymax - ymin;
        }
        CHECK(range * 100 / 232 >= SIZE_PCT - 3 && range * 100 / 232 <= SIZE_PCT + 3, "tallest view %d%% of height", range * 100 / 232);
        printf("info: tallest view %d px = %d%% of 232, pixq8 %d\n", range, range * 100 / 232, m.pixq8);
    }
    for (j = 0; j < 1024; j += 16) {
        int v, ymin = 9999, ymax = -9999, xmin = 9999, xmax = -9999;
        mesh_project(&m, j);
        for (v = 0; v < m.nv; v++) {
            CHECK(m.ok[v], "vertex %d behind camera at yaw %d", v, j);
            if (m.sy[v] < ymin) ymin = m.sy[v];
            if (m.sy[v] > ymax) ymax = m.sy[v];
            if (m.sx[v] < xmin) xmin = m.sx[v];
            if (m.sx[v] > xmax) xmax = m.sx[v];
        }
        CHECK(ymin >= 0 && ymax < 232 && xmin >= 0 && xmax < 320, "mesh leaves the screen at yaw %d: x %d..%d y %d..%d", j, xmin, xmax, ymin, ymax);
        if (j == 0)
            printf("info: yaw 0 extent x %d..%d y %d..%d (height %d%% of 232)\n", xmin, xmax, ymin, ymax, (ymax - ymin) * 100 / 232);
    }
}

static int pixel(const u8 *p, int bpr, int x, int y) { return (p[(long)y * bpr + (x >> 3)] >> (7 - (x & 7))) & 1; }

static void test_lines(void)
{
    static u8 a[16 * 80], big[32 * 256];
    int t;
    srand(1234);
    /* unclipped: endpoints set, pixel count = max(|dx|,|dy|)+1, 8-connected by construction */
    for (t = 0; t < 2000; t++) {
        int x0 = rand() % 100, y0 = rand() % 80, x1 = rand() % 100, y1 = rand() % 80;
        int dx = abs(x1 - x0), dy = abs(y1 - y0);
        memset(a, 0, sizeof a);
        line_draw(a, 16, 100, 80, x0, y0, x1, y1);
        CHECK(pixel(a, 16, x0, y0) && pixel(a, 16, x1, y1), "endpoints set");
        CHECK(popcount_plane(a, sizeof a) == (dx > dy ? dx : dy) + 1, "pixel count line %d,%d-%d,%d", x0, y0, x1, y1);
    }
    /* clipped: the visible part equals the same pixels of the unclipped line */
    for (t = 0; t < 4000; t++) {
        int x0 = rand() % 260 - 80, y0 = rand() % 240 - 80, x1 = rand() % 260 - 80, y1 = rand() % 240 - 80;
        int x, y, bad = 0;
        memset(a, 0, sizeof a);
        memset(big, 0, sizeof big);
        line_draw(a, 16, 100, 80, x0, y0, x1, y1);
        line_draw(big, 32, 256, 256, x0 + 80, y0 + 80, x1 + 80, y1 + 80);
        for (y = 0; y < 80; y++)
            for (x = 0; x < 100; x++)
                if (pixel(a, 16, x, y) != pixel(big, 32, x + 80, y + 80))
                    bad++;
        CHECK(bad == 0, "clip mismatch (%d,%d)-(%d,%d): %d pixels", x0, y0, x1, y1, bad);
    }
}


/* The blitter's line mode as the Amiga Hardware Reference Manual describes it, driven by line_params(): one dot per
 * row of BLTSIZE, SUD = x is the long axis, AUL = always up/left, SUL = sometimes up/left, the error term steps the short
 * axis while its sign bit is clear and adds BLTBMOD when the sign is set, else BLTAMOD. */
static void model_blit_line(u8 *plane, int bpr, int x0, int y0, const BlitParams *p)
{
    int x = x0, y = y0, k, rows = p->size >> 6;
    short e = (short)p->aptl;
    int sud = (p->con1 >> 4) & 1, sul = (p->con1 >> 3) & 1, aul = (p->con1 >> 2) & 1;
    CHECK(((p->con1 & 0x40) != 0) == (e < 0), "SIGN bit matches the sign of BLTAPTL");
    for (k = 0; k < rows; k++) {
        int sign = e < 0;
        plane[(long)y * bpr + (x >> 3)] |= (u8)(0x80 >> (x & 7));
        if (sud) { x += aul ? -1 : 1; if (!sign) y += sul ? -1 : 1; }
        else     { y += aul ? -1 : 1; if (!sign) x += sul ? -1 : 1; }
        e = (short)(e + (sign ? (short)p->bmod : (short)p->amod));
    }
}

static long blt_lines, blt_bad_lines, blt_bad_pixels;

static void compare_blit(int x0, int y0, int x1, int y1)
{
    static u8 a[32 * 256], b[32 * 256];
    BlitParams p;
    int i;
    long bad = 0;
    memset(a, 0, sizeof a);
    memset(b, 0, sizeof b);
    line_draw(a, 32, 256, 256, x0, y0, x1, y1);
    line_params(x0, y0, x1, y1, &p);
    model_blit_line(b, 32, x0, y0, &p);
    for (i = 0; i < (int)sizeof a; i++) {
        u8 d = a[i] ^ b[i];
        while (d) { bad += d & 1; d >>= 1; }
    }
    blt_lines++;
    if (bad) { blt_bad_lines++; blt_bad_pixels += bad; }
}

static void test_blitter_lines(void)
{
    int x0, y0, x1, y1, t;
    blt_lines = blt_bad_lines = blt_bad_pixels = 0;
    for (y0 = 0; y0 < 12; y0++) for (x0 = 0; x0 < 12; x0++)          /* every pair in a 12x12 window starting at 0..11 */
        for (y1 = 0; y1 < 12; y1++) for (x1 = 0; x1 < 12; x1++)
            compare_blit(x0 + 100, y0 + 100, x1 + 100, y1 + 100);
    srand(777);
    for (t = 0; t < 300000; t++) {                                   /* random lines, any direction, up to 250 px */
        x0 = 20 + rand() % 220; y0 = 20 + rand() % 216; x1 = 20 + rand() % 220; y1 = 20 + rand() % 216;
        compare_blit(x0, y0, x1, y1);
    }
    for (t = 0; t < 100000; t++) {                                   /* short lines, the mesh's edge lengths */
        x0 = 40 + rand() % 180; y0 = 40 + rand() % 150; x1 = x0 + rand() % 41 - 20; y1 = y0 + rand() % 41 - 20;
        compare_blit(x0, y0, x1, y1);
    }
    printf("info: blitter model vs Bresenham: %ld lines, %ld differ, %ld pixels differ\n", blt_lines, blt_bad_lines, blt_bad_pixels);
    CHECK(blt_bad_lines == 0, "blitter line parameters are not pixel-identical to line_draw (%ld lines)", blt_bad_lines);
}

#include "opaque_tests.h"

static unsigned long frame_checksum(void)
{
    static Mesh m;
    static u8 plane[40 * 232];
    unsigned long h = 2166136261UL;
    int f;
    mesh_surface = SURF_DEFAULT;
    mesh_setup(&m, GRID_N, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232);
    for (f = 0; f < 40; f++) {
        memset(plane, 0, sizeof plane);
        mesh_project(&m, f * 25);
        mesh_draw(&m, plane, 40, 320, 232);
        h = fnv_bytes(plane, sizeof plane, h);
    }
    mesh_surface = 0;
    return h;
}

int main(void)
{
    test_counts();
    test_steps();
    test_surface();
    test_projection();
    test_lines();
    test_blitter_lines();
    test_walk_forms();
    test_opaque_flat();
    test_opaque_synthetic();
    test_opaque_surface();
    printf("checksum 320x232 40 frames: %08lX\n", frame_checksum());
    printf("opaque checksum 320x232 40 frames: %08lX\n", opaque_checksum());
    if (fails) { printf("%d FAILURES\n", fails); return 1; }
    printf("host test PASS\n");
    return 0;
}
