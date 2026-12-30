#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <pthread.h>

#define XMIN  -2.5
#define XMAX   1.0
#define YMIN  -1.25
#define YMAX   1.25

typedef struct { unsigned char r, g, b; } Pixel;

/* ── Thread argument: each thread owns a row range ──────────── */
typedef struct {
    int     thread_id;   /* 0-based thread index               */
    int     row_start;   /* first row this thread processes    */
    int     row_end;     /* one-past-last row                  */
    int     width;
    int     height;
    int     maxIter;
    Pixel  *buffer;      /* shared output buffer               */
} ThreadArg;

static void colorize(int iter, int maxIter, Pixel *px) {
    if (iter == maxIter) { px->r = px->g = px->b = 0; return; }
    double t  = (double)iter / maxIter;
    px->r = (unsigned char)(9   * (1-t)*t*t*t       * 255);
    px->g = (unsigned char)(15  * (1-t)*(1-t)*t*t   * 255);
    px->b = (unsigned char)(8.5 * (1-t)*(1-t)*(1-t)*t* 255);
}

static int compute_pixel(double cr, double ci, int maxIter) {
    double zr = 0, zi = 0, zr2, zi2;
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

/* ── Thread worker function ─────────────────────────────────── */
void *worker(void *arg) {
    ThreadArg *a = (ThreadArg *)arg;

    for (int y = a->row_start; y < a->row_end; y++) {
        double ci = YMIN + y * (YMAX - YMIN) / a->height;

        for (int x = 0; x < a->width; x++) {
            double cr = XMIN + x * (XMAX - XMIN) / a->width;
            int iter  = compute_pixel(cr, ci, a->maxIter);
            colorize(iter, a->maxIter, &a->buffer[y * a->width + x]);
        }
    }
    return NULL;
}

static void write_ppm(const char *fn, Pixel *buf,
                        int w, int h) {
    FILE *fp = fopen(fn, "wb");
    fprintf(fp, "P6\n%d %d\n255\n", w, h);
    fwrite(buf, sizeof(Pixel), w*h, fp);
    fclose(fp);
}

int main(int argc, char *argv[]) {
    int width      = (argc > 1) ? atoi(argv[1]) : 1000;
    int height     = (argc > 2) ? atoi(argv[2]) : 1000;
    int maxIter    = (argc > 3) ? atoi(argv[3]) : 1000;
    int num_threads = (argc > 4) ? atoi(argv[4]) : 4;

    Pixel *buf = (Pixel*)malloc(width * height * sizeof(Pixel));
    if (!buf) { perror("malloc"); return 1; }

    printf("[PTHREAD] %dx%d  iter=%d  threads=%d\n",
           width, height, maxIter, num_threads);

    /* Allocate thread handles and argument structs */
    pthread_t  *threads = (pthread_t*)malloc(num_threads * sizeof(pthread_t));
    ThreadArg  *args    = (ThreadArg*)malloc(num_threads * sizeof(ThreadArg));

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    /* ── Divide rows evenly among threads ─────────────────────── */
    int rows_per_thread = height / num_threads;

    for (int i = 0; i < num_threads; i++) {
        args[i].thread_id = i;
        args[i].row_start = i * rows_per_thread;
        args[i].row_end   = (i == num_threads - 1)
                            ? height                          /* last thread takes remainder */
                            : (i + 1) * rows_per_thread;
        args[i].width     = width;
        args[i].height    = height;
        args[i].maxIter   = maxIter;
        args[i].buffer    = buf;

        pthread_create(&threads[i], NULL, worker, &args[i]);
    }

    /* ── Join all threads ────────────────────────────────────── */
    for (int i = 0; i < num_threads; i++)
        pthread_join(threads[i], NULL);

    clock_gettime(CLOCK_MONOTONIC, &t1);
    double elapsed = (t1.tv_sec - t0.tv_sec) +
                     (t1.tv_nsec - t0.tv_nsec) / 1e9;

    printf("[PTHREAD] Time: %.4f s  |  Mpx/s: %.2f\n",
           elapsed, (width * height) / elapsed / 1e6);

    write_ppm("output_pthread.ppm", buf, width, height);
    free(buf); free(threads); free(args);
    return 0;
}