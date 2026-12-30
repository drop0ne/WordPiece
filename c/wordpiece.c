#include "wordpiece.h"
#include <stdlib.h>
#include <string.h>

_Static_assert(SIZE_MAX >= UINT32_MAX, "need 32-bit size_t or larger");
enum { MIB = 1048576, MAX_IDS = 65536, MAX_TOKEN = 256, MAX_WORD = 100 };
typedef struct { const uint8_t *data; size_t size; uint32_t id; } entry;
struct wp_vocab {
    uint8_t *storage;
    entry *table;
    size_t count;
    uint32_t unknown;
    uint8_t lengths[2][MAX_TOKEN + 1];
};

static int space(uint8_t b) { return b == 32 || (b >= 9 && b <= 13); }

static int valid(const uint8_t *s, size_t size)
{
    for (size_t i = 0; i < size;) {
        uint8_t b = s[i++];
        if (b && b < 128) continue;
        if (b < 0xc2 || b > 0xf4) return 0;
        unsigned n = b < 0xe0 ? 1u : b < 0xf0 ? 2u : 3u;
        if (size - i < n ||
            (b == 0xe0 && s[i] < 0xa0) || (b == 0xed && s[i] >= 0xa0) ||
            (b == 0xf0 && s[i] < 0x90) || (b == 0xf4 && s[i] >= 0x90)) return 0;
        for (unsigned j = 0; j < n; ++j)
            if ((s[i++] & 0xc0u) != 0x80u) return 0;
    }
    return 1;
}

static int compare(const void *x, const void *y)
{
    const entry *a = x, *b = y;
    int cmp = memcmp(a->data, b->data, a->size < b->size ? a->size : b->size);
    return cmp ? cmp : (a->size > b->size) - (a->size < b->size);
}

size_t wp_size(const wp_vocab *v) { return v ? v->count : 0; }
void wp_free(wp_vocab *v)
{
    if (v) {
        free(v->table);
        free(v->storage);
        free(v);
    }
}

wp_status wp_load(const uint8_t *bytes, size_t size, wp_vocab **out)
{
    if (!out) return WP_INVALID;
    *out = NULL;
    if (!bytes || !size) return WP_INVALID;
    if (size > 8 * MIB) return WP_LIMIT;
    if (!valid(bytes, size) || (size >= 3 && !memcmp(bytes, "\xef\xbb\xbf", 3)))
        return WP_INVALID;
    size_t count = bytes[size - 1] != '\n';
    for (size_t i = 0; i < size; ++i)
        if (bytes[i] == '\n' && ++count > MAX_IDS) return WP_LIMIT;
    wp_vocab *v = calloc(1, sizeof *v);
    if (!v) return WP_NOMEM;
    v->storage = malloc(size);
    v->table = malloc(count * sizeof *v->table);
    if (!v->storage || !v->table) { wp_free(v); return WP_NOMEM; }
    memcpy(v->storage, bytes, size);
    v->unknown = UINT32_MAX;
    for (size_t i = 0; i < size;) {
        size_t start = i;
        while (i < size && bytes[i] != '\n') ++i;
        size_t length = i - start;
        if (i < size) {
            if (length && bytes[i - 1] == '\r') --length;
            ++i;
        }
        if (!length) goto invalid;
        if (length > MAX_TOKEN) { wp_free(v); return WP_LIMIT; }
        const uint8_t *p = v->storage + start;
        for (size_t j = 0; j < length; ++j)
            if (space(p[j])) goto invalid;
        int suffix = length >= 2 && p[0] == '#' && p[1] == '#';
        if (suffix && length == 2) goto invalid;
        entry e = {p, length, (uint32_t)v->count};
        v->table[v->count++] = e;
        v->lengths[suffix][length] = 1;
        if (length == 5 && !memcmp(p, "[UNK]", 5)) v->unknown = e.id;
    }
    if (v->unknown == UINT32_MAX) goto invalid;
    qsort(v->table, v->count, sizeof(entry), compare);
    for (size_t i = 1; i < v->count; ++i)
        if (!compare(v->table + i - 1, v->table + i)) goto invalid;
    *out = v;
    return WP_OK;
invalid:
    wp_free(v);
    return WP_INVALID;
}

/* Buffer tentative pieces until all of the word matches. */
static size_t segment(const wp_vocab *v, const uint8_t *data, const size_t *at,
                      size_t chars, wp_token *pieces)
{
    if (chars > MAX_WORD) return 0;
    size_t used = 0;
    uint8_t key[MAX_TOKEN] = {'#', '#'};
    for (size_t i = 0; i < chars;) {
        size_t prefix = i ? 2u : 0u;
        const entry *hit = NULL;
        size_t j = chars;
        for (; j > i; --j) {
            size_t n = at[j] - at[i];
            if (n + prefix > MAX_TOKEN || !v->lengths[i != 0][n + prefix]) continue;
            if (!i && n >= 2 && data[at[i]] == '#' && data[at[i] + 1] == '#') continue;
            memcpy(key + prefix, data + at[i], n);
            entry target = {key, n + prefix, 0};
            hit = bsearch(&target, v->table, v->count, sizeof(entry), compare);
            if (hit && hit->id != v->unknown) break;
            hit = NULL;
        }
        if (!hit) return 0;
        pieces[used++] = (wp_token){hit->id, at[i], at[j]};
        i = j;
        key[0] = key[1] = '#';
    }
    return used;
}

wp_status wp_scan(const wp_vocab *v, const uint8_t *data, size_t size,
                  wp_callback emit, void *ctx)
{
    if (!v || (!data && size) || !emit) return WP_INVALID;
    if (size > MIB) return WP_LIMIT;
    if (!valid(data, size)) return WP_INVALID;
    size_t at[MAX_WORD + 1];
    wp_token pieces[MAX_WORD];
    for (size_t i = 0; i < size;) {
        if (space(data[i])) { ++i; continue; }
        size_t start = i, chars = 0;
        while (i < size && !space(data[i])) {
            if ((data[i] & 0xc0u) != 0x80u) {
                if (chars < MAX_WORD) at[chars] = i;
                ++chars;
            }
            ++i;
        }
        if (chars <= MAX_WORD) at[chars] = i;
        size_t n = segment(v, data, at, chars, pieces);
        if (!n) pieces[n++] = (wp_token){v->unknown, start, i};
        for (size_t j = 0; j < n; ++j)
            if (emit(pieces[j], ctx)) return WP_STOP;
    }
    return WP_OK;
}
