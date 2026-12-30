#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <omp.h>

#define XMIN -2.5
#define XMAX  1.0
#define YMIN -1.25
#define YMAX  1.25

typedef struct {
    unsigned char r, g, b;
} Pixel;

/* Color mapping */
static void colorize(int iter, int maxIter, Pixel *px)
{
    if (iter >= maxIter) {
        px->r = px->g = px->b = 0;
        return;
    }

    double t = (double)iter / maxIter;

    px->r = (unsigned char)(9.0 * (1 - t) * t * t * t * 255);
    px->g = (unsigned char)(15.0 * (1 - t) * (1 - t) * t * t * 255);
    px->b = (unsigned char)(8.5 * (1 - t) * (1 - t) * (1 - t) * t * 255);
}

/* Mandelbrot computation */
static inline int compute_pixel(double cr, double ci, int maxIter)
{
    double zr = 0.0;
    double zi = 0.0;

    int iter = 0;

    while (iter < maxIter)
    {
        double zr2 = zr * zr;
        double zi2 = zi * zi;

        if (zr2 + zi2 > 4.0)
            break;

        zi = 2.0 * zr * zi + ci;
        zr = zr2 - zi2 + cr;

        iter++;
    }

    return iter;
}

/* Save PPM image */
static void write_ppm(const char *filename, Pixel *buffer, int width, int height)
{
    FILE *fp = fopen(filename, "wb");

    if (!fp) {
        perror("fopen");
        return;
    }

    fprintf(fp, "P6\n%d %d\n255\n", width, height);
    fwrite(buffer, sizeof(Pixel), width * height, fp);

    fclose(fp);
}

int main(int argc, char *argv[])
{
    int width      = (argc > 1) ? atoi(argv[1]) : 2000;
    int height     = (argc > 2) ? atoi(argv[2]) : 2000;
    int maxIter    = (argc > 3) ? atoi(argv[3]) : 1000;
    int numThreads = (argc > 4) ? atoi(argv[4]) : omp_get_max_threads();

    omp_set_num_threads(numThreads);

    Pixel *buffer = malloc(width * height * sizeof(Pixel));

    if (!buffer) {
        fprintf(stderr, "Memory allocation failed!\n");
        return 1;
    }

    printf("\n=====================================\n");
    printf(" OpenMP Mandelbrot Generator\n");
    printf("=====================================\n");
    printf("Resolution : %d x %d\n", width, height);
    printf("Iterations : %d\n", maxIter);
    printf("Threads    : %d\n", numThreads);
    printf("=====================================\n\n");

    double start = omp_get_wtime();

    #pragma omp parallel for collapse(2) schedule(dynamic,8)
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            double cr = XMIN + ((double)x / (width - 1)) * (XMAX - XMIN);
            double ci = YMIN + ((double)y / (height - 1)) * (YMAX - YMIN);

            int iter = compute_pixel(cr, ci, maxIter);

            colorize(
                iter,
                maxIter,
                &buffer[y * width + x]
            );
        }
    }

    double elapsed = omp_get_wtime() - start;

    long long pixels = (long long)width * height;

    printf("Execution Time : %.6f sec\n", elapsed);
    printf("Pixels         : %lld\n", pixels);
    printf("Pixels/sec     : %.2f\n", pixels / elapsed);
    printf("MPixels/sec    : %.2f\n", pixels / elapsed / 1e6);

    #pragma omp parallel
    {
        #pragma omp single
        {
            printf("Actual Threads Used: %d\n",
                   omp_get_num_threads());
        }
    }

    write_ppm("output_openmp.ppm",
              buffer,
              width,
              height);

    printf("Image saved as output_openmp.ppm\n");

    free(buffer);

    return 0;
}