#include <stdio.h>
#include <ulib.h>
#include <error.h>

// lab5 Challenge 2411690: COW permission protection test

static const volatile char readonly_data[]
    __attribute__((section(".rodata"))) = "COW";

int main(void)
{
    int pid, code;

    cprintf("===== COW protection test start =====\n");

    assert(readonly_data[0] == 'C');

    pid = fork();
    assert(pid >= 0);

    if (pid == 0) {

        cprintf("Child attempts to write a read-only page.\n");

        // Attempt a prohibited write.
        volatile char *ptr = (volatile char *)readonly_data;
        *ptr = 'X';

        // This line should never be reached.
        cprintf("ERROR: read-only page was modified!\n");

        exit(0);
    }

    assert(waitpid(pid, &code) == 0);

    cprintf("Child exit code: %d\n", code);

    // The illegal write must terminate the child.
    assert(code == -E_KILLED);

    // The parent's read-only data must remain unchanged.
    assert(readonly_data[0] == 'C');

    cprintf("Test 6: read-only page protection PASS\n");
    cprintf("===== COW protection test pass =====\n");

    return 0;
}
