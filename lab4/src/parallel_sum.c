#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <getopt.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sum.h"
#include "utils.h"

// проверка числовых аргументов
static int ParseNumber(const char *text, int min, int *out) {
    char *end;
    errno = 0;

    long value = strtol(text, &end, 10);

    if (errno != 0 || end == text || *end != '\0' ||
        value < min || value > INT_MAX) {
        return 0;
    }

    *out = (int)value;
    return 1;
}

// функция рабочего потока
static void *ThreadSum(void *arg) {
    struct SumArgs *args = arg;

    args->result = Sum(args);

    return NULL;
}

int main(int argc, char **argv) {
    int threads_num = 0;
    int array_size = 0;
    int seed = -1;

    static const struct option options[] = {
        {"threads_num", required_argument, NULL, 't'},
        {"seed", required_argument, NULL, 's'},
        {"array_size", required_argument, NULL, 'a'},
        {0, 0, 0, 0}
    };

    int opt;

    while ((opt = getopt_long(argc, argv, "",
                             options, NULL)) != -1) {
        switch (opt) {
            case 't':
                if (!ParseNumber(optarg, 1, &threads_num))
                    goto usage;
                break;

            case 's':
                if (!ParseNumber(optarg, 0, &seed))
                    goto usage;
                break;

            case 'a':
                if (!ParseNumber(optarg, 1, &array_size))
                    goto usage;
                break;

            default:
                goto usage;
        }
    }

    if (optind != argc || threads_num <= 0 ||
        array_size <= 0 || seed < 0 ||
        threads_num > array_size) {
        goto usage;
    }

    int *array = calloc(array_size, sizeof(*array));

    pthread_t *threads =
        calloc(threads_num, sizeof(*threads));

    struct SumArgs *args =
        calloc(threads_num, sizeof(*args));

    int exit_code = 1;

    if (!array || !threads || !args) {
        fprintf(stderr, "Memory allocation failed\n");
        goto cleanup;
    }

    GenerateArray(array, array_size, seed);

    // начало измерения времени
    struct timespec start, finish;

    if (clock_gettime(CLOCK_MONOTONIC, &start) == -1) {
        perror("clock_gettime");
        goto cleanup;
    }

    int created = 0;

    // создание потоков
    for (int i = 0; i < threads_num; i++) {
        args[i].array = array;

        args[i].begin =
            (long long)i * array_size / threads_num;

        args[i].end =
            ((long long)i + 1) * array_size / threads_num;

        int err = pthread_create(
            &threads[i], NULL, ThreadSum, &args[i]
        );

        if (err != 0) {
            fprintf(stderr, "pthread_create: %s\n",
                    strerror(err));
            break;
        }

        created++;
    }

    // ожидание завершения потоков
    long long total_sum = 0;

    for (int i = 0; i < created; i++) {
        int err = pthread_join(threads[i], NULL);

        if (err != 0) {
            fprintf(stderr, "pthread_join: %s\n",
                    strerror(err));
            return 1;
        }

        total_sum += args[i].result;
    }

    if (created != threads_num)
        goto cleanup;

    // конец измерения времени
    if (clock_gettime(CLOCK_MONOTONIC, &finish) == -1) {
        perror("clock_gettime");
        goto cleanup;
    }

    double elapsed_time =
        (finish.tv_sec - start.tv_sec) * 1000.0 +
        (finish.tv_nsec - start.tv_nsec) / 1000000.0;

    printf("Total: %lld\n", total_sum);
    printf("Elapsed time: %.6fms\n", elapsed_time);

    exit_code = 0;

cleanup:
    free(args);
    free(threads);
    free(array);

    return exit_code;

usage:
    fprintf(stderr,
        "Usage: %s --threads_num NUM --seed NUM --array_size NUM\n",
        argv[0]);

    return 1;
}