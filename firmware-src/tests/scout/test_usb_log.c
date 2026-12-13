/* USB serial log switch: Off swallows printf, On brings it back on the same stdout. */
#define _DEFAULT_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../main/families/c5_c6_c61/usb_log.h"

static void expect(const char *path, const char *want) {
    char text[64] = {0};
    FILE *f = fopen(path, "r");
    assert(f);
    (void)!fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    assert(strcmp(text, want) == 0);
}

int main(void) {
    assert(!usb_log_wanted(false, 0) && !usb_log_wanted(false, 1));   /* nothing saved: Off by default */
    assert(usb_log_wanted(true, 1) && !usb_log_wanted(true, 0));      /* a saved choice wins */
    char path[] = "/tmp/usb_log_XXXXXX";
    assert(mkstemp(path) >= 0);
    FILE *const out = stdout;
    assert(usb_log_set(true, path));
    printf("before\n");
    assert(usb_log_set(false, path));   /* flushes "before" to the console first */
    printf("hidden\n");
    fflush(stdout);
    expect(path, "before\n");
    assert(stdout == out);              /* the same FILE, so every task's stdout follows */
    assert(usb_log_set(true, path));
    printf("after\n");
    fflush(stdout);
    expect(path, "after\n");            /* back on the console ("w" starts it afresh on the host) */
    remove(path);
    fprintf(stderr, "PASS: USB log Off by default, switch silences and restores stdout\n");
    return 0;
}
