/* Saddle 1.0: a rotating hyperbolic paraboloid (z = A*(x*x - y*y)) as a green wireframe, after a classic
 * AT&T UNIX PC demo. AmigaOS 1.3+ (V33), 68000, no FPU. (c) 2026 Desert Palms Software. Freeware.
 *   saddle           window on a custom 1-bitplane screen
 *   saddle REPORT    print the constants (vertices, edges, steps)
 *   saddle BENCH [n] [F]  headless timing + frame checksums of the C and the fast path, see-through and opaque, grid n (default
 *                    GRID_N); F also times the C reference (slow). The C checksums must equal tests/run_host_test.sh
 *   saddle LINETEST  the real blitter's lines against the C Bresenham, pixel by pixel
 * Keys: Esc/Q/click/close gadget quit, Space pause, +/- grid, Up/Down tilt, [ ] camera distance, J/K curvature, G green shade,
 *       S next surface, O opaque (hidden lines removed) / see-through. */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <devices/inputevent.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <graphics/text.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include "mesh.h"
#include "fast.h"

#define TIME_COMPENSATED 1        /* 1: angle advances by the vertical blanks elapsed (7.75 s/turn at any fps);
                                     0: the same step per drawn frame (spec, literal) */
#define FAST_PATH        1        /* 1: projection in 68000 assembly and lines by the blitter (src/project.s, src/blitline.s);
                                     0: the C reference (mesh_project_c, line_draw) - BENCH times both */
#define SHOW_CAPTION     1        /* the reference frames have a caption under the plot */
#define GREEN_BRIGHT     0x0F0    /* verify */
#define GREEN_DARK       0x0A0    /* verify */

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;

const char saddle_version[] =                       /* not static: no compiler may drop it */
    "$VER: Saddle 1.0 (30.11.2026) (c) 2026 Desert Palms Software. Freeware.";

static BPTR out;
static void puts_out(const char *s)
{
    long n = 0;
    while (s[n]) n++;
    Write(out, (APTR)s, n);
}
static int fmt_int(char *d, long v)
{
    char t[12]; int n = 0, k = 0;
    if (v < 0) { d[k++] = '-'; v = -v; }
    if (v == 0) t[n++] = '0';
    while (v) { t[n++] = (char)('0' + v % 10); v /= 10; }
    while (n) d[k++] = t[--n];
    d[k] = 0;
    return k;
}
static int fmt_hex(char *d, unsigned long v)
{
    int i;
    for (i = 7; i >= 0; i--) d[7 - i] = "0123456789ABCDEF"[(v >> (i * 4)) & 15];
    d[8] = 0;
    return 8;
}
static int fmt_str(char *d, const char *s)
{
    int k = 0;
    while (*s) d[k++] = *s++;
    d[k] = 0;
    return k;
}
static void line_out(const char *label, long v)
{
    char b[80]; int k = fmt_str(b, label);
    k += fmt_int(b + k, v);
    b[k++] = '\n'; b[k] = 0;
    puts_out(b);
}

static ULONG now_ticks(void)
{
    struct DateStamp ds;
    DateStamp(&ds);
    return (ULONG)ds.ds_Minute * 3000UL + (ULONG)ds.ds_Tick;
}

static int is_pal(void) { return (GfxBase->DisplayFlags & PAL) != 0; }

/* ---------------------------------------------------------------- REPORT / BENCH */
static int report(void)
{
    static Mesh m;
    mesh_setup(&m, GRID_N, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232);
    line_out("grid quads per side: ", GRID_N);
    line_out("vertices: ", m.nv);
    line_out("edges: ", mesh_edge_count(&m));
    line_out("step PAL (Q8 per vblank): ", STEP_PAL);
    line_out("step NTSC (Q8 per vblank): ", STEP_NTSC);
    line_out("tilt: ", TILT_DEFAULT);
    line_out("pixq8 at 320x232: ", m.pixq8);
    line_out("fast path (1 = asm projection + blitter lines): ", FAST_PATH);
    line_out("perspective table zb (0 = divs loop): ", m.zb);
    line_out("start surface: ", SURF_DEFAULT);
    line_out("opaque by default (1 = hidden lines removed): ", OPAQUE_DEFAULT);
    return 0;
}

static BlitDev bdev;

/* One frame into a bitmap. The C reference path and the fast path draw the same pixels (BENCH and LINETEST check). */
static void frame_c(Mesh *m, PLANEPTR pl, int bpr, int w, int h, int yaw)
{
    BltClear(pl, (ULONG)bpr * h, 1);
    mesh_project_c(m, yaw);
    mesh_draw(m, pl, bpr, w, h);
}

static void frame_fast(Mesh *m, PLANEPTR pl, int bpr, int w, int h, int yaw)
{
    BltClear(pl, (ULONG)bpr * h, 0);                    /* the blitter clears while the CPU projects */
    mesh_project_asm(m, yaw);
    OwnBlitter();                                       /* waits for the clear */
    mesh_draw_blit(m, &bdev, pl, bpr, w, h);
    DisownBlitter();
}

/* The opaque frames (hidden lines removed; mesh_draw_opaque_c is the reference, opaque.s the fast version). The CPU draws the
 * pixels, so the blitter only clears. */
static void frame_opaque_c(Mesh *m, PLANEPTR pl, int bpr, int w, int h, int yaw)
{
    BltClear(pl, (ULONG)bpr * h, 1);
    mesh_project_c(m, yaw);
    mesh_draw_opaque_c(m, yaw, pl, bpr, w, h);
}

static void frame_opaque_fast(Mesh *m, PLANEPTR pl, int bpr, int w, int h, int yaw)
{
    BltClear(pl, (ULONG)bpr * h, 0);                    /* the blitter clears while the CPU projects */
    mesh_project_asm(m, yaw);
    WaitBlit();
    mesh_draw_opaque_fast(m, yaw, &bdev, pl, bpr, w, h);
}

static int opq = OPAQUE_DEFAULT;

#if FAST_PATH
#define frame_see frame_fast
#define frame_opq frame_opaque_fast
#else
#define frame_see frame_c
#define frame_opq frame_opaque_c
#endif
static void frame_live(Mesh *m, PLANEPTR pl, int bpr, int w, int h, int yaw)
{
    if (opq) frame_opq(m, pl, bpr, w, h, yaw);
    else frame_see(m, pl, bpr, w, h, yaw);
}

static void print_sum(const char *label, unsigned long sum)
{
    char b[96]; int k = fmt_str(b, label);
    k += fmt_hex(b + k, sum); b[k++] = '\n'; b[k] = 0;
    puts_out(b);
}

static int bench(int n, int full)
{
    static Mesh m;
    static struct BitMap bm;
    PLANEPTR pl;
    int f, bpr;
    unsigned long sum = 2166136261UL, sumf = 2166136261UL, osum = 2166136261UL, osumf = 2166136261UL;
    ULONG t0;

    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 33);
    if (!GfxBase) return 20;
    InitBitMap(&bm, 1, 320, 232);
    if (!(pl = AllocRaster(320, 232))) return 20;
    bm.Planes[0] = pl;
    bpr = bm.BytesPerRow;
    mesh_surface = SURF_DEFAULT;
    mesh_setup(&m, n, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232);
    blit_init(&bdev, pl, bpr, 320, 232, (volatile u8 *)0xDFF000);
    line_out("== grid quads per side: ", n);
    line_out("surface: ", SURF_DEFAULT);
    line_out("perspective table (0 = divs loop), zb: ", m.zb);

    for (f = 0; f < 40; f++) {                         /* checksum pass: C reference, then the fast path */
        frame_c(&m, pl, bpr, 320, 232, f * 25);
        sum = fnv_bytes(pl, (long)bpr * 232, sum);
        frame_fast(&m, pl, bpr, 320, 232, f * 25);
        sumf = fnv_bytes(pl, (long)bpr * 232, sumf);
    }
    print_sum("checksum 320x232 40 frames: ", sum);
    print_sum("checksum fast path:         ", sumf);
    puts_out(sum == sumf ? "fast path matches the C reference\n" : "FAST PATH DIFFERS FROM THE C REFERENCE\n");
    for (f = 0; f < 40; f++) {                         /* opaque: C reference, then the assembly */
        frame_opaque_c(&m, pl, bpr, 320, 232, f * 25);
        osum = fnv_bytes(pl, (long)bpr * 232, osum);
        frame_opaque_fast(&m, pl, bpr, 320, 232, f * 25);
        osumf = fnv_bytes(pl, (long)bpr * 232, osumf);
    }
    print_sum("opaque checksum 320x232 40 frames: ", osum);
    print_sum("opaque checksum fast path:         ", osumf);
    puts_out(osum == osumf ? "opaque fast path matches the C reference\n" : "OPAQUE FAST PATH DIFFERS FROM THE C REFERENCE\n");

    if (full) {
        t0 = now_ticks();                               /* C reference: project, draw, whole frame */
        for (f = 0; f < 40; f++)
            mesh_project_c(&m, f * 25);
        line_out("C project x40 ticks: ", (long)(now_ticks() - t0));
        t0 = now_ticks();
        for (f = 0; f < 40; f++)
            mesh_draw(&m, pl, bpr, 320, 232);
        line_out("C draw x40 ticks: ", (long)(now_ticks() - t0));
        t0 = now_ticks();
        for (f = 0; f < 40; f++)
            frame_c(&m, pl, bpr, 320, 232, f * 25);
        line_out("C frame x40 ticks: ", (long)(now_ticks() - t0));
        t0 = now_ticks();
        for (f = 0; f < 40; f++)
            frame_opaque_c(&m, pl, bpr, 320, 232, f * 25);
        line_out("C opaque frame x40 ticks: ", (long)(now_ticks() - t0));
    }

    t0 = now_ticks();                                   /* fast path: project only */
    for (f = 0; f < 40; f++)
        mesh_project_asm(&m, f * 25);
    line_out("project x40 ticks: ", (long)(now_ticks() - t0));

    mesh_project_asm(&m, 0);
    OwnBlitter();
    t0 = now_ticks();                                   /* draw only (no clear) */
    for (f = 0; f < 40; f++)
        mesh_draw_blit(&m, &bdev, pl, bpr, 320, 232);
    line_out("draw x40 ticks: ", (long)(now_ticks() - t0));
    DisownBlitter();

    t0 = now_ticks();                                   /* a whole frame */
    for (f = 0; f < 40; f++)
        frame_fast(&m, pl, bpr, 320, 232, f * 25);
    line_out("frame x40 ticks: ", (long)(now_ticks() - t0));

    {                                                   /* opaque: the edge pass alone (the yaw cycles: order and hidden share vary) */
        ULONG td = 0;
        for (f = 0; f < 40; f++) {
            ULONG a;
            mesh_project_asm(&m, f * 25);
            BltClear(pl, (ULONG)bpr * 232, 1);
            a = now_ticks();
            mesh_draw_opaque_fast(&m, f * 25, &bdev, pl, bpr, 320, 232);
            td += now_ticks() - a;
        }
        line_out("opaque draw x40 ticks (clear and project excluded): ", (long)td);
    }
    t0 = now_ticks();
    for (f = 0; f < 40; f++)
        frame_opaque_fast(&m, pl, bpr, 320, 232, f * 25);
    line_out("opaque frame x40 ticks: ", (long)(now_ticks() - t0));

    FreeRaster(pl, 320, 232);
    CloseLibrary((struct Library *)GfxBase);
    return 0;
}

/* LINETEST: the real blitter's lines against line_draw. Random lines of every kind inside the bitmap; each is drawn by the
 * CPU into one plane and by blit_line into another, the touched rows are compared, and the whole planes every 500 lines. */
static ULONG rseed = 20261130UL;
static ULONG rnd32(void) { rseed ^= rseed << 13; rseed ^= rseed >> 17; rseed ^= rseed << 5; return rseed; }
static int rrange(int a, int b) { return a + (int)(rnd32() % (ULONG)(b - a + 1)); }

static int rows_differ(const u8 *a, const u8 *b, int n)
{
    while (n-- > 0) if (*a++ != *b++) return 1;
    return 0;
}

static int linetest(void)
{
    enum { W = 320, H = 232, N = 40000 };
    static struct BitMap bm;
    PLANEPTR pa, pb;
    int bpr, t, bad = 0, first = 1;
    long pixbad = 0, stray = 0;
    char b[96]; int k;

    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 33);
    if (!GfxBase) return 20;
    InitBitMap(&bm, 1, W, H);
    pa = AllocRaster(W, H);
    pb = AllocRaster(W, H);
    if (!pa || !pb) return 20;
    bpr = bm.BytesPerRow;
    BltClear(pa, (ULONG)bpr * H, 1);
    BltClear(pb, (ULONG)bpr * H, 1);
    blit_init(&bdev, pb, bpr, W, H, (volatile u8 *)0xDFF000);
    OwnBlitter();
    blit_setup(&bdev.c);
    for (t = 0; t < N; t++) {
        int x0, y0, x1, y1, ya, yb, r, c = t % 6, rowsbad = 0;
        x0 = rrange(0, W - 1); y0 = rrange(0, H - 1);
        switch (c) {
        case 0: x1 = rrange(0, W - 1); y1 = rrange(0, H - 1); break;                      /* anywhere */
        case 1: x1 = x0 + rrange(-24, 24); y1 = y0 + rrange(-24, 24); break;               /* the mesh's edge lengths */
        case 2: x1 = x0 + rrange(-60, 60); y1 = y0 + rrange(-60, 60); break;
        case 3: {                                                                          /* ties: axis, diagonal, slopes 1/2 and 2 */
            int d = rrange(1, 40), m = rrange(0, 3), sx = (rnd32() & 1) ? d : -d, sy = (rnd32() & 1) ? d : -d;
            x1 = x0 + sx;
            y1 = m == 0 ? y0 : m == 1 ? y0 + sy : m == 2 ? y0 + sy / 2 : y0 + sy * 2;
            break; }
        case 4: x1 = x0 + rrange(-5, 5); y1 = y0 + rrange(-40, 40); break;                 /* steep */
        default: x1 = x0 + rrange(-40, 40); y1 = y0 + rrange(-5, 5); break;                /* flat */
        }
        if (x1 < 0) x1 = 0;
        if (x1 >= W) x1 = W - 1;
        if (y1 < 0) y1 = 0;
        if (y1 >= H) y1 = H - 1;
        ya = y0 < y1 ? y0 : y1; yb = y0 < y1 ? y1 : y0;
        for (r = ya; r <= yb; r++) {                    /* clear the rows this line touches (CPU: the blitter is idle) */
            ULONG *ra = (ULONG *)(pa + (long)r * bpr), *rb = (ULONG *)(pb + (long)r * bpr);
            int w;
            for (w = 0; w < bpr / 4; w++) { ra[w] = 0; rb[w] = 0; }
        }
        line_draw(pa, bpr, W, H, x0, y0, x1, y1);
        blit_line(&bdev.c, x0, y0, x1, y1);
        blit_wait(&bdev.c);
        for (r = ya; r <= yb; r++)
            if (rows_differ(pa + (long)r * bpr, pb + (long)r * bpr, bpr)) rowsbad++;
        if (rowsbad) {
            int x, y; long pd = 0;
            for (y = ya; y <= yb; y++)
                for (x = 0; x < W; x++)
                    if (((pa[y * bpr + (x >> 3)] ^ pb[y * bpr + (x >> 3)]) >> (7 - (x & 7))) & 1) pd++;
            bad++; pixbad += pd;
            if (first) {
                first = 0;
                k = fmt_str(b, "first difference: ("); k += fmt_int(b + k, x0); b[k++] = ','; k += fmt_int(b + k, y0);
                k += fmt_str(b + k, ")-("); k += fmt_int(b + k, x1); b[k++] = ','; k += fmt_int(b + k, y1);
                k += fmt_str(b + k, ") pixels "); k += fmt_int(b + k, pd); b[k++] = '\n'; b[k] = 0;
                puts_out(b);
            }
            for (r = ya; r <= yb; r++) CopyMem(pa + (long)r * bpr, pb + (long)r * bpr, bpr);   /* resynchronise */
        }
        if ((t % 500) == 499) {                         /* whole planes: a stray pixel outside the touched rows */
            int w, n4 = (bpr * H) / 4;
            ULONG *ra = (ULONG *)pa, *rb = (ULONG *)pb;
            for (w = 0; w < n4; w++)
                if (ra[w] != rb[w]) { stray++; rb[w] = ra[w]; }
        }
    }
    DisownBlitter();
    line_out("lines tested: ", N);
    line_out("lines that differ from line_draw: ", bad);
    line_out("pixels that differ: ", pixbad);
    line_out("stray words outside the touched rows: ", stray);
    puts_out(bad == 0 && stray == 0 ? "LINETEST PASS: blitter lines are pixel-identical to line_draw\n" : "LINETEST FAIL\n");
    FreeRaster(pa, W, H);
    FreeRaster(pb, W, H);
    CloseLibrary((struct Library *)GfxBase);
    return bad == 0 && stray == 0 ? 0 : 10;
}

/* ---------------------------------------------------------------- display and loop */
static struct Screen *scr;
static struct Window *win;
static struct BitMap bm;
static struct RastPort orp;
static PLANEPTR plane;
static Mesh mesh;
static int iw, ih, bpr, bl, bt, scrh;
static int surf = SURF_DEFAULT, grid = GRID_N, tilt = TILT_DEFAULT, camd = D_DEFAULT, kmil = K_MIL, bright = 1;
static char titlebuf[96];

static void close_display(void)
{
    if (win) { CloseWindow(win); win = NULL; }
    if (scr) { CloseScreen(scr); scr = NULL; }
    if (plane) { FreeRaster(plane, iw, ih); plane = NULL; }
}

static void set_palette(void)
{
    UWORD pal[2];
    pal[0] = 0x000;
    pal[1] = bright ? GREEN_BRIGHT : GREEN_DARK;
    LoadRGB4(&scr->ViewPort, pal, 2);
}

static int open_display(void)
{
    static struct NewScreen ns;
    static struct NewWindow nw;

    scrh = is_pal() ? 256 : 200;
    ns.Width = 320; ns.Height = scrh; ns.Depth = 1;
    ns.DetailPen = 0; ns.BlockPen = 1; ns.ViewModes = 0;
    ns.Type = CUSTOMSCREEN; ns.DefaultTitle = (UBYTE *)"Hyperbolic Paraboloid";
    if (!(scr = OpenScreen(&ns))) return 0;
    set_palette();

    nw.LeftEdge = 0; nw.TopEdge = scr->BarHeight + 1;
    nw.Width = 320; nw.Height = scrh - nw.TopEdge;
    nw.DetailPen = 0; nw.BlockPen = 1;
    nw.IDCMPFlags = CLOSEWINDOW | RAWKEY | MOUSEBUTTONS;
    nw.Flags = WINDOWCLOSE | WINDOWDRAG | ACTIVATE | SMART_REFRESH | NOCAREREFRESH;
    nw.Title = (UBYTE *)"Hyperbolic Paraboloid  z = A(x^2-y^2)";
    nw.Type = CUSTOMSCREEN; nw.Screen = scr;
    if (!(win = OpenWindow(&nw))) return 0;

    bl = win->BorderLeft; bt = win->BorderTop;
    iw = win->Width - bl - win->BorderRight;
    ih = win->Height - bt - win->BorderBottom;
    InitBitMap(&bm, 1, iw, ih);
    if (!(plane = AllocRaster(iw, ih))) return 0;
    bm.Planes[0] = plane;
    bpr = bm.BytesPerRow;
    blit_init(&bdev, plane, bpr, iw, ih, (volatile u8 *)0xDFF000);
    InitRastPort(&orp);
    orp.BitMap = &bm;
    SetAPen(&orp, 1);
    return 1;
}

static void retune(void)
{
    mesh_surface = surf;
    mesh_setup(&mesh, grid, tilt, camd, kmil, iw, ih);
}

static void set_title(int fps)
{
    int k = fmt_str(titlebuf, opq ? "Opaque " : "Wire ");
    k += fmt_str(titlebuf + k, surf ? "surface " : "Hyperbolic Paraboloid  ");
    if (surf) { k += fmt_int(titlebuf + k, surf); titlebuf[k++] = ' '; }
    k += fmt_int(titlebuf + k, mesh.n); titlebuf[k++] = 'x';
    k += fmt_int(titlebuf + k, mesh.n);
    k += fmt_str(titlebuf + k, " tilt "); k += fmt_int(titlebuf + k, tilt);
    k += fmt_str(titlebuf + k, " D "); k += fmt_int(titlebuf + k, camd);
    k += fmt_str(titlebuf + k, " A "); k += fmt_int(titlebuf + k, kmil);
    k += fmt_str(titlebuf + k, "  "); k += fmt_int(titlebuf + k, fps / 10); titlebuf[k++] = '.'; k += fmt_int(titlebuf + k, fps % 10);
    fmt_str(titlebuf + k, " fps");
    SetWindowTitles(win, (UBYTE *)titlebuf, (UBYTE *)-1);
}

static void draw_frame(int yaw)
{
    frame_live(&mesh, plane, bpr, iw, ih, yaw);
#if SHOW_CAPTION
    Move(&orp, 6, ih - 4);
    Text(&orp, (STRPTR)surface_name[surf], 21);
#endif
    WaitTOF();
    BltBitMapRastPort(&bm, 0, 0, win->RPort, bl, bt, iw, ih, 0xC0);
}

static int run(void)
{
    int running = 1, paused = 0, frames = 0, pal = is_pal();
    long angle = (long)YAW_START << 8;                                    /* Q8, 1024 units per turn */
    ULONG last = now_ticks(), mark = last;
    int lastfps = 0;
    int step = pal ? STEP_PAL : STEP_NTSC;

    retune();
    while (running) {
        struct IntuiMessage *msg;
        ULONG now;
        long dt;
        int redo = 0, retitle = 0;
        while ((msg = (struct IntuiMessage *)GetMsg(win->UserPort))) {
            ULONG cls = msg->Class; UWORD code = msg->Code;
            ReplyMsg((struct Message *)msg);
            if (cls == CLOSEWINDOW) running = 0;
            else if (cls == MOUSEBUTTONS && (code & IECODE_UP_PREFIX)) running = 0;
            else if (cls == RAWKEY && !(code & IECODE_UP_PREFIX)) {
                switch (code) {
                case 0x45: case 0x10: running = 0; break;                       /* Esc, Q */
                case 0x40: paused = !paused; break;                             /* Space */
                case 0x0C: case 0x5E: grid += 2; redo = 1; break;               /* + */
                case 0x0B: case 0x4A: grid -= 2; redo = 1; break;               /* - */
                case 0x4C: tilt += 8; redo = 1; break;                          /* Up */
                case 0x4D: tilt -= 8; redo = 1; break;                          /* Down */
                case 0x1B: camd += 25; redo = 1; break;                         /* ] */
                case 0x1A: camd -= 25; redo = 1; break;                         /* [ */
                case 0x27: kmil += 1; redo = 1; break;                          /* K: more curved */
                case 0x26: kmil -= 1; redo = 1; break;                          /* J: less curved */
                case 0x24: bright = !bright; set_palette(); break;              /* G */
                case 0x21: surf = (surf + 1) % NSURF; redo = 1; break;          /* S: next surface */
                case 0x18: opq = !opq; retitle = 1; break;                      /* O: opaque / see-through */
                }
            }
        }
        if (grid < 6) grid = 6;
        if (grid > MAXGRID) grid = MAXGRID;
        if (camd < 150) camd = 150;
        if (camd > 600) camd = 600;
        if (kmil < 1) kmil = 1;
        if (kmil > 30) kmil = 30;
        if (redo) retune();
        if (redo || retitle) set_title(lastfps);

        now = now_ticks();
        dt = (long)(now - last);
        if (dt < 0 || dt > 25) dt = 1;
        last = now;
        if (!paused) {
#if TIME_COMPENSATED
            long vb = pal ? dt : (dt * 6 + 4) / 5;                     /* vertical blanks elapsed */
            if (vb < 1) vb = 1;
            angle += (long)step * vb;
#else
            angle += step;
#endif
            angle &= (1024L << 8) - 1;
        }
        draw_frame((int)((angle >> 8) & 1023));
        frames++;
        if ((long)(now - mark) >= 100) {                               /* every 2 s */
            lastfps = frames * 500 / (int)(now - mark);        /* tenths of a frame per second */
            set_title(lastfps);
            frames = 0; mark = now;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    int rc = 20;
    out = Output();
    if (argc > 1) {
        const char *a = argv[1];
        if ((a[0] & ~0x20) == 'R' && (a[1] & ~0x20) == 'E')
            return report();
        if ((a[0] & ~0x20) == 'B' && (a[1] & ~0x20) == 'E') {
            int n = GRID_N, full = 0, k;
            if (argc > 2) {                             /* BENCH [n] [F] */
                const char *b = argv[2];
                int v = 0;
                while (*b >= '0' && *b <= '9') v = v * 10 + (*b++ - '0');
                if (v >= 6 && v <= MAXGRID) n = v;
                for (k = 2; k < argc; k++)
                    if ((argv[k][0] & ~0x20) == 'F') full = 1;
            }
            return bench(n, full);
        }
        if ((a[0] & ~0x20) == 'L' && (a[1] & ~0x20) == 'I')
            return linetest();
        puts_out("Saddle 1.0 - (c) 2026 Desert Palms Software. Freeware.\nUsage: saddle [REPORT|BENCH [n] [F]|LINETEST]\n"
                 "Keys: Esc/Q quit, Space pause, +/- grid, Up/Down tilt, [ ] distance, J/K curvature, G shade, S surface, O opaque\n");
        return 5;
    }
    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 33);
    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 33);
    if (!IntuitionBase || !GfxBase) goto out;
    if (!open_display()) goto out;
    if (run()) rc = 0;
out:
    close_display();
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    return rc;
}
