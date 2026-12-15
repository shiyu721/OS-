#include <ulib.h>
#include <stdio.h>

// lab6 Challenge 1 2411690: finite mixed CPU bursts, with cooperative yields.
#define N 4
static void burst(unsigned int rounds)
{
    volatile unsigned int x = 1;
    for (unsigned int i = 0; i < rounds; i++) x = x * 1664525U + 1013904223U;
}
int main(void)
{
    const unsigned int work[N] = {6000000, 1000000, 3000000, 2000000};
    int pids[N], born[N];
    int begin = gettime_msec();
    for (int i = 0; i < N; i++) {
        born[i] = gettime_msec();
        int pid = fork();
        if (pid == 0) {
            int first = gettime_msec();
            for (int j = 0; j < 3; j++) {
                burst(work[i]);
                if (j < 2) yield();
            }
            int end = gettime_msec();
            cprintf("bench job=%d response=%d turnaround=%d finish=%d\n", i,
                    first - born[i], end - born[i], end - begin);
            exit(end - born[i]);
        }
        if (pid < 0) panic("schedbench fork failed");
        pids[i] = pid;
    }
    int sum = 0;
    for (int i = 0; i < N; i++) {
        int status = 0;
        if (waitpid(pids[i], &status) != 0) panic("schedbench wait failed");
        sum += status;
    }
    cprintf("bench mean turnaround=%d ms elapsed=%d ms jobs=%d\n", sum/N, gettime_msec()-begin, N);
    return 0;
}
