#ifndef WORDPIECE_CLI_H
#define WORDPIECE_CLI_H
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

typedef struct { uint8_t *data; size_t n; } buffer;
typedef struct { int compact, started; } output_mode;
static int read_buffer(FILE *source, size_t limit, buffer *out)
{
    size_t capacity = 8192;
    for (;;) {
        if (capacity > limit + 1) capacity = limit + 1;
        void *ptr = realloc(out->data, capacity);
        if (!ptr) return 1;
        out->data = (uint8_t *)ptr;
        out->n += fread(out->data + out->n, 1, capacity - out->n, source);
        if (ferror(source)) return 1;
        if (out->n > limit) return 2;
        if (out->n < capacity) return 0;
        capacity *= 2;
    }
}

static int output(output_mode *mode, uint32_t id, size_t start, size_t end)
{
    if (!mode->compact) return printf("%" PRIu32 "\t%zu\t%zu\n", id, start, end) < 0;
    int rc = printf("%s%" PRIu32, mode->started ? " " : "", id);
    mode->started = 1;
    return rc < 0;
}

static int drive(int argc, char **argv, int (*run)(buffer, buffer, output_mode *))
{
    const char *usage = "Usage: wordpiece [--ids] VOCAB < input\n";
    output_mode mode = {0, 0};
    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        fputs(usage, stdout);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "--ids")) mode.compact = 1;
    else if (argc != 2 || !strncmp(argv[1], "--", 2)) {
        fputs(usage, stderr);
        return 2;
    }
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) < 0 ||
        _setmode(_fileno(stdout), _O_BINARY) < 0) return 1;
#endif
    FILE *file = fopen(argv[argc - 1], "rb");
    if (!file) { fputs("could not open vocabulary\n", stderr); return 1; }
    buffer vocab = {NULL, 0}, input = {NULL, 0};
    int status = read_buffer(file, 8388608, &vocab);
    if (fclose(file)) status = 1;
    if (!status) status = read_buffer(stdin, 1048576, &input);
    if (!status) status = run(vocab, input, &mode);
    free(input.data);
    free(vocab.data);
    if (!status && mode.compact && putchar('\n') == EOF) status = 1;
    if (fflush(stdout)) status = 1;
    if (status) fputs(status == 2 ? "invalid vocabulary, input or limit\n" :
                      "I/O or allocation failure\n", stderr);
    return status;
}
#endif
