#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>

int main(void)
{
    pid_t pid = fork();

    if (pid < 0)
    {
        perror("fork");
        return 1;
    }

    if (pid == 0)
    {
        printf("Child: PID = %d, PPID = %d\n",
               getpid(), getppid());

        printf("Child process finished\n");
        exit(0);
    }
    else
    {
        printf("Parent: PID = %d\n", getpid());
        printf("Child PID = %d\n", pid);

        printf("Waiting 30 seconds before waitpid()\n");
        fflush(stdout);

        sleep(30);

        if (waitpid(pid, NULL, 0) == -1)
        {
            perror("waitpid");
            return 1;
        }

        printf("Zombie process removed\n");
        sleep(10);
    }

    return 0;
}
