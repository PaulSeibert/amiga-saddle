/* Saddle: mesh, rotation, projection and line drawing. Pure C (no Amiga headers) so the
 * host test compiles it too. Integer maths only. */
#ifndef MESH_H
#define MESH_H

/* ---- tunables (see docs/SPEC.md; "verify" = tune against the original demo) ---- */
#define H_WORLD       100    /* surface half-width in world units */                         /* verify */
#define K_MIL         6      /* A * 1000: z = A*(x*x - y*y), A = 0.006, edge-midpoint height +-A*H*H = +-60. Tune 4..8 */ /* verify */
#define GRID_N        18     /* quads per side; spec says 16..20 plausible, captures look denser */ /* verify */
#define MAXGRID       40
#define TILT_DEFAULT  85     /* pitch, 1024 units per circle (85 = about 30 degrees; frame analysis says 57..85) */ /* verify */
#define D_DEFAULT     350    /* camera distance in world units */                              /* verify */
#define SIZE_PCT      60     /* mesh fills about this % of the drawing height */                /* verify */
#define TURN_SECONDS_X100 1550 /* one full 360 degree turn in 15.5 s: the saddle looks the same after 180 degrees,
                                  so the 7.75 s "visible turn" of the original is a half turn */ /* verify */
#define STEP_PAL      338    /* 1024*256/(15.5*50), Q8 angle units per vertical blank (676 if 7.75 s is a full turn) */
#define STEP_NTSC     282    /* 1024*256/(15.5*60) (564 if 7.75 s is a full turn) */

typedef unsigned char  u8;
typedef short          s16;

typedef struct {
    int n;                                   /* quads per side */
    int nv;                                  /* (n+1)^2 vertices */
    int tilt, d, kmil;                       /* pitch (1024/turn), camera distance, K*1000 */
    int pixq8;                               /* pixels per world unit at z = 0, 8.8 */
    int cx, cy;                              /* screen centre in the drawing area */
    s16 xs[MAXGRID + 1], ys[MAXGRID + 1];    /* grid coordinates, Q3 world units */
    s16 zz[(MAXGRID + 1) * (MAXGRID + 1)];   /* surface height, Q3 */
    s16 sx[(MAXGRID + 1) * (MAXGRID + 1)];   /* projected vertices */
    s16 sy[(MAXGRID + 1) * (MAXGRID + 1)];
    u8  ok[(MAXGRID + 1) * (MAXGRID + 1)];   /* 0 when behind the camera */
} Mesh;

extern const short sintab[1024];             /* sin, scale 1024 (tools/mksin.py) */

/* The surface z = A*(x*x - y*y), z is the height (the vertical axis on screen). Q3 in, Q3 out; kmil = A*1000. */
long surface_z(long x8, long y8, int kmil);

void mesh_setup(Mesh *m, int n, int tilt, int d, int kmil, int w, int h);   /* w,h = drawing area */
void mesh_project(Mesh *m, int yaw);                              /* yaw: 0..1023 */
int  mesh_edge_count(const Mesh *m);                              /* 2*n*(n+1) */
/* Draw every edge once (right then down neighbour) into a 1-bitplane buffer. Returns segments drawn. */
int  mesh_draw(const Mesh *m, u8 *plane, int bpr, int w, int h);
/* FNV-1a over a byte block (the bench checksum; the same on the PC and the Amiga). */
unsigned long fnv_bytes(const u8 *p, long n, unsigned long h);
/* Bresenham with exact per-pixel clipping. */
void line_draw(u8 *plane, int bpr, int w, int h, int x0, int y0, int x1, int y1);

#endif
