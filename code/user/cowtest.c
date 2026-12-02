#include <stdio.h>
#include <ulib.h>

// lab5 Challenge 2411690: Copy on Write test

static volatile int shared_data = 100;
static volatile int exit_code = -1;

int main(void)
{
    int pid, code;

    cprintf("===== COW test start =====\n");

    // Test 1: child writes, parent remains unchanged.
    shared_data = 100;

    pid = fork();
    assert(pid >= 0);

    if (pid == 0) {
        assert(shared_data == 100);

        shared_data = 200;
        assert(shared_data == 200);

        exit(0);
    }

    assert(waitpid(pid, &code) == 0);
    assert(code == 0);
    assert(shared_data == 100);

    cprintf("Test 1: child write isolation PASS\n");


    // Test 2: parent writes, child remains unchanged.
    shared_data = 300;

    pid = fork();
    assert(pid >= 0);

    if (pid == 0) {
        for (int i = 0; i < 10; i++) {
            yield();
        }

        assert(shared_data == 300);
        exit(0);
    }

    shared_data = 400;
    assert(shared_data == 400);

    assert(waitpid(pid, &code) == 0);
    assert(code == 0);

    cprintf("Test 2: parent write isolation PASS\n");


    // Test 3: write after the other process exits.
    shared_data = 500;

    pid = fork();
    assert(pid >= 0);

    if (pid == 0) {
        assert(shared_data == 500);
        exit(0);
    }

    assert(waitpid(pid, &code) == 0);
    assert(code == 0);

    shared_data = 600;
    assert(shared_data == 600);

    cprintf("Test 3: single reference write PASS\n");


    // Test 4: nested fork.
    shared_data = 700;

    pid = fork();
    assert(pid >= 0);

    if (pid == 0) {
        int child_pid = fork();
        assert(child_pid >= 0);

        if (child_pid == 0) {
            assert(shared_data == 700);

            shared_data = 800;
            assert(shared_data == 800);

            exit(0);
        }

        assert(waitpid(child_pid, &code) == 0);
        assert(code == 0);
        assert(shared_data == 700);

        shared_data = 900;
        assert(shared_data == 900);

        exit(0);
    }

    assert(waitpid(pid, &code) == 0);
    assert(code == 0);
    assert(shared_data == 700);

    cprintf("Test 4: nested fork PASS\n");


    // Test 5: kernel writes to user memory.
    exit_code = -1;

    pid = fork();
    assert(pid >= 0);

    if (pid == 0) {
        assert(exit_code == -1);
        exit(123);
    }

    assert(waitpid(pid, (int *)&exit_code) == 0);
    assert(exit_code == 123);

    cprintf("Test 5: kernel write to user memory PASS\n");

    cprintf("===== COW test pass =====\n");

    return 0;
}
