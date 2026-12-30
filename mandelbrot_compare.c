/*
 * ============================================================
 *  mandelbrot_compare.c
 *  Runs Serial, Pthreads, and OpenMP Mandelbrot back-to-back
 *  then prints a side-by-side comparison table.
 *
 *  Compile:
 *    gcc mandelbrot_compare.c -o mandelbrot_compare \
 *        -fopenmp -pthread -lm
 *
 *  Run:
 *    ./mandelbrot_compare [width] [height] [maxIter] [threads]
 *
 *  Defaults: 1000 x 1000, 1000 iterations, 4 threads
 * ============================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <pthread.h>
#include <omp.h>

/* ── Mandelbrot viewport ──────────────────────────────────── */
#define XMIN  -2.5
#define XMAX   1.0
#define YMIN  -1.25
#define YMAX   1.25

/* ── ANSI colour codes ────────────────────────────────────── */
#define COL_RESET   "\033[0m"
#define COL_BOLD    "\033[1m"
#define COL_CYAN    "\033[1;36m"
#define COL_YELLOW  "\033[1;33m"
#define COL_GREEN   "\033[1;32m"
#define COL_BLUE    "\033[1;34m"
#define COL_MAGENTA "\033[1;35m"
#define COL_WHITE   "\033[1;37m"
#define COL_GRAY    "\033[0;37m"

/* ── Pixel type ───────────────────────────────────────────── */
typedef struct { unsigned char r, g, b; } Pixel;

/* ── Result record ────────────────────────────────────────── */
typedef struct {
    const char *name;        /* implementation label          */
    double      elapsed;     /* wall-clock seconds            */
    double      mpx_per_s;   /* mega-pixels per second        */
    long long   total_iter;  /* sum of all iterations done    */
    int         threads;     /* threads used (1 for serial)   */
} Result;

/* ═══════════════════════════════════════════════════════════
 *  SHARED HELPERS
 * ═══════════════════════════════════════════════════════════ */

static void colorize(int iter, int maxIter, Pixel *px)
{
    if (iter >= maxIter) { px->r = px->g = px->b = 0; return; }
    double t = (double)iter / maxIter;
    px->r = (unsigned char)(9.0  * (1-t)*t*t*t       * 255);
    px->g = (unsigned char)(15.0 * (1-t)*(1-t)*t*t   * 255);
    px->b = (unsigned char)(8.5  * (1-t)*(1-t)*(1-t)*t * 255);
}

static inline int compute_pixel(double cr, double ci, int maxIter)
{
    double zr = 0.0, zi = 0.0, zr2, zi2;
    int iter = 0;
    while (iter < maxIter) {
        zr2 = zr*zr; zi2 = zi*zi;
        if (zr2 + zi2 > 4.0) break;
        zi = 2.0*zr*zi + ci;
        zr = zr2 - zi2 + cr;
        iter++;
    }
    return iter;
}

static void write_ppm(const char *fn, Pixel *buf, int w, int h)
{
    FILE *fp = fopen(fn, "wb");
    if (!fp) return;
    fprintf(fp, "P6\n%d %d\n255\n", w, h);
    fwrite(buf, sizeof(Pixel), w*h, fp);
    fclose(fp);
}

static double now_sec(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

/* ═══════════════════════════════════════════════════════════
 *  1. SERIAL
 * ═══════════════════════════════════════════════════════════ */

static Result run_serial(int W, int H, int maxIter)
{
    Pixel *buf = (Pixel*)malloc(W * H * sizeof(Pixel));
    long long total = 0;

    double t0 = now_sec();

    for (int y = 0; y < H; y++) {
        double ci = YMIN + y * (YMAX - YMIN) / H;
        for (int x = 0; x < W; x++) {
            double cr = XMIN + x * (XMAX - XMIN) / W;
            int it    = compute_pixel(cr, ci, maxIter);
            total    += it;
            colorize(it, maxIter, &buf[y*W + x]);
        }
    }

    double elapsed = now_sec() - t0;
    write_ppm("out_serial.ppm", buf, W, H);
    free(buf);

    Result r = { "Serial (1 thread)", elapsed,
                 (double)(W*H)/elapsed/1e6, total, 1 };
    return r;
}

/* ═══════════════════════════════════════════════════════════
 *  2. PTHREADS
 * ═══════════════════════════════════════════════════════════ */

typedef struct {
    int        row_start, row_end;
    int        W, H, maxIter;
    Pixel     *buf;
    long long  local_iter;
} TArg;

static void *pthread_worker(void *vp)
{
    TArg *a = (TArg*)vp;
    a->local_iter = 0;
    for (int y = a->row_start; y < a->row_end; y++) {
        double ci = YMIN + y * (YMAX - YMIN) / a->H;
        for (int x = 0; x < a->W; x++) {
            double cr = XMIN + x * (XMAX - XMIN) / a->W;
            int it    = compute_pixel(cr, ci, a->maxIter);
            a->local_iter += it;
            colorize(it, a->maxIter, &a->buf[y * a->W + x]);
        }
    }
    return NULL;
}

static Result run_pthreads(int W, int H, int maxIter, int nthreads)
{
    Pixel     *buf     = (Pixel*)malloc(W * H * sizeof(Pixel));
    pthread_t *threads = (pthread_t*)malloc(nthreads * sizeof(pthread_t));
    TArg      *args    = (TArg*)malloc(nthreads * sizeof(TArg));
    int        rpt     = H / nthreads;

    double t0 = now_sec();

    for (int i = 0; i < nthreads; i++) {
        args[i].row_start  = i * rpt;
        args[i].row_end    = (i == nthreads-1) ? H : (i+1)*rpt;
        args[i].W = W; args[i].H = H; args[i].maxIter = maxIter;
        args[i].buf        = buf;
        args[i].local_iter = 0;
        pthread_create(&threads[i], NULL, pthread_worker, &args[i]);
    }
    long long total = 0;
    for (int i = 0; i < nthreads; i++) {
        pthread_join(threads[i], NULL);
        total += args[i].local_iter;
    }

    double elapsed = now_sec() - t0;
    write_ppm("out_pthread.ppm", buf, W, H);
    free(buf); free(threads); free(args);

    Result r = { "Pthreads (static rows)", elapsed,
                 (double)(W*H)/elapsed/1e6, total, nthreads };
    return r;
}

/* ═══════════════════════════════════════════════════════════
 *  3. OPENMP
 * ═══════════════════════════════════════════════════════════ */

static Result run_openmp(int W, int H, int maxIter, int nthreads)
{
    Pixel    *buf   = (Pixel*)malloc(W * H * sizeof(Pixel));
    long long total = 0;

    omp_set_num_threads(nthreads);
    double t0 = omp_get_wtime();

    #pragma omp parallel for collapse(2) schedule(dynamic,8) reduction(+:total)
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            double cr = XMIN + ((double)x / (W-1)) * (XMAX - XMIN);
            double ci = YMIN + ((double)y / (H-1)) * (YMAX - YMIN);
            int it    = compute_pixel(cr, ci, maxIter);
            total    += it;
            colorize(it, maxIter, &buf[y*W + x]);
        }
    }

    double elapsed = omp_get_wtime() - t0;
    write_ppm("out_openmp.ppm", buf, W, H);
    free(buf);

    Result r = { "OpenMP (dynamic,8)", elapsed,
                 (double)(W*H)/elapsed/1e6, total, nthreads };
    return r;
}

/* ═══════════════════════════════════════════════════════════
 *  TABLE PRINTER
 * ═══════════════════════════════════════════════════════════ */

/* Draw a horizontal rule:  ├─────┼─────┤  or  ┌──┐  or  └──┘  */
static void hline(const char *left, const char *mid, const char *right,
                  int c1, int c2, int c3, int c4, int c5)
{
    printf("%s", left);
    for (int i=0;i<c1+2;i++) printf("─");
    printf("%s", mid);
    for (int i=0;i<c2+2;i++) printf("─");
    printf("%s", mid);
    for (int i=0;i<c3+2;i++) printf("─");
    printf("%s", mid);
    for (int i=0;i<c4+2;i++) printf("─");
    printf("%s", mid);
    for (int i=0;i<c5+2;i++) printf("─");
    printf("%s\n", right);
}

static void print_table(Result *res, int n,
                        int W, int H, int maxIter)
{
    /* Column widths */
    const int C1 = 24;   /* Implementation      */
    const int C2 =  7;   /* Threads             */
    const int C3 = 12;   /* Time (s)            */
    const int C4 = 12;   /* Mpx/s               */
    const int C5 = 12;   /* Speedup             */

    double base = res[0].elapsed;   /* serial is index 0 */

    printf("\n");
    printf(COL_CYAN COL_BOLD
           "  ╔══════════════════════════════════════════════════════════════╗\n"
           "  ║       MANDELBROT BENCHMARK  —  COMPARISON TABLE             ║\n"
           "  ╚══════════════════════════════════════════════════════════════╝\n"
           COL_RESET);
    printf(COL_GRAY "  Resolution: %d × %d   Max iterations: %d   Parallel threads: %d\n"
           COL_RESET "\n", W, H, maxIter, res[1].threads);

    /* Top border */
    hline("  ┌", "┬", "┐", C1, C2, C3, C4, C5);

    /* Header row */
    printf("  │ %-*s │ %-*s │ %-*s │ %-*s │ %-*s │\n",
           C1, COL_WHITE "Implementation"     COL_RESET,
           C2, COL_WHITE "Threads"            COL_RESET,
           C3, COL_WHITE "Time (s)"           COL_RESET,
           C4, COL_WHITE "Mpx / s"            COL_RESET,
           C5, COL_WHITE "Speedup"            COL_RESET);

    /* Sub-border */
    hline("  ├", "┼", "┤", C1, C2, C3, C4, C5);

    /* Data rows */
    const char *row_colors[] = { COL_GRAY, COL_BLUE, COL_GREEN };
    for (int i = 0; i < n; i++) {
        double speedup = base / res[i].elapsed;
        char sp_buf[32];
        if (i == 0) snprintf(sp_buf, sizeof(sp_buf), "1.00× (baseline)");
        else        snprintf(sp_buf, sizeof(sp_buf), "%.2f×", speedup);

        /* Highlight the fastest row */
        int   fastest = 1;
        for (int j = 0; j < n; j++)
            if (res[j].elapsed < res[i].elapsed) { fastest = 0; break; }

        const char *rc = row_colors[i < 3 ? i : 2];

        printf("  │ %s%-*s%s │ %s%*d%s │ %s%*.4f%s │ %s%*.2f%s │ %s%-*s%s │\n",
               rc, C1, res[i].name,     COL_RESET,
               rc, C2, res[i].threads,  COL_RESET,
               fastest ? COL_YELLOW : rc, C3, res[i].elapsed,    COL_RESET,
               fastest ? COL_YELLOW : rc, C4, res[i].mpx_per_s,  COL_RESET,
               fastest ? COL_YELLOW : rc, C5, sp_buf,            COL_RESET);
    }

    /* Bottom border */
    hline("  └", "┴", "┘", C1, C2, C3, C4, C5);

    /* ── Extra analysis rows ─────────────────────────────── */
    printf("\n");
    printf(COL_BOLD "  ┌─ Analysis ───────────────────────────────────────────────────┐\n" COL_RESET);

    /* Best / worst */
    int  best_i = 0, worst_i = 0;
    for (int i = 1; i < n; i++) {
        if (res[i].elapsed < res[best_i].elapsed)  best_i  = i;
        if (res[i].elapsed > res[worst_i].elapsed) worst_i = i;
    }
    printf("  │  " COL_GREEN "Fastest : %-24s  %.4f s  %.2f Mpx/s" COL_RESET "\n",
           res[best_i].name, res[best_i].elapsed, res[best_i].mpx_per_s);
    printf("  │  " COL_GRAY  "Slowest : %-24s  %.4f s  %.2f Mpx/s" COL_RESET "\n",
           res[worst_i].name, res[worst_i].elapsed, res[worst_i].mpx_per_s);

    /* Pthread vs OpenMP */
    if (n >= 3) {
        double pth_sp  = base / res[1].elapsed;
        double omp_sp  = base / res[2].elapsed;
        double omp_adv = (omp_sp - pth_sp) / pth_sp * 100.0;
        printf("  │  OpenMP advantage over Pthreads: %s%+.1f%%%s\n",
               omp_adv > 0 ? COL_GREEN : COL_GRAY, omp_adv, COL_RESET);
    }

    /* Efficiency */
    printf("  │\n");
    printf("  │  " COL_BOLD "Parallel efficiency  (speedup / threads):\n" COL_RESET);
    for (int i = 1; i < n; i++) {
        double eff = (base / res[i].elapsed) / res[i].threads * 100.0;
        printf("  │    %-26s  %s%.1f%%%s\n",
               res[i].name,
               eff >= 80 ? COL_GREEN : eff >= 50 ? COL_YELLOW : COL_GRAY,
               eff, COL_RESET);
    }

    /* PPM outputs */
    printf("  │\n");
    printf("  │  PPM images written:\n");
    printf("  │    " COL_GRAY "out_serial.ppm   out_pthread.ppm   out_openmp.ppm\n" COL_RESET);
    printf(COL_BOLD "  └──────────────────────────────────────────────────────────────┘\n" COL_RESET);
    printf("\n");
}

/* ═══════════════════════════════════════════════════════════
 *  MAIN
 * ═══════════════════════════════════════════════════════════ */

int main(int argc, char *argv[])
{
    int W        = (argc > 1) ? atoi(argv[1]) : 1000;
    int H        = (argc > 2) ? atoi(argv[2]) : 1000;
    int maxIter  = (argc > 3) ? atoi(argv[3]) : 1000;
    int nthreads = (argc > 4) ? atoi(argv[4]) : 4;

    printf(COL_CYAN "\n  Running Mandelbrot benchmarks … please wait.\n\n" COL_RESET);

    printf("  [1/3] Serial   … ");  fflush(stdout);
    Result r0 = run_serial(W, H, maxIter);
    printf(COL_GREEN "done (%.4f s)\n" COL_RESET, r0.elapsed);

    printf("  [2/3] Pthreads … ");  fflush(stdout);
    Result r1 = run_pthreads(W, H, maxIter, nthreads);
    printf(COL_GREEN "done (%.4f s)\n" COL_RESET, r1.elapsed);

    printf("  [3/3] OpenMP   … ");  fflush(stdout);
    Result r2 = run_openmp(W, H, maxIter, nthreads);
    printf(COL_GREEN "done (%.4f s)\n" COL_RESET, r2.elapsed);

    Result results[3] = { r0, r1, r2 };
    print_table(results, 3, W, H, maxIter);

    return 0;
}
