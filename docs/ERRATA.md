# Fe de erratas

Correcciones a `report_es.pdf` (memoria) y `slides_es.pdf` (diapositivas). Los PDF conservan el texto original. Los datos corregidos están en `resultados_corregidos.csv`.

## 1. Memoria ocupada por las matrices

Memoria: páginas 13, 14, 25, 26 y 38. Diapositivas: Tabla 1 y «Anomalía Superlineal».

Tres matrices `double` ocupan 3 · n² · 8 bytes:

| n | Valor original | Valor correcto |
|---:|---:|---:|
| 256 | 1.5 MB | 1.5 MiB |
| 512 | 12 MB | 6 MiB |
| 1024 | 96 MB | 24 MiB |
| 2048 | 768 MB | 96 MiB |

- Con n=1024 las matrices ocupan aproximadamente lo mismo que la caché L3 (24 MiB); no la desbordan ampliamente.
- Con n=2048 sí superan la L3. El reparto «768/4 = 192 MB» por hilo tampoco es correcto: `A` y `C` se reparten (16 MiB por hilo con 4 hilos), pero todos los hilos recorren `B` completa (32 MiB).

## 2. Valores de CPI

Memoria: Tablas 6.5 y 7.2, Gráfica 4, sección 7.5 y conclusiones. Diapositivas: Tabla 7 y «Overhead OpenMP».

El evento `CPU_CLK_UNHALTED:THREAD` contaba a unos 38 MHz en este equipo, no a la frecuencia del núcleo. El CPI salía unas 100 veces menor que el real. El código usa ahora `CPU_CLK_UNHALTED:THREAD_P`.

| n | 1 hilo | 2 hilos | 4 hilos | 8 hilos |
|---:|---:|---:|---:|---:|
| 256 | 0.32 | 0.32 | 0.32 | 0.52 |
| 512 | 1.24 | 1.22 | 1.23 | 1.41 |
| 1024 | 1.38 | 1.35 | 1.34 | 1.50 |
| 2048 | 2.31 | 1.87 | 1.62 | 2.80 |

- Se mantiene que, con n=2048, el CPI baja entre 1 y 4 hilos.
- No se mantiene que, con n=256, el CPI se multiplique por 5 con 8 hilos: aumenta un 65 %.

## 3. Contadores con 8 hilos y false sharing

Memoria: Tablas 6.6 a 6.8, sección 7.4 y conclusiones. Diapositivas: Tablas 8 y 9 y «Falsa Compartición».

Los hilos no estaban fijados a núcleos y los eventos `adl_glc` no cuentan el trabajo de los E-cores. Con 8 hilos, las instrucciones registradas fueron entre 0.75 y 1.17 veces las esperadas.

El aumento del 11.2 % en fallos L1 (n=1024, 8 hilos) coincide con un exceso similar de instrucciones contadas, así que no demuestra false sharing. En la nueva medición, con los hilos fijados a P-cores, los fallos L1 no aumentan.

## 4. Speedup superlineal

Memoria: Tablas 6.2 a 6.4 y sección 7. Diapositivas: Tablas 4 a 6.

En la nueva medición con n=2048, el speedup es 2.20 con 2 hilos, 3.97 con 4 y 3.15 con 8. Solo es superlineal con 2 hilos. Los tiempos no son directamente comparables con los originales, porque cambian la colocación de los hilos y el modo de frecuencia de la CPU (`powersave` en lugar de `performance`).
