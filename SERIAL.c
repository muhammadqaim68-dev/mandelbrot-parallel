#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>

/* ── Configuration ──────────────────────────────────────────── */
#define DEFAULT_WIDTH   1000
#define DEFAULT_HEIGHT  1000
#define DEFAULT_MAXITER 1000

#define XMIN  -2.5
#define XMAX   1.0
#define YMIN  -1.25
#define YMAX   1.25

/* ── Pixel struct ───────────────────────────────────────────── */
typedef struct {
    unsigned char r, g, b;
} Pixel;

/* ── Colorize iteration count ───────────────────────────────── */
static void colorize(int iter, int maxIter, Pixel *px) {
    if (iter == maxIter) {
        px->r = px->g = px->b = 0;      /* inside set → black */
        return;
    }
    /* Smooth histogram colouring */
    double t = (double)iter / maxIter;
    px->r = (unsigned char)(9  * (1 - t) * t * t * t * 255);
    px->g = (unsigned char)(15 * (1 - t) * (1 - t) * t * t * 255);
    px->b = (unsigned char)(8.5* (1 - t) * (1 - t) * (1 - t) * t * 255);
}

/* ── Core: compute iterations for one pixel ─────────────────── */
static int compute_pixel(double cr, double ci, int maxIter) {
    double zr = 0.0, zi = 0.0, zr2, zi2;
    int iter = 0;
    while (iter < maxIter) {
        zr2 = zr * zr;
        zi2 = zi * zi;
        if (zr2 + zi2 > 4.0) break;
        zi  = 2.0 * zr * zi + ci;
        zr  = zr2 - zi2 + cr;
        iter++;
    }
    return iter;
}

/* ── Write PPM image ────────────────────────────────────────── */
static void write_ppm(const char *filename, Pixel *buf,
                        int width, int height) {
    FILE *fp = fopen(filename, "wb");
    if (!fp) { perror("fopen"); return; }
    fprintf(fp, "P6\n%d %d\n255\n", width, height);
    fwrite(buf, sizeof(Pixel), width * height, fp);
    fclose(fp);
}

/* ── Main ───────────────────────────────────────────────────── */
int main(int argc, char *argv[]) {
    int width   = (argc > 1) ? atoi(argv[1]) : DEFAULT_WIDTH;
    int height  = (argc > 2) ? atoi(argv[2]) : DEFAULT_HEIGHT;
    int maxIter = (argc > 3) ? atoi(argv[3]) : DEFAULT_MAXITER;

    Pixel *buf = (Pixel*)malloc(width * height * sizeof(Pixel));
    if (!buf) { perror("malloc"); return 1; }

    printf("[SERIAL] %dx%d, iter=%d\n", width, height, maxIter);

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    /* ── SERIAL LOOP ──────────────────────────────────────────── */
    for (int y = 0; y < height; y++) {
        double ci = YMIN + y * (YMAX - YMIN) / height;
        for (int x = 0; x < width; x++) {
            double cr = XMIN + x * (XMAX - XMIN) / width;
            int iter  = compute_pixel(cr, ci, maxIter);
            colorize(iter, maxIter, &buf[y * width + x]);
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &t1);
    double elapsed = (t1.tv_sec - t0.tv_sec) +
                     (t1.tv_nsec - t0.tv_nsec) / 1e9;

    printf("[SERIAL] Time: %.4f s  |  Mpx/s: %.2f\n",
           elapsed, (width * height) / elapsed / 1e6);

    write_ppm("output_serial.ppm", buf, width, height);
    free(buf);
    return 0;
}