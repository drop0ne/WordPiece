#include "../c/wordpiece.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int first(wp_token t, void *ctx)
{
    assert(t.id == 1 && t.start == 0 && t.end == 1);
    ++*(int *)ctx;
    return 1;
}

int main(void)
{
    uint8_t entries[] = "[UNK]\na\n##b";
    wp_vocab *v = NULL;
    assert(wp_load(NULL, 0, &v) == WP_INVALID && !v);
    assert(wp_load(entries, 1, NULL) == WP_INVALID);
    assert(wp_load(entries, sizeof entries - 1, &v) == WP_OK);
    memset(entries, 0, sizeof entries);
    assert(wp_size(v) == 3);
    int calls = 0;
    uint8_t input[] = "ab ab\xff";
    assert(wp_scan(v, input, sizeof input - 1, first, &calls) == WP_INVALID);
    assert(wp_scan(v, NULL, 1, first, &calls) == WP_INVALID);
    assert(wp_scan(v, input, 1, NULL, NULL) == WP_INVALID);
    assert(wp_scan(v, NULL, 0, first, &calls) == WP_OK);
    assert(calls == 0);
    assert(wp_scan(v, input, sizeof input - 2, first, &calls) == WP_STOP);
    assert(calls == 1);
    wp_free(v);
    wp_free(NULL);
    puts("C API passed");
}
