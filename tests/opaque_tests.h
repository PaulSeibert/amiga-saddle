/* Opaque mode tests (docs/SPEC.md, milestone 3). Included by test_mesh.c (uses its CHECK, popcount_plane). */
#define BPR 40
static int lit(const u8 *p, long n) { return popcount_plane(p, n); }
static int subset(const u8 *a, const u8 *b, long n) { long i; for (i = 0; i < n; i++) if (a[i] & ~b[i]) return 0; return 1; }
static int xor_count(const u8 *a, const u8 *b, long n) { long i; int c = 0; for (i = 0; i < n; i++) { u8 d = (u8)(a[i] ^ b[i]); while (d) { c += d & 1; d >>= 1; } } return c; }
static int getpix(const u8 *p, int x, int y) { return (p[y * BPR + (x >> 3)] >> (7 - (x & 7))) & 1; }

static void see_through(Mesh *m, u8 *plane) { memset(plane, 0, BPR * 232); mesh_draw(m, plane, BPR, 320, 232); }

/* a flat sheet has no fold: nothing is hidden, opaque == see-through, at every yaw */
static void test_opaque_flat(void)
{
    static Mesh m;
    static u8 a[BPR * 232], b[BPR * 232];
    int yaw, k, bad = 0, nk = 0;
    static const int ns[] = { 12, GRID_N };
    mesh_surface = 0;
    for (k = 0; k < 2; k++) {
        mesh_setup(&m, ns[k], TILT_DEFAULT, D_DEFAULT, 0, 320, 232);        /* kmil 0: z = 0 */
        for (yaw = 0; yaw < 1024; yaw += 16) {
            mesh_project_c(&m, yaw);
            see_through(&m, a);
            memset(b, 0, sizeof b);
            mesh_draw_opaque_c(&m, yaw, b, BPR, 320, 232);
            nk++;
            if (memcmp(a, b, sizeof a)) {
                bad++;
                if (bad < 4) printf("info: flat sheet n %d yaw %d: %d pixels differ, see-through %d lit, opaque %d\n",
                                    ns[k], yaw, xor_count(a, b, sizeof a), lit(a, sizeof a), lit(b, sizeof b));
            }
        }
    }
    CHECK(bad == 0, "flat sheet: opaque differs from see-through in %d of %d frames", bad, nk);
}

/* A known layout: 4 x 4 vertices, rows at y = 100 (near), 60 (crest), 80 (behind the crest, hidden), 30 (above the crest, visible).
 * Columns x = 20, 40, 60, 80. Orientation 0: strips are rows of constant y, row 0 nearest. */
static void test_opaque_synthetic(void)
{
    static Mesh m;
    static u8 got[BPR * 232], want[BPR * 232];
    static const int ry[4] = { 100, 60, 80, 30 };
    int i, j, x, y, bad = 0;
    memset(&m, 0, sizeof m);
    m.n = 3; m.nv = 16; m.w = 128; m.h = 232; m.nedges = 24;
    for (j = 0; j < 4; j++) for (i = 0; i < 4; i++) { m.sx[j * 4 + i] = (s16)(20 + 20 * i); m.sy[j * 4 + i] = (s16)ry[j]; m.ok[j * 4 + i] = 1; }
    mesh_build_olist(&m, 0);
    memset(got, 0, sizeof got);
    mesh_opaque_c(&m, got, BPR, 128, 232);
    memset(want, 0, sizeof want);
    for (x = 20; x <= 80; x++) {
        want[100 * BPR + (x >> 3)] |= (u8)(0x80 >> (x & 7));
        want[60 * BPR + (x >> 3)] |= (u8)(0x80 >> (x & 7));
        want[30 * BPR + (x >> 3)] |= (u8)(0x80 >> (x & 7));
    }
    for (i = 0; i < 4; i++) {
        x = 20 + 20 * i;
        for (y = 60; y <= 100; y++) want[y * BPR + (x >> 3)] |= (u8)(0x80 >> (x & 7));      /* depth edges row 0 -> 1 */
        for (y = 30; y <= 60; y++) want[y * BPR + (x >> 3)] |= (u8)(0x80 >> (x & 7));       /* row 2 -> 3: above the crest only */
    }
    for (i = 0; i < (int)sizeof got; i++) if (got[i] != want[i]) bad++;
    CHECK(bad == 0, "synthetic fold: %d bytes differ from the expected picture (lit %d, want %d)", bad, lit(got, sizeof got), lit(want, sizeof want));
    CHECK(!getpix(got, 30, 80), "row 2 (y 80) shows through the nearer rows at x 30");
    CHECK(!getpix(got, 30, 70) && !getpix(got, 50, 90), "something behind the nearer rows shows through between the depth edges");
    CHECK(getpix(got, 60, 45), "depth edge above the crest must show at y 45");
    CHECK(getpix(got, 30, 100) && getpix(got, 30, 60) && getpix(got, 30, 30), "the near row, the crest and the far row must show");
    /* the same layout turned around: the near row is the highest index (orientation 2) */
    for (j = 0; j < 4; j++) for (i = 0; i < 4; i++) m.sy[j * 4 + i] = (s16)ry[3 - j];
    mesh_build_olist(&m, 2);
    memset(got, 0, sizeof got);
    mesh_opaque_c(&m, got, BPR, 128, 232);
    CHECK(memcmp(got, want, sizeof got) == 0, "synthetic fold, near row = highest index (orientation 2): %d pixels differ", xor_count(got, want, sizeof got));
    /* and with the strips along x: transpose the vertex layout (orientation 1) */
    for (j = 0; j < 4; j++) for (i = 0; i < 4; i++) { m.sx[j * 4 + i] = (s16)(20 + 20 * j); m.sy[j * 4 + i] = (s16)ry[i]; }
    mesh_build_olist(&m, 1);
    memset(got, 0, sizeof got);
    mesh_opaque_c(&m, got, BPR, 128, 232);
    CHECK(memcmp(got, want, sizeof got) == 0, "synthetic fold, strips along x (orientation 1): %d pixels differ", xor_count(got, want, sizeof got));
}


/* The two step forms opaque.s uses (docs in opaque.s) against line_draw's pixel set: every pair in a 20x20 window, then random lines. */
static void walk_forms(u8 *plane, int x0, int y0, int x1, int y1)
{
    int dx = x1 - x0, dy = y1 - y0, sx = 1, sy = 1, n, e, k;
    if (dx < 0) { dx = -dx; sx = -1; }
    if (dy < 0) { dy = -dy; sy = -1; }
    if (dx >= dy) {                                     /* x long: E = dx - 2dy, y steps iff E < 0 */
        e = dx - 2 * dy;
        for (k = 0, n = dx; ; k++) {
            plane[y0 * BPR + (x0 >> 3)] |= (u8)(0x80 >> (x0 & 7));
            if (k == n) break;
            if (e < 0) { y0 += sy; e += 2 * dx - 2 * dy; } else e -= 2 * dy;
            x0 += sx;
        }
    } else {                                            /* y long: F = 2dx - dy, x steps iff F > 0 */
        e = 2 * dx - dy;
        for (k = 0, n = dy; ; k++) {
            plane[y0 * BPR + (x0 >> 3)] |= (u8)(0x80 >> (x0 & 7));
            if (k == n) break;
            if (e > 0) { x0 += sx; e += 2 * dx - 2 * dy; } else e += 2 * dx;
            y0 += sy;
        }
    }
}

static void test_walk_forms(void)
{
    static u8 a[BPR * 232], b[BPR * 232];
    int x0, y0, x1, y1, t;
    long lines = 0, bad = 0;
    for (t = 0; t < 20 * 20 * 20 * 20 + 100000; t++) {
        if (t < 160000) { x0 = 100 + t % 20; y0 = 100 + (t / 20) % 20; x1 = 100 + (t / 400) % 20; y1 = 100 + t / 8000; }
        else { x0 = 20 + rand() % 270; y0 = 20 + rand() % 190; x1 = x0 + rand() % 81 - 40; y1 = y0 + rand() % 81 - 40; if (x1 < 0) x1 = 0; if (x1 > 319) x1 = 319; if (y1 < 0) y1 = 0; if (y1 > 231) y1 = 231; }
        memset(a, 0, sizeof a); memset(b, 0, sizeof b);
        line_draw(a, BPR, 320, 232, x0, y0, x1, y1);
        walk_forms(b, x0, y0, x1, y1);
        lines++;
        if (memcmp(a, b, sizeof a)) { if (bad < 6) printf("info: forms differ (%d,%d)-(%d,%d)\n", x0, y0, x1, y1); bad++; }
    }
    printf("info: opaque.s step forms vs line_draw: %ld lines, %ld differ\n", lines, bad);
    CHECK(bad == 0, "the E/F step forms of opaque.s differ from line_draw in %ld lines", bad);
}

typedef struct { long key; int i, j; } PCell;
static int pcell_cmp(const void *a, const void *b) { long d = ((const PCell *)b)->key - ((const PCell *)a)->key; return d > 0 ? 1 : d < 0 ? -1 : 0; }
static int rowmin[232], rowmax[232];
static void row_walk(int x0, int y0, int x1, int y1)       /* the pixel walk of line_draw, recording each row's x range */
{
    int dx = x1 - x0 < 0 ? x0 - x1 : x1 - x0, dy = y1 - y0 < 0 ? y0 - y1 : y1 - y0, sx = x1 > x0 ? 1 : -1, sy = y1 > y0 ? 1 : -1, err = dx - dy, e2;
    for (;;) {
        if (y0 >= 0 && y0 < 232) { if (x0 < rowmin[y0]) rowmin[y0] = x0; if (x0 > rowmax[y0]) rowmax[y0] = x0; }
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
    }
}

/* The oracle: painter's algorithm over the cells, farthest first (by the depth gradient of the matrix). Each cell erases the
 * pixels of its projected quad (per row, from the leftmost to the rightmost outline pixel) and draws its four edges. */
static void painter(Mesh *m, int yaw, u8 *plane)
{
    static PCell cells[MAXGRID * MAXGRID];
    int n = m->n, w1 = n + 1, i, j, nc = 0, k, y, x;
    short cy = sintab[(yaw + 256) & 1023], sy = sintab[yaw & 1023], ct = sintab[(m->tilt + 256) & 1023];
    long m20 = -(((long)ct * sy) >> 10), m22 = ((long)ct * cy) >> 10;
    for (j = 0; j < n; j++) for (i = 0; i < n; i++) { cells[nc].key = m20 * i + m22 * j; cells[nc].i = i; cells[nc].j = j; nc++; }
    qsort(cells, nc, sizeof cells[0], pcell_cmp);          /* far first */
    memset(plane, 0, BPR * 232);
    for (k = 0; k < nc; k++) {
        int v00 = cells[k].j * w1 + cells[k].i, v10 = v00 + 1, v01 = v00 + w1, v11 = v01 + 1;
        for (y = 0; y < 232; y++) { rowmin[y] = 9999; rowmax[y] = -9999; }
        row_walk(m->sx[v00], m->sy[v00], m->sx[v10], m->sy[v10]);
        row_walk(m->sx[v00], m->sy[v00], m->sx[v01], m->sy[v01]);
        row_walk(m->sx[v10], m->sy[v10], m->sx[v11], m->sy[v11]);
        row_walk(m->sx[v01], m->sy[v01], m->sx[v11], m->sy[v11]);
        for (y = 0; y < 232; y++)
            for (x = rowmin[y]; x <= rowmax[y]; x++)
                if (x >= 0 && x < 320) plane[y * BPR + (x >> 3)] &= (u8)~(0x80 >> (x & 7));
        line_draw(plane, BPR, 320, 232, m->sx[v00], m->sy[v00], m->sx[v10], m->sy[v10]);
        line_draw(plane, BPR, 320, 232, m->sx[v00], m->sy[v00], m->sx[v01], m->sy[v01]);
        line_draw(plane, BPR, 320, 232, m->sx[v10], m->sy[v10], m->sx[v11], m->sy[v11]);
        line_draw(plane, BPR, 320, 232, m->sx[v01], m->sy[v01], m->sx[v11], m->sy[v11]);
    }
}

static void test_opaque_surface(void)
{
    static Mesh m;
    static u8 a[BPR * 232], b[BPR * 232], c[BPR * 232], one[BPR * 232];
    int yaw, k, nk = 0, strictly = 0, sub = 0, nearok = 0, npt = 0;
    long lit_see = 0, lit_opq = 0, lit_pt = 0, diff_pt = 0, worst = 0;
    static const int ns[] = { 12, GRID_N };
    for (k = 0; k < 2; k++) {
        int surf;
        for (surf = 0; surf < NSURF; surf++) {
            mesh_surface = surf;
            mesh_setup(&m, ns[k], TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232);
            for (yaw = 0; yaw < 1024; yaw += 16) {
                const s16 *lp = m.olist;
                int ok1 = 1;
                mesh_project_c(&m, yaw);
                see_through(&m, a);
                memset(b, 0, sizeof b);
                mesh_draw_opaque_c(&m, yaw, b, BPR, 320, 232);
                nk++;
                if (subset(b, a, sizeof a)) sub++;
                if (lit(b, sizeof b) < lit(a, sizeof a)) strictly++;
                /* the nearest strip is the first edges of the list up to the first -2: every one must be complete */
                for (; lp[0] >= 0; lp += 2) {
                    int va = lp[0] >> 1, vb = lp[1] >> 1;
                    memset(one, 0, sizeof one);
                    line_draw(one, BPR, 320, 232, m.sx[va], m.sy[va], m.sx[vb], m.sy[vb]);
                    if (!subset(one, b, sizeof one)) ok1 = 0;
                }
                if (ok1) nearok++;
                if (surf == SURF_DEFAULT && ns[k] == GRID_N) {
                    int d;
                    painter(&m, yaw, c);
                    d = xor_count(b, c, sizeof b);
                    lit_opq += lit(b, sizeof b); lit_see += lit(a, sizeof a); lit_pt += lit(c, sizeof c); diff_pt += d;
                    npt++;
                    if (d > worst) worst = d;
                }
            }
        }
    }
    mesh_surface = 0;
    CHECK(sub == nk, "opaque is not a subset of see-through in %d of %d frames", nk - sub, nk);
    CHECK(nearok == nk, "the nearest strip is incomplete in %d of %d frames", nk - nearok, nk);
    printf("info: opaque frames %d: strictly fewer lit pixels than see-through in %d (a flat or monotone sheet has nothing to hide)\n", nk, strictly);
    printf("info: surface %d n %d, %d yaws: avg lit see-through %ld, opaque %ld, painter's oracle %ld; opaque vs oracle differ by %ld pixels (%ld%% of the oracle), worst frame %ld\n",
           SURF_DEFAULT, GRID_N, npt, lit_see / npt, lit_opq / npt, lit_pt / npt, diff_pt / npt, diff_pt * 100 / (lit_pt ? lit_pt : 1), worst);
    CHECK(lit_opq < lit_see * 85 / 100, "the opaque sheet should hide a lot: %ld of %ld pixels lit", lit_opq, lit_see);
    CHECK(diff_pt * 100 < lit_pt, "opaque differs from the painter's oracle by more than 1%% of its lit pixels (%ld of %ld)", diff_pt, lit_pt);
}

static unsigned long opaque_checksum(void)
{
    static Mesh m;
    static u8 plane[BPR * 232];
    unsigned long h = 2166136261UL;
    int f;
    mesh_surface = SURF_DEFAULT;
    mesh_setup(&m, GRID_N, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232);
    for (f = 0; f < 40; f++) {
        memset(plane, 0, sizeof plane);
        mesh_project(&m, f * 25);
        mesh_draw_opaque_c(&m, f * 25, plane, BPR, 320, 232);
        h = fnv_bytes(plane, sizeof plane, h);
    }
    mesh_surface = 0;
    return h;
}
