#include <stdio.h>
#include <stdlib.h>
#include <time.h>

void inicializar(double *M, int n) {
    for (int i = 0; i < n * n; i++)
        M[i] = (double)rand() / RAND_MAX;
}

int main(int argc, char *argv[]) {
    int n = atoi(argv[1]);  // tamaño por argumento

    double *A = malloc(n * n * sizeof(double));
    double *B = malloc(n * n * sizeof(double));
    double *C = malloc(n * n * sizeof(double));

    srand(42);
    inicializar(A, n);
    inicializar(B, n);

    struct timespec ini, fin;
    clock_gettime(CLOCK_MONOTONIC, &ini);

    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) {
            C[i*n+j] = 0.0;
            for (int k = 0; k < n; k++)
                C[i*n+j] += A[i*n+k] * B[k*n+j];
        }

    clock_gettime(CLOCK_MONOTONIC, &fin);

    double t = (fin.tv_sec - ini.tv_sec) +
               (fin.tv_nsec - ini.tv_nsec) / 1e9;

    printf("%.4f\n", t);

    free(A); free(B); free(C);
    return 0;
}
