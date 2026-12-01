/* Saddle: mesh, rotation, projection and line drawing. Pure C (no Amiga headers) so the
 * host test compiles it too. Integer maths only. */
#ifndef MESH_H
#define MESH_H

/* ---- tunables (see docs/SPEC.md; "verify" = tune against the original demo) ---- */
#define H_WORLD       100    /* surface half-width in world units */                         /* verify */
#define K_MIL         6      /* A * 1000: z = A*(x*x - y*y), A = 0.006, edge-midpoint height +-A*H*H = +-60. Tune 4..8 */ /* verify */
#define GRID_N        24     /* quads per side (Paul's target look is 40x40; the spec said 16..20, 24 and 18 are faster) */ /* verify */
#define SURF_DEFAULT  4      /* start surface: a flat sheet draped over an X */
#define OPAQUE_DEFAULT 1     /* 1: hidden lines removed (key O toggles), 0: see-through */
#define OQ_MAXW       320    /* widest drawing area the opaque horizon handles */
#define OQ_COLS       (OQ_MAXW + 16)   /* hull array length: the assembly copies 14 columns at a time and may overrun by 13 */
#define MAXGRID       40
#define TILT_DEFAULT  69     /* pitch, 1024 units per circle (69 = about 24 degrees; Up once = 77; earlier reading 57..85) */ /* verify */
#define D_DEFAULT     350    /* camera distance in world units */                              /* verify */
#define YAW_START     0      /* opening yaw, 1024 units per turn (the demo spins, so this only picks the first view) */ /* verify */
#define SIZE_PCT      60     /* mesh fills about this % of the drawing height */                /* verify */
#define TURN_SECONDS_X100 1550 /* one full 360 degree turn in 15.5 s: the saddle looks the same after 180 degrees,
                                  so the 7.75 s "visible turn" of the original is a half turn */ /* verify */
#define STEP_PAL      338    /* 1024*256/(15.5*50), Q8 angle units per vertical blank (676 if 7.75 s is a full turn) */
#define STEP_NTSC     282    /* 1024*256/(15.5*60) (564 if 7.75 s is a full turn) */

typedef unsigned char  u8;
typedef short          s16;

#define MAXV          ((MAXGRID + 1) * (MAXGRID + 1))
#define MAXEDGES      (2 * MAXGRID * (MAXGRID + 1))
#define KTAB_MAX      6144   /* entries of the perspective-divide table (project.s) */

/* Argument block of project.s (the field offsets are equates there; tests/asm_test.c checks them). Filled by C on every call. */
typedef struct {
    const s16 *xs, *ys;      /*  0,  4 grid coordinates */
    long *arec, *brec;       /*  8, 12 scratch: per column 3 longs (x,y,z contributions << 6), per row 3 longs */
    const long *zc;          /* 16     per vertex 2 longs: (z*M11)<<6, (z*M21)<<6 */
    s16 *sx, *sy;            /* 20, 24 outputs */
    u8 *ok;                  /* 28 */
    const s16 *ktab;         /* 32     kbase/den indexed by Z (entry of Z = 0), or 0: use the divs loop */
    long n, cx, cy, w, h;    /* 36 .. 52 */
    long kbase, d8;          /* 56, 60 */
    long m00, m02, m10, m12, m20, m22;   /* 64 .. 84 yaw/pitch matrix (low words) */
    long outside;            /* 88     out: a vertex behind the camera or outside 0..w-1 x 0..h-1 */
    long nocheck;            /* 92     in: C proved every vertex lands inside the window (table loop without the window test) */
} ProjArgs;

typedef struct {
    int n;                                   /* quads per side */
    int nv;                                  /* (n+1)^2 vertices */
    int tilt, d, kmil;                       /* pitch (1024/turn), camera distance, K*1000 */
    int pixq8;                               /* pixels per world unit at z = 0, 8.8 */
    int cx, cy;                              /* screen centre in the drawing area */
    int w, h;                                /* drawing area (the clip rectangle) */
    int outside;                             /* set by mesh_project: some vertex is behind the camera or outside the area */
    int nedges;                              /* 2*n*(n+1) */
    int xmax, zmax;                          /* largest |x| (= |y|) and |z| of the grid, Q3 */
    int zb;                                  /* >0: perspective table valid for |Z| <= zb (no vertex can be behind the camera) */
    s16 xs[MAXGRID + 1], ys[MAXGRID + 1];    /* grid coordinates, Q3 world units */
    s16 zz[MAXV];                            /* surface height, Q3 */
    s16 sx[MAXV];                            /* projected vertices */
    s16 sy[MAXV];
    u8  ok[MAXV];                            /* 0 when behind the camera */
    /* prepared by mesh_setup for the 68000 code */
    long zc[2 * MAXV];                       /* (z*cos tilt)<<6 and (z*-sin tilt)<<6 per vertex */
    long arec[3 * (MAXGRID + 1)], brec[3 * (MAXGRID + 1)];
    s16 ktab[KTAB_MAX];                      /* perspective divide: index Z + zb */
    s16 edges[2 * MAXEDGES + 2];             /* (byte offset of vertex a, of vertex b) in draw order; ends with -1 */
    /* opaque mode (docs/SPEC.md, milestone 3) */
    s16 olist[2 * MAXEDGES + MAXGRID + 3];   /* edges strip by strip, near to far: (a,b) byte offsets, -2 ends a strip, -1 the list */
    int oorient;                             /* orientation olist was built for (-1: none) */
    s16 hz[4 * OQ_COLS];                     /* per column hull: T, B (the picture so far), Tn, Bn (the strip being drawn), OQ_COLS each */
    ProjArgs pa;
} Mesh;

extern const short sintab[1024];             /* sin, scale 1024 (tools/mksin.py) */

/* The surface z = A*(x*x - y*y), z is the height (the vertical axis on screen). Q3 in, Q3 out; kmil = A*1000. */
long surface_z(long x8, long y8, int kmil);
/* Which surface surface_z computes (set before mesh_setup). 0 = the saddle above (the default, what the tests use);
 * 1 = crossed double saddle sin(pi x) sin(pi y); 2 = central peak with a ring valley and rim (Capture5);
 * 3 = the rimmed bowl upside down, cos(pi x)+cos(pi y): central dome, drooping corners (Capture4 flipped). 4 = a flat sheet draped over an X: 1 - 2*((x^2-y^2)/H^2)^2 (high along both diagonals, sagging at the edge middles). Amplitude = kmil*80 in Q3 for every surface. */
#define NSURF 5
extern int mesh_surface;
extern const char *const surface_name[NSURF];

/* ---- opaque mode: hidden lines removed (docs/SPEC.md, milestone 3). Pure C reference; src/opaque.s must equal it. ---- */
/* Orientation 0..3 for a yaw: bit 0 = the strips are columns of constant x (else rows of constant y), bit 1 = the near row has the
 * highest index. Chosen from the depth gradient (M20, M22) of the yaw/pitch matrix. */
int  mesh_orient(const Mesh *m, int yaw);
/* Fill m->olist for an orientation (edges strip by strip, near strip first). */
void mesh_build_olist(Mesh *m, int orient);
/* The reference renderer, one frame into a cleared 1-bitplane buffer: draws m->olist (build it first). A pixel is set when
 * y <= T[x] or y >= B[x] of the hull at the start of its strip; see the spec. Returns the number of edges walked. */
int  mesh_opaque_c(Mesh *m, u8 *plane, int bpr, int w, int h);
/* orientation for yaw, list rebuilt when it changed, then mesh_opaque_c */
int  mesh_draw_opaque_c(Mesh *m, int yaw, u8 *plane, int bpr, int w, int h);
int  mesh_prepare_opaque(Mesh *m, int yaw);                       /* builds the list for yaw when needed; returns the orientation */
extern int mesh_force_c_project;                                  /* tests: 1 makes mesh_project use the C reference */

void mesh_setup(Mesh *m, int n, int tilt, int d, int kmil, int w, int h);   /* w,h = drawing area */
void mesh_project(Mesh *m, int yaw);                              /* yaw: 0..1023; project.s when USE_ASM_PROJECT, else C */
void mesh_project_c(Mesh *m, int yaw);                            /* the C reference (output of project.s must equal it) */
void mesh_project_asm(Mesh *m, int yaw);                          /* project.s through its argument block (USE_ASM_PROJECT) */
int  mesh_edge_count(const Mesh *m);                              /* 2*n*(n+1) */
/* Draw every edge once (right then down neighbour) into a 1-bitplane buffer. Returns segments drawn. */
int  mesh_draw(const Mesh *m, u8 *plane, int bpr, int w, int h);
/* FNV-1a over a byte block (the bench checksum; the same on the PC and the Amiga). */
unsigned long fnv_bytes(const u8 *p, long n, unsigned long h);
/* Bresenham with exact per-pixel clipping. */
void line_draw(u8 *plane, int bpr, int w, int h, int x0, int y0, int x1, int y1);

/* Blitter line mode (docs/SPEC.md, milestone 2). The register values for the line (x0,y0)-(x1,y1) so that the blitter
 * sets exactly the pixels line_draw() sets. con0 includes the start bit (x0 & 15) in bits 15..12 and USEA|USEC|USED with
 * minterm D = A or C; the start address (y0*bpr + (x0>>3 & ~1)) is the caller's. */
typedef struct { unsigned short con0, con1, aptl, bmod, amod, size; } BlitParams;
void line_params(int x0, int y0, int x1, int y1, BlitParams *p);

#endif
