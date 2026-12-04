/* Triangle rasteriser for car meshes (next version). Orthographic camera identical to sprites_sdf.render().
   usage: raster tris.bin views.txt out.bin
   tris.bin : int32 n, then n * 9 float32 (model-frame vertices, metres; x forward, y left, z up)
   views.txt: one view per line: yaw elev s w rows_up rows_down
              (the first view is the camera; any further views are light directions for shadow maps)
   out.bin  : per view: H*W int32 tri (-1 = empty), H*W float32 b1, H*W float32 b2, H*W float32 depth */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static void raster(const float *t, int n, double yaw, double elev, double s, int W, int up, int dn, FILE *out)
{
    int H = up + dn;
    double ce = cos(elev), se = sin(elev);
    double d[3] = { ce, 0, -se }, rt[3] = { 0, -1, 0 }, uv[3] = { se, 0, ce };
    double cy = cos(-yaw), sy = sin(-yaw);
    int *tri = malloc(sizeof(int) * W * H); float *b1 = malloc(4 * W * H), *b2 = malloc(4 * W * H), *zb = malloc(4 * W * H);
    for (int i = 0; i < W * H; i++) { tri[i] = -1; zb[i] = 1e9f; b1[i] = b2[i] = 0; }
    for (int k = 0; k < n; k++) {
        double X[3], Y[3], Z[3];
        for (int v = 0; v < 3; v++) {
            double mx = t[k * 9 + v * 3], my = t[k * 9 + v * 3 + 1], mz = t[k * 9 + v * 3 + 2];
            double px = cy * mx + sy * my, py = -sy * mx + cy * my, pz = mz;
            double a = px * rt[0] + py * rt[1] + pz * rt[2], b = px * uv[0] + py * uv[1] + pz * uv[2], c = px * d[0] + py * d[1] + pz * d[2];
            X[v] = a / s + W / 2.0 - 0.5; Y[v] = up - 0.5 - b / s; Z[v] = c;
        }
        double area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
        if (fabs(area) < 1e-12) continue;
        int x0 = (int)floor(fmin(X[0], fmin(X[1], X[2]))), x1 = (int)ceil(fmax(X[0], fmax(X[1], X[2])));
        int y0 = (int)floor(fmin(Y[0], fmin(Y[1], Y[2]))), y1 = (int)ceil(fmax(Y[0], fmax(Y[1], Y[2])));
        if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W - 1) x1 = W - 1; if (y1 > H - 1) y1 = H - 1;
        for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            double l1 = ((X[2] - X[0]) * (y - Y[0]) - (Y[2] - Y[0]) * (x - X[0])) / -area;
            double l2 = ((X[1] - X[0]) * (y - Y[0]) - (Y[1] - Y[0]) * (x - X[0])) / area;
            double l0 = 1 - l1 - l2;
            if (l0 < -1e-6 || l1 < -1e-6 || l2 < -1e-6) continue;
            double z = l0 * Z[0] + l1 * Z[1] + l2 * Z[2];
            int i = y * W + x;
            if (z < zb[i]) { zb[i] = (float)z; tri[i] = k; b1[i] = (float)l1; b2[i] = (float)l2; }
        }
    }
    fwrite(tri, 4, W * H, out); fwrite(b1, 4, W * H, out); fwrite(b2, 4, W * H, out); fwrite(zb, 4, W * H, out);
    free(tri); free(b1); free(b2); free(zb);
}

int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb"); int n; if (fread(&n, 4, 1, f) != 1) return 1;
    float *t = malloc(sizeof(float) * 9 * n); if (fread(t, 4, 9 * n, f) != (size_t)(9 * n)) return 1; fclose(f);
    FILE *vf = fopen(argv[2], "r"), *out = fopen(argv[3], "wb");
    double yaw, elev, s; int W, up, dn;
    while (fscanf(vf, "%lf %lf %lf %d %d %d", &yaw, &elev, &s, &W, &up, &dn) == 6) raster(t, n, yaw, elev, s, W, up, dn, out);
    fclose(vf); fclose(out);
    return 0;
}
