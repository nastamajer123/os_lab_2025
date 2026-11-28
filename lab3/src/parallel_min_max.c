#include <ctype.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <getopt.h>

#include "find_min_max.h"
#include "utils.h"

int main(int argc, char **argv) {
  int seed = -1;
  int array_size = -1;
  int pnum = -1;
  bool with_files = false;

  while (true) {
    static struct option options[] = {{"seed", required_argument, 0, 0},
                                      {"array_size", required_argument, 0, 0},
                                      {"pnum", required_argument, 0, 0},
                                      {"by_files", no_argument, 0, 'f'},
                                      {0, 0, 0, 0}};

    int option_index = 0;
    int c = getopt_long(argc, argv, "f", options, &option_index);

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
          case 3:
            with_files = true;
            break;

          default:
            printf("Index %d is out of options\n", option_index);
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
    printf("Usage: %s --seed \"num\" --array_size \"num\" --pnum \"num\" \n",
           argv[0]);
    return 1;
  }

  if (pnum > array_size) {
    printf("pnum must not exceed array_size\n");
    return 1;
  }

  int *array = malloc(sizeof(int) * (size_t)array_size);
  if (array == NULL) {
    perror("malloc");
    return 1;
  }

  GenerateArray(array, array_size, seed);
  int active_child_processes = 0;

  // каналы для передачи результатов
  int (*pipes)[2] = NULL;
  if (!with_files) {
    pipes = malloc(sizeof(*pipes) * (size_t)pnum);
    if (pipes == NULL) {
      perror("malloc pipes");
      free(array);
      return 1;
    }
  }

  pid_t parent_pid = getpid();

  struct timeval start_time;
  gettimeofday(&start_time, NULL);

  for (int i = 0; i < pnum; i++) {
    if (!with_files && pipe(pipes[i]) == -1) {
      perror("pipe");
      return 1;
    }

    pid_t child_pid = fork();

    if (child_pid >= 0) {
      // successful fork

      if (child_pid == 0) {
        // child process

        // определение части массива для процесса
        unsigned int begin =
            (unsigned int)((long long)i * array_size / pnum);
        unsigned int end =
            (unsigned int)((long long)(i + 1) * array_size / pnum);
        struct MinMax part = GetMinMax(array, begin, end);

        if (with_files) {
          // use files here
          char filename[64];

          snprintf(filename, sizeof(filename),
                   "minmax_%ld_%d.tmp",
                   (long)parent_pid, i);

          FILE *file = fopen(filename, "w");

          if (file == NULL) {
            perror("fopen");
            return 1;
          }

          if (fprintf(file, "%d %d\n",
                      part.min, part.max) < 0) {
            perror("write file");
            fclose(file);
            return 1;
          }

          if (fclose(file) != 0) {
            perror("fclose");
            return 1;
          }

        } else {
          // use pipe here
          close(pipes[i][0]);

          for (int j = 0; j < i; j++) {
            close(pipes[j][0]);
          }

          if (write(pipes[i][1], &part,
                    sizeof(part)) != sizeof(part)) {
            perror("write pipe");
            return 1;
          }

          close(pipes[i][1]);
        }

        return 0;
      }

      active_child_processes += 1;

      if (!with_files) {
        close(pipes[i][1]);
      }

    } else {
      printf("Fork failed!\n");
      return 1;
    }
  }

  // ожидание завершения дочерних процессов
  while (active_child_processes > 0) {
    int status;

    if (wait(&status) == -1 ||
        !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0) {
      fprintf(stderr, "Child process failed\n");
      return 1;
    }

    active_child_processes -= 1;
  }

  struct MinMax min_max;
  min_max.min = INT_MAX;
  min_max.max = INT_MIN;

  for (int i = 0; i < pnum; i++) {
    int min = INT_MAX;
    int max = INT_MIN;

    if (with_files) {
      // read from files

      char filename[64];

      snprintf(filename, sizeof(filename),
               "minmax_%ld_%d.tmp",
               (long)parent_pid, i);

      FILE *file = fopen(filename, "r");

      if (file == NULL) {
        perror("fopen");
        return 1;
      }

      if (fscanf(file, "%d %d", &min, &max) != 2) {
        fprintf(stderr,
                "Could not read min/max from %s\n",
                filename);
        fclose(file);
        return 1;
      }

      fclose(file);
      remove(filename);

    } else {
      // read from pipes

      struct MinMax part;

      if (read(pipes[i][0], &part,
               sizeof(part)) != sizeof(part)) {
        perror("read pipe");
        return 1;
      }

      close(pipes[i][0]);

      min = part.min;
      max = part.max;
    }

    if (min < min_max.min) min_max.min = min;
    if (max > min_max.max) min_max.max = max;
  }

  struct timeval finish_time;
  gettimeofday(&finish_time, NULL);

  double elapsed_time =
      (finish_time.tv_sec - start_time.tv_sec) * 1000.0;

  elapsed_time +=
      (finish_time.tv_usec - start_time.tv_usec) / 1000.0;

  free(array);
  free(pipes);

  printf("Min: %d\n", min_max.min);
  printf("Max: %d\n", min_max.max);
  printf("Elapsed time: %fms\n", elapsed_time);

  fflush(NULL);
  return 0;
}
