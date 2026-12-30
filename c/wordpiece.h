#ifndef WORDPIECE_C_H
#define WORDPIECE_C_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct wp_vocab wp_vocab;
typedef struct { uint32_t id; size_t start, end; } wp_token;
typedef enum { WP_OK, WP_STOP, WP_INVALID, WP_LIMIT, WP_NOMEM } wp_status;
typedef int (*wp_callback)(wp_token token, void *ctx);

/* Load a copy of the LF/CRLF vocabulary. Free the result with wp_free. */
wp_status wp_load(const uint8_t *bytes, size_t size, wp_vocab **out);
void wp_free(wp_vocab *vocab);
size_t wp_size(const wp_vocab *vocab);

/* Validate input before the first callback. Offsets cover [start,end) bytes.
   Keep data and vocab unchanged. Return nonzero from emit to stop. */
wp_status wp_scan(const wp_vocab *vocab, const uint8_t *data, size_t size,
                  wp_callback emit, void *ctx);
#ifdef __cplusplus
}
#endif
#endif
