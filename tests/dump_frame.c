/* Dev tool: render frames on the host and write them as PBM files (see-through next to opaque), to look at them.
 *   build/dump_frame out_prefix yaw [yaw ...]       (uses GRID_N, surface SURF_DEFAULT, tilt/D defaults; env SADDLE_N / SADDLE_SURF override) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/mesh.h"

#define W 320
#define H 232
#define BPR 40

int main(int argc, char **argv)
{
    static Mesh m;
    static u8 a[BPR * H], b[BPR * H];
    int i, n = getenv("SADDLE_N") ? atoi(getenv("SADDLE_N")) : GRID_N;
    mesh_surface = getenv("SADDLE_SURF") ? atoi(getenv("SADDLE_SURF")) : SURF_DEFAULT;
    mesh_setup(&m, n, TILT_DEFAULT, D_DEFAULT, K_MIL, W, H);
    for (i = 2; i < argc; i++) {
        int yaw = atoi(argv[i]), x, y;
        char name[256];
        FILE *f;
        mesh_project_c(&m, yaw);
        memset(a, 0, sizeof a); memset(b, 0, sizeof b);
        mesh_draw(&m, a, BPR, W, H);
        mesh_draw_opaque_c(&m, yaw, b, BPR, W, H);
        sprintf(name, "%s-%d.pbm", argv[1], yaw);
        f = fopen(name, "wb");
        fprintf(f, "P4\n%d %d\n", 2 * W + 8, H);
        for (y = 0; y < H; y++) {
            u8 row[2 * BPR + 1];
            memset(row, 0, sizeof row);
            for (x = 0; x < W; x++) {
                if ((a[y * BPR + (x >> 3)] >> (7 - (x & 7))) & 1) { int xx = x; row[xx >> 3] |= (u8)(0x80 >> (xx & 7)); }
                if ((b[y * BPR + (x >> 3)] >> (7 - (x & 7))) & 1) { int xx = x + W + 8; row[xx >> 3] |= (u8)(0x80 >> (xx & 7)); }
            }
            fwrite(row, 1, (2 * W + 8 + 7) / 8, f);
        }
        fclose(f);
    }
    return 0;
}
