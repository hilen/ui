#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static jmp_buf failed;

// The generated tests call exit on an assertion or an unhandled error.
#define exit(status) longjmp(failed, status)
#define main hilen_single_test
#include "program.c"
#undef main
#undef exit

void hl_suite_begin(unsigned index, unsigned count, const char *test);
bool hl_suite_end(bool passed);

static const struct {
    const char *name;
    void (*run)(void);
} tests[] = {
#include "suite_cases.h"
};

static bool run_case(unsigned index) {
    if (setjmp(failed)) return false;
    tests[index].run();
    return true;
}

int main(int argc, char **argv) {
    hilen_keep_args(argc, argv, 0);
    if (setenv("UI_TEST_VISIBLE", "1", 1) != 0) return 1;
    if (argc > 1 && strcmp(argv[1], "--human") == 0 && setenv("UI_TEST_HUMAN", "1", 1) != 0) return 1;
    unsetenv("UI_TEST_SHOTS");
    unsetenv("UI_TEST_RECORD_COLORS");
    unsigned count = sizeof(tests) / sizeof(tests[0]);
    unsigned errors = 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (unsigned i = 0; i < count; i++) {
        if (!hl_font_fallback(NULL, 0) || !hl_emoji_fallback(false)) return 1;
        hl_system_fallback(false);
        hl_suite_begin(i + 1, count, tests[i].name);
        printf("%u / %u %s\n", i + 1, count, tests[i].name);
        bool passed = run_case(i);
        if (!passed) {
            errors++;
            fprintf(stderr, "failed %s\n", tests[i].name);
        }
        if (!hl_suite_end(passed)) return 1;
    }
    printf("%u passed, %u failed\n", count - errors, errors);
    return errors != 0;
}
