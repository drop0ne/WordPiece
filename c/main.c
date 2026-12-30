#include "wordpiece.h"
#include "../cli/driver.h"
static int emit(wp_token token, void *ctx)
{
    return output(ctx, token.id, token.start, token.end);
}
static int run(buffer vocab, buffer text, output_mode *mode)
{
    wp_vocab *model = NULL;
    wp_status s = wp_load(vocab.data, vocab.n, &model);
    if (s == WP_OK) s = wp_scan(model, text.data, text.n, emit, mode);
    wp_free(model);
    if (s == WP_OK) return 0;
    return s == WP_STOP || s == WP_NOMEM ? 1 : 2;
}
int main(int argc, char **argv) { return drive(argc, argv, run); }
