#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <getopt.h>
#include <limits.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>

#include "find_min_max.h"
#include "utils.h"

// обработчик SIGALRM
static volatile sig_atomic_t timeout_expired = 0;

static void alarm_handler(int sig) {
    (void)sig;
    timeout_expired = 1;
}

// принудительное завершение дочерних процессов
static void stop_children(pid_t *child_pids, int pnum) {
    for (int i = 0; i < pnum; i++) {
        if (child_pids[i] > 0 &&
            kill(child_pids[i], SIGKILL) == -1 &&
            errno != ESRCH) {
            perror("kill");
        }
    }

    // ожидание завершения
    for (int i = 0; i < pnum; i++) {
        if (child_pids[i] > 0) {
            while (waitpid(child_pids[i], NULL, 0) == -1 &&
                   errno == EINTR) {
            }
            child_pids[i] = 0;
        }
    }
}

// удаление временных файлов
static void remove_temp_files(pid_t parent_pid, int pnum) {
    for (int i = 0; i < pnum; i++) {
        char filename[64];
        snprintf(filename, sizeof(filename),
                 "minmax_%ld_%d.tmp",
                 (long)parent_pid, i);
        remove(filename);
    }
}

int main(int argc, char **argv) {
    int seed = -1;
    int array_size = -1;
    int pnum = -1;
    int timeout = 0;
    bool with_files = false;

    while (true) {
        static struct option options[] = {
            {"seed", required_argument, 0, 0},
            {"array_size", required_argument, 0, 0},
            {"pnum", required_argument, 0, 0},
            {"by_files", no_argument, 0, 'f'},
            {"timeout", required_argument, 0, 0},
            {0, 0, 0, 0}
        };

        int option_index = 0;
        int c = getopt_long(argc, argv, "f",
                            options, &option_index);

        if (c == -1) break;

        switch (c) {
            case 0:
                switch (option_index) {
                    case 0:
                        seed = atoi(optarg);
                        if (seed <= 0) {
                            printf("seed must be positive\n");
                            return 1;
                        }
                        break;

                    case 1:
                        array_size = atoi(optarg);
                        if (array_size <= 0) {
                            printf("array_size must be positive\n");
                            return 1;
                        }
                        break;

                    case 2:
                        pnum = atoi(optarg);
                        if (pnum <= 0) {
                            printf("pnum must be positive\n");
                            return 1;
                        }
                        break;

                    case 4: {
                        char *endptr;
                        errno = 0;
                        long value = strtol(optarg, &endptr, 10);

                        if (errno != 0 ||
                            *optarg == '\0' ||
                            *endptr != '\0' ||
                            value <= 0 ||
                            value > INT_MAX) {
                            fprintf(stderr,
                                    "timeout must be a positive integer\n");
                            return 1;
                        }

                        timeout = (int)value;
                        break;
                    }

                    default:
                        printf("Index %d is out of options\n",
                               option_index);
                        return 1;
                }
                break;

            case 'f':
                with_files = true;
                break;

            case '?':
                return 1;

            default:
                printf("getopt returned character code 0%o?\n", c);
                return 1;
        }
    }

    if (optind < argc) {
        printf("Has at least one no option argument\n");
        return 1;
    }

    if (seed == -1 || array_size == -1 || pnum == -1) {
        printf("Usage: %s --seed NUM --array_size NUM "
               "--pnum NUM [--by_files] [--timeout SECONDS]\n",
               argv[0]);
        return 1;
    }

    if (pnum > array_size) {
        printf("pnum must not exceed array_size\n");
        return 1;
    }

    int *array = malloc(sizeof(int) * (size_t)array_size);

    if (array == NULL) {
        perror("malloc array");
        return 1;
    }

    GenerateArray(array, array_size, seed);

    pid_t *child_pids = calloc((size_t)pnum,
                               sizeof(*child_pids));

    if (child_pids == NULL) {
        perror("calloc child_pids");
        free(array);
        return 1;
    }

    // каналы для передачи результатов
    int (*pipes)[2] = NULL;

    if (!with_files) {
        pipes = malloc(sizeof(*pipes) * (size_t)pnum);

        if (pipes == NULL) {
            perror("malloc pipes");
            free(child_pids);
            free(array);
            return 1;
        }

        for (int i = 0; i < pnum; i++) {
            pipes[i][0] = -1;
            pipes[i][1] = -1;
        }
    }

    pid_t parent_pid = getpid();
    int active_child_processes = 0;
    int exit_code = 1;

    struct timeval start_time;
    gettimeofday(&start_time, NULL);

    // создание дочерних процессов
    for (int i = 0; i < pnum; i++) {
        if (!with_files && pipe(pipes[i]) == -1) {
            perror("pipe");
            goto cleanup;
        }

        pid_t child_pid = fork();

        if (child_pid == -1) {
            perror("fork");
            goto cleanup;
        }

        if (child_pid == 0) {
            unsigned int begin =
                (unsigned int)((long long)i *
                               array_size / pnum);

            unsigned int end =
                (unsigned int)((long long)(i + 1) *
                               array_size / pnum);

            struct MinMax part =
                GetMinMax(array, begin, end);

            if (with_files) {
                // передача результата через файл
                char filename[64];

                snprintf(filename, sizeof(filename),
                         "minmax_%ld_%d.tmp",
                         (long)parent_pid, i);

                FILE *file = fopen(filename, "w");

                if (file == NULL) {
                    perror("fopen");
                    _exit(1);
                }

                if (fprintf(file, "%d %d\n",
                            part.min, part.max) < 0) {
                    perror("write file");
                    fclose(file);
                    _exit(1);
                }

                if (fclose(file) != 0) {
                    perror("fclose");
                    _exit(1);
                }

            } else {
                // передача результата через pipe
                close(pipes[i][0]);

                for (int j = 0; j < i; j++) {
                    if (pipes[j][0] >= 0) {
                        close(pipes[j][0]);
                    }
                }

                if (write(pipes[i][1], &part,
                          sizeof(part)) !=
                    (ssize_t)sizeof(part)) {
                    perror("write pipe");
                    _exit(1);
                }

                close(pipes[i][1]);
            }

            _exit(0);
        }

        // родительский процесс
        child_pids[i] = child_pid;
        active_child_processes++;

        if (!with_files) {
            close(pipes[i][1]);
            pipes[i][1] = -1;
        }
    }

    // запуск таймера
    if (timeout > 0) {
        if (signal(SIGALRM, alarm_handler) == SIG_ERR) {
            perror("signal");
            goto cleanup;
        }

        alarm((unsigned int)timeout);
    }

    while (active_child_processes > 0) {

        // проверка, истёк ли таймаут
        if (timeout > 0 && timeout_expired) {
            fprintf(stderr,
                    "Timeout after %d seconds. "
                    "Children killed.\n",
                    timeout);

            exit_code = 124;
            goto cleanup;
        }

        int status;

        // при таймауте
        pid_t done = waitpid(
            -1,
            &status,
            timeout > 0 ? WNOHANG : 0
        );

        if (done > 0) {
            active_child_processes--;

            // удаление завершенного процесса
            for (int i = 0; i < pnum; i++) {
                if (child_pids[i] == done) {
                    child_pids[i] = 0;
                    break;
                }
            }

            if (!WIFEXITED(status) ||
                WEXITSTATUS(status) != 0) {
                fprintf(stderr,
                        "Child process failed\n");
                goto cleanup;
            }

        } else if (done == 0) {
            // пауза 10 мс между проверками
            struct timespec pause_time = {
                0, 10000000L
            };

            nanosleep(&pause_time, NULL);

        } else if (errno != EINTR) {
            perror("waitpid");
            goto cleanup;
        }
    }

    // отключение таймера
    alarm(0);

    // вычисление общего мин и макс
    struct MinMax min_max = {
        INT_MAX, INT_MIN
    };

    for (int i = 0; i < pnum; i++) {
        int min = INT_MAX;
        int max = INT_MIN;

        if (with_files) {
            char filename[64];

            snprintf(filename, sizeof(filename),
                     "minmax_%ld_%d.tmp",
                     (long)parent_pid, i);

            FILE *file = fopen(filename, "r");

            if (file == NULL) {
                perror("fopen");
                goto cleanup;
            }

            if (fscanf(file, "%d %d",
                       &min, &max) != 2) {
                fprintf(stderr,
                        "Could not read min/max from %s\n",
                        filename);
                fclose(file);
                goto cleanup;
            }

            fclose(file);
            remove(filename);

        } else {
            struct MinMax part;

            if (read(pipes[i][0], &part,
                     sizeof(part)) !=
                (ssize_t)sizeof(part)) {
                perror("read pipe");
                goto cleanup;
            }

            close(pipes[i][0]);
            pipes[i][0] = -1;

            min = part.min;
            max = part.max;
        }

        if (min < min_max.min) {
            min_max.min = min;
        }

        if (max > min_max.max) {
            min_max.max = max;
        }
    }

    struct timeval finish_time;
    gettimeofday(&finish_time, NULL);

    double elapsed_time =
        (finish_time.tv_sec - start_time.tv_sec)
        * 1000.0;

    elapsed_time +=
        (finish_time.tv_usec - start_time.tv_usec)
        / 1000.0;

    printf("Min: %d\n", min_max.min);
    printf("Max: %d\n", min_max.max);
    printf("Elapsed time: %fms\n", elapsed_time);

    exit_code = 0;

cleanup:
    // отключ. сигнала таймера
    alarm(0);

    if (active_child_processes > 0) {
        stop_children(child_pids, pnum);
    }

    // очистка временных файлов
    if (with_files && exit_code != 0) {
        remove_temp_files(parent_pid, pnum);
    }

    // закрытие оставшихся каналов
    if (pipes != NULL) {
        for (int i = 0; i < pnum; i++) {
            if (pipes[i][0] >= 0) {
                close(pipes[i][0]);
            }

            if (pipes[i][1] >= 0) {
                close(pipes[i][1]);
            }
        }
    }

    free(child_pids);
    free(pipes);
    free(array);

    return exit_code;
}
