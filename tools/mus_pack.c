/* Packs music for the cartridge: a predictor for every 24 samples (the idea of the SNES's sound chip) and 1 to 4 bits a sample,
   whichever the ear needs there. src/mix.s mus_frame unpacks it; `lev` and the loop at the end do exactly the same.
   mus_pack in.raw out.bin <bits a sample, or -noise heard> [preview.raw [cuts.txt]]      in: 16-bit mono at 15768 Hz, whole 264-sample frames
   out: 16 pairs of s16 coefficients (/ 64), then frame after frame: 3 bytes with the bits of its 11 blocks (2 bits each, less 1,
   block 0 lowest), 11 heads (predictor << 4 | shift), then for each block 3 groups of 8 samples, `bits` bytes a group, first
   sample in the highest bits of the first byte. cuts.txt: frame numbers whose place and predictor state are printed ("@ frame offset s1 s2"). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define FR 264
#define BL 24
#define NP 16
#define BEAM 4
#define OR 8
static int co[NP][2];
static inline int lev(int q, int bits, int sh) { return bits == 4 ? q << sh : (2 * q + 1) << sh; }      /* q: signed */
typedef struct { int s1, s2; double err; float m[OR], w[OR]; signed char n[BL]; signed char p, sh, bits, from; } St;
static float (*lpa)[OR], (*lpb)[OR]; static double *wgt;

static double block(const short *x, St *st, int p, int sh, int bits, const float *A, const float *B, double wt, double lim)
{
    int s1 = st->s1, s2 = st->s2, hi = (1 << (bits - 1)) - 1, lo = -hi - 1; double e = 0; float *m = st->m, *w = st->w;
    for (int i = 0; i < BL; i++) {
        int pr = (s1 * co[p][0] + s2 * co[p][1]) >> 6; float c = 0;
        for (int k = 0; k < OR; k++) c += A[k] * m[k] + B[k] * w[k];                   /* what the ear still has of the errors before */
        float want = x[i] - pr + c;                                                    /* error that sounds best: err = -c */
        int q = bits == 4 ? (int)floorf(want / (1 << sh) + .5f) : (int)floorf(want / (2 << sh));
        if (q > hi) q = hi; if (q < lo) q = lo;
        int s = pr + lev(q, bits, sh); if (s > 32500 || s < -32700) return 1e30;     /* room for the rounding the player carries on */
        float d = x[i] - s, y = d + c; e += y * y * wt; if (e > lim) return 1e30;
        memmove(m + 1, m, (OR - 1) * 4); m[0] = d; memmove(w + 1, w, (OR - 1) * 4); w[0] = y;
        st->n[i] = (signed char)q; s2 = s1; s1 = s;
    }
    st->s1 = s1; st->s2 = s2; return e;
}
static void fit(const short *x, int n)
{   /* the 16 predictors that suit this song: k-means over the best pair of every block */
    int nb = n / BL; double (*R)[5] = malloc(sizeof(double) * 5 * nb), c[NP][2];
    for (int b = 0; b < nb; b++) {
        double r00 = 1, r01 = 0, r11 = 1, r0 = 0, r1 = 0;
        for (int i = -4; i < BL + 4; i++) { int k = b * BL + i; if (k < 2 || k >= n) continue; double a = x[k - 1], d = x[k - 2], y = x[k]; r00 += a * a; r01 += a * d; r11 += d * d; r0 += y * a; r1 += y * d; }
        double e = r00 + 1; R[b][0] = r00 / e; R[b][1] = r01 / e; R[b][2] = r11 / e; R[b][3] = r0 / e; R[b][4] = r1 / e;
    }
    static const double init[NP][2] = { {0,0},{.6,0},{.9,0},{.98,0},{1.2,-.3},{1.4,-.5},{1.5,-.6},{1.6,-.7},{1.7,-.8},{1.8,-.85},{1.85,-.9},{1.9,-.93},{1.3,-.6},{1.0,-.4},{.5,-.4},{1.94,-.96} };
    memcpy(c, init, sizeof c);
    for (int it = 0; it < 40; it++) {
        double S[NP][5] = {{0}};
        for (int b = 0; b < nb; b++) {
            int best = 0; double be = 1e30;
            for (int p = 0; p < NP; p++) { double *r = R[b], a = c[p][0], d = c[p][1], e = a * a * r[0] + 2 * a * d * r[1] + d * d * r[2] - 2 * a * r[3] - 2 * d * r[4]; if (e < be) { be = e; best = p; } }
            double w = 1 / (be + 1.02); for (int j = 0; j < 5; j++) S[best][j] += R[b][j] * w;
        }
        for (int p = 1; p < NP; p++) { double D = S[p][0] * S[p][2] - S[p][1] * S[p][1]; if (S[p][0] < 1e-6 || D < 1e-9) continue;
            c[p][0] = (S[p][3] * S[p][2] - S[p][4] * S[p][1]) / D; c[p][1] = (S[p][4] * S[p][0] - S[p][3] * S[p][1]) / D; }
    }
    for (int p = 0; p < NP; p++) for (int j = 0; j < 2; j++) { int v = (int)lrint(c[p][j] * 64); if (v > 126) v = 126; if (v < -126) v = -126; co[p][j] = v; }
    free(R);
}
static void ear(const short *x, int n)
{   /* noise may follow the music's own spectrum and level: weighting filter A(z/.9)/A(z/.6) a frame, and one weight */
    int nf = n / FR; lpa = calloc(nf, sizeof *lpa); lpb = calloc(nf, sizeof *lpb); wgt = calloc(nf, sizeof(double)); double *P = calloc(nf, sizeof(double));
    for (int f = 0; f < nf; f++) {
        double r[OR + 1] = {0}, a[OR + 1] = {1}, v[FR * 3];
        for (int i = 0; i < FR * 3; i++) { int k = f * FR - FR + i; v[i] = (k < 0 || k >= n ? 0 : x[k]) * (.5 - .5 * cos(6.283185 * (i + .5) / (FR * 3))); }
        for (int k = 0; k <= OR; k++) for (int i = k; i < FR * 3; i++) r[k] += v[i] * v[i - k];
        r[0] = r[0] * 1.0005 + 100; double e = r[0];
        for (int i = 1; i <= OR; i++) { double k = r[i]; for (int j = 1; j < i; j++) k += a[j] * r[i - j]; k = -k / e; double t[OR + 1]; memcpy(t, a, sizeof t); for (int j = 1; j < i; j++) a[j] = t[j] + k * t[i - j]; a[i] = k; e *= 1 - k * k; }
        double g = 1, h = 1; for (int i = 0; i < OR; i++) { g *= .9; h *= .6; lpa[f][i] = a[i + 1] * g; lpb[f][i] = -a[i + 1] * h; }
        P[f] = e / (FR * 1.125) + 30;
    }
    double s = P[0]; for (int f = 0; f < nf; f++) { s = P[f] > s ? P[f] : s * .75 + P[f] * .25; wgt[f] = 1 / pow(s, .85); }   /* masking dies away */
    s = P[nf - 1]; for (int f = nf - 1; f >= 0; f--) wgt[f] *= 1; free(P); (void)s;
}
static int cmp(const void *a, const void *b) { double d = *(double *)a - *(double *)b; return d < 0 ? -1 : d > 0; }
int main(int ac, char **av)
{
    FILE *f = fopen(av[1], "rb"); if (!f) return 1; fseek(f, 0, 2); int n = ftell(f) / 2 / FR * FR; rewind(f); double goal = atof(av[3]);
    short *x = malloc(n * 2); if (fread(x, 2, n, f) != (size_t)n) return 1; fclose(f);
    fit(x, n); ear(x, n);
    int nb = n / BL, bytes = 0; St (*T)[BEAM] = calloc(nb + 1, sizeof *T); int *path = malloc(sizeof(int) * (nb + 1)); double lam = .05, la = 0, lb = 0, nm = 0;
    for (int pass = 0; pass < 7; pass++) {
        int cnt = 1; memset(T[0], 0, sizeof T[0]);
        for (int b = 0; b < nb; b++) {
            St *cur = T[b], *nx = T[b + 1]; int k = 0; const short *y = x + b * BL; int fr = b / 11;
            struct { double e; int p; } O[NP];
            for (int p = 0; p < NP; p++) { double e = 0; for (int i = 0; i < BL; i++) { int a = b * BL + i > 0 ? y[i - 1] : 0, d = b * BL + i > 1 ? y[i - 2] : 0; double z = y[i] - ((a * co[p][0] + d * co[p][1]) >> 6); e += z * z; } O[p].e = e; O[p].p = p; }
            qsort(O, NP, sizeof O[0], cmp);
            for (int bits = 1; bits <= 4; bits++) for (int o = 0; o < 4; o++) {
                double rms = sqrt(O[o].e / BL) + .5; static const double sc[5] = { 0, .75, .5, .27, .30 }; int c = (int)lrint(log2(rms * sc[bits]));
                for (int sh = c - 1; sh <= c + 1 + (bits == 4); sh++) {
                    if (sh < 0 || sh > 13) { if (!(sh < 0 && sh == c + 1)) continue; }
                    int S = sh < 0 ? 0 : sh;
                    for (int j = 0; j < cnt; j++) {
                        St t = cur[j]; double base = t.err + lam * bits * BL, lim = k == BEAM ? nx[BEAM - 1].err - base : 1e29; if (lim <= 0) continue;
                        double e = block(y, &t, O[o].p, S, bits, lpa[fr], lpb[fr], wgt[fr], lim); if (e >= 1e29) continue;
                        t.err = base + e; t.p = O[o].p; t.sh = S; t.bits = bits; t.from = j;
                        int at = k < BEAM ? k++ : BEAM - 1; nx[at] = t;
                        for (; at && nx[at].err < nx[at-1].err; at--) { St z = nx[at]; nx[at] = nx[at-1]; nx[at-1] = z; }
                    }
                }
            }
            if (!k) { fprintf(stderr, "no way through block %d\n", b); return 1; } cnt = k;
        }
        path[nb] = 0; int tot = 0; for (int b = nb; b > 0; b--) { tot += T[b][path[b]].bits; path[b - 1] = T[b][path[b]].from; }
        double br = (double)tot / nb; bytes = nb / 11 * 14 + tot * 3;
        nm = (T[nb][0].err - lam * BL * (double)tot) / n;                                  /* noise as the ear weighs it, all told */
        int many = goal > 0 ? br > goal : br > 3.4 || (br > 2.1 && nm < -goal);            /* goal < 0: that much noise, whatever it takes */
        if (goal > 0 ? fabs(br - goal) < .015 : fabs(nm / -goal - 1) < .04) break;
        if (many) la = lam; else lb = lam; lam = la && lb ? sqrt(la * lb) : many ? lam * 2.5 : lam / 2.5;
    }
    unsigned char *o = calloc(bytes + 16, 1), *w = o; int *at = malloc(sizeof(int) * (nb / 11 + 1)), *st = malloc(sizeof(int) * 2 * (nb / 11 + 1));
    short *pv = malloc(n * 2); int s1 = 0, s2 = 0; double se = 0, ss = 1; int hist[5] = {0};
    for (int fr = 0; fr < nb / 11; fr++) {
        unsigned char *h = w; at[fr] = w - o; st[fr * 2] = s1; st[fr * 2 + 1] = s2; w += 14; int map = 0;
        for (int bi = 0; bi < 11; bi++) {
            int b = fr * 11 + bi; St *t = &T[b + 1][path[b + 1]]; map |= (t->bits - 1) << (bi * 2); h[3 + bi] = (unsigned char)(t->p << 4 | t->sh); hist[t->bits]++;
            for (int g = 0; g < 3; g++) { unsigned v = 0; for (int i = 0; i < 8; i++) v = v << t->bits | (t->n[g * 8 + i] & ((1u << t->bits) - 1)); for (int i = t->bits - 1; i >= 0; i--) *w++ = v >> (i * 8); }
            for (int i = 0; i < BL; i++) { int s = ((s1 * co[t->p][0] + s2 * co[t->p][1]) >> 6) + lev(t->n[i], t->bits, t->sh), k = b * BL + i; s2 = s1; s1 = s; pv[k] = (short)s; double d = s - x[k]; se += d * d; ss += (double)x[k] * x[k]; }
        }
        h[0] = map; h[1] = map >> 8; h[2] = map >> 16;
    }
    f = fopen(av[2], "wb"); for (int p = 0; p < NP; p++) { short h[2] = { co[p][0], co[p][1] }; fwrite(h, 2, 2, f); } fwrite(o, 1, w - o, f); fclose(f);
    if (ac > 4) { f = fopen(av[4], "wb"); fwrite(pv, 2, n, f); fclose(f); }
    if (ac > 5 && (f = fopen(av[5], "r"))) { int c; while (fscanf(f, "%d", &c) == 1) if (c >= 0 && c < nb / 11) printf("@ %d %d %d %d\n", c, at[c] + 64, st[c * 2], st[c * 2 + 1]); fclose(f); }
    printf("%s: %d frames, %d bytes, %.2f bits (%d/%d/%d/%d%%), signal to noise %.1f dB, heard noise %.4f\n", av[1], n / FR, (int)(w - o) + 64, (w - o - nb / 11 * 14) * 8. / n,
           hist[1] * 100 / nb, hist[2] * 100 / nb, hist[3] * 100 / nb, hist[4] * 100 / nb, 10 * log10(ss / (se + 1)), nm);
    return 0;
}
