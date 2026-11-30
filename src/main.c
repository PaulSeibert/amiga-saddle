/* Saddle 1.0: a rotating hyperbolic paraboloid (z = A*(x*x - y*y)) as a green wireframe, after a classic
 * AT&T UNIX PC demo. AmigaOS 1.3+ (V33), 68000, no FPU. (c) 2026 Desert Palms Software. Freeware.
 *   saddle           window on a custom 1-bitplane screen
 *   saddle REPORT    print the constants (vertices, edges, steps)
 *   saddle BENCH     headless timing + frame checksum (must equal tests/run_host_test.sh)
 * Keys: Esc/Q/click/close gadget quit, Space pause, +/- grid, Up/Down tilt, [ ] camera distance, J/K curvature, G green shade. */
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

#define TIME_COMPENSATED 1        /* 1: angle advances by the vertical blanks elapsed (7.75 s/turn at any fps);
                                     0: the same step per drawn frame (spec, literal) */
#define SHOW_CAPTION     1        /* the reference frames have a caption under the plot */
#define GREEN_BRIGHT     0x0F0    /* verify */
#define GREEN_DARK       0x0A0    /* verify */

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;

static const char version[] __attribute__((used)) =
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
    return 0;
}

static int bench(void)
{
    static Mesh m;
    static struct BitMap bm;
    PLANEPTR pl;
    int f, bpr;
    unsigned long sum = 2166136261UL;
    ULONG t0;
    char b[96]; int k;

    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 33);
    if (!GfxBase) return 20;
    InitBitMap(&bm, 1, 320, 232);
    if (!(pl = AllocRaster(320, 232))) return 20;
    bm.Planes[0] = pl;
    bpr = bm.BytesPerRow;
    mesh_setup(&m, GRID_N, TILT_DEFAULT, D_DEFAULT, K_MIL, 320, 232);

    for (f = 0; f < 40; f++) {                         /* checksum pass */
        BltClear(pl, (ULONG)bpr * 232, 1);
        mesh_project(&m, f * 25);
        mesh_draw(&m, pl, bpr, 320, 232);
        sum = fnv_bytes(pl, (long)bpr * 232, sum);
    }
    k = fmt_str(b, "checksum 320x232 40 frames: ");
    k += fmt_hex(b + k, sum); b[k++] = '\n'; b[k] = 0;
    puts_out(b);

    t0 = now_ticks();                                   /* project only */
    for (f = 0; f < 40; f++)
        mesh_project(&m, f * 25);
    line_out("project x40 ticks: ", (long)(now_ticks() - t0));

    t0 = now_ticks();                                   /* draw only (no clear) */
    for (f = 0; f < 40; f++)
        mesh_draw(&m, pl, bpr, 320, 232);
    line_out("draw x40 ticks: ", (long)(now_ticks() - t0));

    t0 = now_ticks();                                   /* a whole frame */
    for (f = 0; f < 40; f++) {
        BltClear(pl, (ULONG)bpr * 232, 1);
        mesh_project(&m, f * 25);
        mesh_draw(&m, pl, bpr, 320, 232);
    }
    line_out("frame x40 ticks: ", (long)(now_ticks() - t0));

    FreeRaster(pl, 320, 232);
    CloseLibrary((struct Library *)GfxBase);
    return 0;
}

/* ---------------------------------------------------------------- display and loop */
static struct Screen *scr;
static struct Window *win;
static struct BitMap bm;
static struct RastPort orp;
static PLANEPTR plane;
static Mesh mesh;
static int iw, ih, bpr, bl, bt, scrh;
static int grid = GRID_N, tilt = TILT_DEFAULT, camd = D_DEFAULT, kmil = K_MIL, bright = 1;
static char titlebuf[80];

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
    InitRastPort(&orp);
    orp.BitMap = &bm;
    SetAPen(&orp, 1);
    return 1;
}

static void retune(void)
{
    mesh_setup(&mesh, grid, tilt, camd, kmil, iw, ih);
}

static void set_title(int fps)
{
    int k = fmt_str(titlebuf, "Hyperbolic Paraboloid  ");
    k += fmt_int(titlebuf + k, mesh.n); titlebuf[k++] = 'x';
    k += fmt_int(titlebuf + k, mesh.n);
    k += fmt_str(titlebuf + k, " tilt "); k += fmt_int(titlebuf + k, tilt);
    k += fmt_str(titlebuf + k, " D "); k += fmt_int(titlebuf + k, camd);
    k += fmt_str(titlebuf + k, " A "); k += fmt_int(titlebuf + k, kmil);
    k += fmt_str(titlebuf + k, "  "); k += fmt_int(titlebuf + k, fps);
    fmt_str(titlebuf + k, " fps");
    SetWindowTitles(win, (UBYTE *)titlebuf, (UBYTE *)-1);
}

static void draw_frame(int yaw)
{
    BltClear(plane, (ULONG)bpr * ih, 1);
    mesh_project(&mesh, yaw);
    mesh_draw(&mesh, plane, bpr, iw, ih);
#if SHOW_CAPTION
    Move(&orp, 6, ih - 4);
    Text(&orp, (STRPTR)"HYPERBOLIC PARABOLOID", 21);
#endif
    WaitTOF();
    BltBitMapRastPort(&bm, 0, 0, win->RPort, bl, bt, iw, ih, 0xC0);
}

static int run(void)
{
    int running = 1, paused = 0, frames = 0, pal = is_pal();
    long angle = 0;                                    /* Q8, 1024 units per turn */
    ULONG last = now_ticks(), mark = last;
    int step = pal ? STEP_PAL : STEP_NTSC;

    retune();
    while (running) {
        struct IntuiMessage *msg;
        ULONG now;
        long dt;
        int redo = 0;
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
            set_title(frames * 50 / (int)(now - mark));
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
        if ((a[0] & ~0x20) == 'B' && (a[1] & ~0x20) == 'E')
            return bench();
        puts_out("Saddle 1.0 - (c) 2026 Desert Palms Software. Freeware.\nUsage: saddle [REPORT|BENCH]\n"
                 "Keys: Esc/Q quit, Space pause, +/- grid, Up/Down tilt, [ ] distance, J/K curvature, G shade\n");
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
