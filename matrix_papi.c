#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <omp.h>
#include <papi.h>      // ← PAPI: librería para acceder a contadores hardware del procesador
                       //   sin esta línea no podemos medir ciclos, instrucciones ni fallos de caché

// ─────────────────────────────────────────────────────────────────────
// Rellena la matriz M con valores aleatorios entre 0 y 1
// Se usa para inicializar A y B antes de multiplicar
// ─────────────────────────────────────────────────────────────────────
void inicializar(double *M, int n) {
    for (int i = 0; i < n * n; i++)
        M[i] = (double)rand() / RAND_MAX;
}

int main(int argc, char *argv[]) {

    // ─────────────────────────────────────────────────────────────────
    // ARGUMENTOS DE ENTRADA
    // Se pasan por línea de comandos: ./matrix_papi <hilos> <tamaño>
    // Ejemplo: ./matrix_papi 4 1024
    //                          ^   ^
    //                       hilos  n (tamaño de la matriz n×n)
    // ─────────────────────────────────────────────────────────────────
    int hilos = atoi(argv[1]);  // número de hilos OpenMP a usar
    int n     = atoi(argv[2]);  // tamaño de la matriz — n×n elementos

    // ─────────────────────────────────────────────────────────────────
    // RESERVA DE MEMORIA
    // Las matrices se almacenan como arrays 1D en orden row-major
    // A[i][j] se accede como A[i*n + j]
    // malloc = reserva sin inicializar (suficiente para A y B)
    // calloc = reserva e inicializa a 0 (necesario para C porque acumula sumas)
    // ─────────────────────────────────────────────────────────────────
    double *A = malloc(n * n * sizeof(double));
    double *B = malloc(n * n * sizeof(double));
    double *C = calloc(n * n, sizeof(double));

    srand(42);           // semilla fija → mismos valores en todas las ejecuciones
    inicializar(A, n);   // rellena A con aleatorios
    inicializar(B, n);   // rellena B con aleatorios

    // ═════════════════════════════════════════════════════════════════
    // BLOQUE PAPI — INICIALIZACIÓN
    // ═════════════════════════════════════════════════════════════════

    // ─────────────────────────────────────────────────────────────────
    // PASO 1: Inicializar la librería PAPI
    // → Primera llamada obligatoria, siempre antes de cualquier otra función PAPI
    // → Detecta el hardware disponible y verifica la versión instalada
    // → Si la versión instalada no coincide con PAPI_VER_CURRENT → error
    // ─────────────────────────────────────────────────────────────────
    int ret = PAPI_library_init(PAPI_VER_CURRENT);
    if (ret != PAPI_VER_CURRENT) {
        fprintf(stderr, "Error PAPI init: %s\n", PAPI_strerror(ret));
        return 1;
    }

    // ─────────────────────────────────────────────────────────────────
    // PASO 2: Registrar soporte multihilo con OpenMP
    // → Le dice a PAPI qué función usar para identificar cada hilo
    // → omp_get_thread_num devuelve el id del hilo (0, 1, 2, 3...)
    // → SIN esta llamada PAPI no distingue entre hilos y mezcla sus mediciones
    // → El cast (unsigned long(*)(void)) es necesario porque PAPI espera
    //   una función que devuelva unsigned long y OpenMP devuelve int
    // ─────────────────────────────────────────────────────────────────
    ret = PAPI_thread_init((unsigned long(*)(void))omp_get_thread_num);
    if (ret != PAPI_OK) {
        fprintf(stderr, "Error thread init: %s\n", PAPI_strerror(ret));
        return 1;
    }

    // ─────────────────────────────────────────────────────────────────
    // PASO 3: Definir los eventos hardware a medir
    // → En este procesador (Intel i7-12650H, Alder Lake) los nombres
    //   estándar de PAPI como PAPI_TOT_CYC no funcionan con PAPI 6.0
    //   porque esa versión no tiene soporte para arquitectura Alder Lake (2021)
    // → Solución: usar los nombres NATIVOS del hardware con el prefijo adl_glc
    //   adl = Alder Lake, glc = Golden Cove (nombre técnico del núcleo P)
    // → PAPI_event_name_to_code convierte el nombre en texto al código interno
    // ─────────────────────────────────────────────────────────────────
    int ciclos, inst, l1_miss, l2_miss, l3_miss;

    PAPI_event_name_to_code("adl_glc::CPU_CLK_UNHALTED:THREAD_P", &ciclos);
    //  ↑ equivalente a PAPI_TOT_CYC — ciclos de reloj activos durante la ejecución
    //    se usa THREAD_P y no THREAD: en este equipo THREAD cuenta a ~38 MHz
    //    (no a la frecuencia del núcleo) y daba un CPI unas 100 veces menor

    PAPI_event_name_to_code("adl_glc::INST_RETIRED:ANY", &inst);
    //  ↑ equivalente a PAPI_TOT_INS — instrucciones completadas

    PAPI_event_name_to_code("adl_glc::MEM_LOAD_RETIRED:L1_MISS", &l1_miss);
    //  ↑ equivalente a PAPI_L1_DCM — cargas que no encuentran el dato en L1
    //    cada fallo L1 implica buscar en L2 → más latencia

    PAPI_event_name_to_code("adl_glc::MEM_LOAD_RETIRED:L2_MISS", &l2_miss);
    //  ↑ equivalente a PAPI_L2_DCM — cargas que no encuentran el dato en L2
    //    cada fallo L2 implica buscar en L3 → aún más latencia

    PAPI_event_name_to_code("adl_glc::MEM_LOAD_RETIRED:L3_MISS", &l3_miss);
    //  ↑ equivalente a PAPI_L3_TCM — cargas que no encuentran el dato en L3
    //    el dato va a memoria RAM → entre 50 y 200 veces más lento que L1
    //    es el contador más crítico del análisis

    // Agrupar los 5 eventos en un array
    int eventos[5] = {ciclos, inst, l1_miss, l2_miss, l3_miss};

    // Array para acumular la suma de todos los hilos al final
    // long long porque los valores superan los 8.000 millones (no cabe en int)
    long long total[5] = {0};

    omp_set_num_threads(hilos);  // configurar OpenMP con el número de hilos pedido

    // ─────────────────────────────────────────────────────────────────
    // CRONÓMETRO DE ALTA RESOLUCIÓN
    // clock_gettime(CLOCK_MONOTONIC) mide tiempo de pared en nanosegundos
    // CLOCK_MONOTONIC nunca retrocede y no se ve afectado por cambios de hora
    // Es la métrica recomendada por Hennessy & Patterson para medir rendimiento real
    // ─────────────────────────────────────────────────────────────────
    struct timespec ini, fin;
    clock_gettime(CLOCK_MONOTONIC, &ini);   // ← inicio del cronómetro

    // ═════════════════════════════════════════════════════════════════
    // ZONA PARALELA — OpenMP + PAPI
    // reduction(+:total[:5]) → cada hilo tiene su copia privada de total[]
    //                          al final OpenMP suma todas las copias automáticamente
    // ═════════════════════════════════════════════════════════════════
    #pragma omp parallel reduction(+:total[:5])
    {
        // ─────────────────────────────────────────────────────────────
        // PASO 4: Cada hilo crea su propio EventSet
        // → EventSet = contenedor que agrupa los contadores hardware
        // → PAPI_NULL = valor inicial que indica que aún no existe
        // → Cada hilo DEBE tener el suyo propio porque los contadores son
        //   recursos del núcleo físico donde se ejecuta ese hilo
        // → Si todos compartieran uno → condición de carrera → valores incorrectos
        // ─────────────────────────────────────────────────────────────
        int EventSet = PAPI_NULL;
        long long vals[5] = {0};   // resultados de este hilo concreto

        PAPI_create_eventset(&EventSet);        // crear el contenedor vacío
        PAPI_add_events(EventSet, eventos, 5);  // añadir los 5 contadores al contenedor

        // ─────────────────────────────────────────────────────────────
        // PASO 5: Activar los contadores hardware
        // → A partir de aquí el procesador empieza a contar en este núcleo
        // → Se pone justo antes del bucle para medir solo el cómputo útil
        // ─────────────────────────────────────────────────────────────
        PAPI_start(EventSet);

        // ─────────────────────────────────────────────────────────────
        // BUCLE PARALELIZADO — solo el bucle exterior (índice i = filas)
        // → Cada hilo recibe un bloque de n/hilos filas de forma estática
        // → schedule(static) = reparto igual en tiempo de compilación
        //   óptimo porque todas las iteraciones tienen el mismo coste
        // → Los bucles j y k se ejecutan secuencialmente dentro de cada hilo
        // → No hay condición de carrera: cada hilo escribe en sus propias filas de C
        //   y solo lee de A y B (solo lectura, sin conflicto)
        // ─────────────────────────────────────────────────────────────
        #pragma omp for schedule(static)
        for (int i = 0; i < n; i++) {
            for (int j = 0; j < n; j++) {
                double sum = 0.0;
                for (int k = 0; k < n; k++) {
                    sum += A[i * n + k] * B[k * n + j];
                    //     ↑ acceso por fila    ↑ acceso por columna
                    //     buena localidad      mala localidad → genera fallos L3
                }
                C[i * n + j] = sum;
            }
        }

        // ─────────────────────────────────────────────────────────────
        // PASO 6: Parar los contadores y leer los valores de este hilo
        // → vals[0] = ciclos      → vals[3] = fallos L2
        // → vals[1] = instrucciones → vals[4] = fallos L3
        // → vals[2] = fallos L1
        // ─────────────────────────────────────────────────────────────
        PAPI_stop(EventSet, vals);

        // Acumular en total[] — la reduction de OpenMP lo suma al terminar
        for (int i = 0; i < 5; i++) total[i] += vals[i];

        PAPI_cleanup_eventset(EventSet);   // elimina los contadores del contenedor
        PAPI_destroy_eventset(&EventSet);  // libera la memoria del contenedor
    }
    // ← aquí total[] contiene la suma de todos los hilos gracias a reduction

    clock_gettime(CLOCK_MONOTONIC, &fin);   // ← fin del cronómetro

    // Calcular tiempo en segundos: segundos enteros + nanosegundos convertidos
    double t = (fin.tv_sec - ini.tv_sec) +
               (fin.tv_nsec - ini.tv_nsec) / 1e9;

    // ─────────────────────────────────────────────────────────────────
    // CÁLCULO DE MÉTRICAS FINALES
    // ops = 2×n³ porque por cada C[i][j] se hacen n multiplicaciones + n sumas
    // GFLOPs = operaciones / (tiempo × 1.000.000.000) = rendimiento real
    // CPI = ciclos / instrucciones → indicador de eficiencia del procesador
    //       CPI bajo = procesador fluido | CPI alto = procesador esperando memoria
    // ─────────────────────────────────────────────────────────────────
    long long ops = 2LL * n * n * n;

    // Salida en formato CSV para guardar en resultados.csv
    // columnas: n, hilos, tiempo, GFLOPs, ciclos, instrucciones, CPI,
    //           fallos_L1, fallos_L2, fallos_L3
    printf("%d,%d,%.4f,%.2f,%lld,%lld,%.4f,%lld,%lld,%lld\n",
        n, hilos, t,
        ops / (t * 1e9),              // GFLOPs
        total[0],                     // ciclos totales (suma de todos los hilos)
        total[1],                     // instrucciones totales
        (double)total[0] / total[1],  // CPI = ciclos / instrucciones
        total[2],                     // fallos caché L1
        total[3],                     // fallos caché L2
        total[4]);                    // fallos caché L3 → accesos a RAM

    // ─────────────────────────────────────────────────────────────────
    // LIBERACIÓN DE RECURSOS
    // free() libera la memoria de las matrices
    // PAPI_shutdown() libera todos los recursos internos de PAPI
    // → siempre debe ser la última llamada PAPI del programa
    // → simétrica a PAPI_library_init del inicio
    // ─────────────────────────────────────────────────────────────────
    free(A); free(B); free(C);
    PAPI_shutdown();
    return 0;
}
