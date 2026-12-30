# WordPiece 0.1.0

**Copyright © 2026 Jacob Dougherty. All rights reserved.**

This code is public for researchers and testers. For licensing and permissions,
contact [drop0ne@outlook.com](mailto:drop0ne@outlook.com). I’m open to fair,
good-faith proposals. [Read the full notice](LICENSE).

Tokenize UTF-8 text with a fixed, user-supplied WordPiece vocabulary.
Each offline library uses only its language standard library. The bundled
vocabulary is a small original fixture for tests and examples. This release
implements inference only. It does not train or modify vocabularies.

## Try it

From this directory with a POSIX shell, Make, C11 and C++17 compilers and
Python 3.9 or newer, run the following. The Python CLI also runs by itself.

~~~sh
make
printf 'playing café 世界\nunfairly xx' | ./build/wordpiece-c --ids examples/vocab.txt
printf 'playing café 世界\nunfairly xx' | ./build/wordpiece-cpp --ids examples/vocab.txt
printf 'playing café 世界\nunfairly xx' | python3 python/wordpiece_cli.py --ids examples/vocab.txt
~~~

Each command writes **1 2 8 9 10 5 6 7 0** and LF. The word playing
maps to play and ##ing. The entire unmatched word xx maps to [UNK].

Omit --ids for one line per token. Each line has the decimal ID, start
and end separated by tabs. Offsets count original UTF-8 bytes from zero.
The end is excluded. The synthetic ## prefix consumes no input. An input
with no tokens yields zero span lines or a single LF in ID mode. Exit
codes are 0 for success, 1 for I/O or allocation failure and 2 for bad
usage, vocabulary, input or size limit. Discard output on failure.

## Interoperable vocabulary

- Supply a binary file containing strict UTF-8 without a leading BOM or
  embedded NUL. Each LF or CRLF ends a token. The final line can omit its
  terminator. IDs are zero-based line numbers. Keep that order alongside
  model weights. The file contains no header or comment lines.
- Set exactly one entry to [UNK] at any line. That ID is reserved for
  unknown words. The literal spelling [UNK] is not recognized as a
  control directive in input.
- A token starting with ## matches only after the first piece in a word.
  Remove those two bytes to obtain its surface spelling. Reject the empty
  suffix ##, empty rows, duplicate entries and ASCII whitespace within
  entries. Matching is byte-exact and case-sensitive.
- The vocabulary is limited to 8 MiB, 65,536 entries and 256 bytes per
  entry including any continuation prefix. The per-call text limit is
  1 MiB. The CLI reads a bounded buffer and validates the input before
  returning tokens. Treat model and text bytes as immutable during calls.

## Segmentation rules and limitations

1. Validate strict UTF-8 and reject NUL. Split at ASCII byte 32 and bytes
   9 through 13. Skip these separators. Preserve punctuation, Unicode
   whitespace outside that set, letter case and normalization forms.
2. A word longer than 100 Unicode scalar values becomes one [UNK].
   Otherwise, from its start take the longest initial entry that matches.
   For each following position take the longest continuation match. A
   candidate never ends inside a UTF-8 character.
3. If any position fails, discard partial matches for this word and
   emit one [UNK] with its full span. There is no backtracking. Given
   entries a, ab and ##bc but no ##c, the input abc becomes [UNK].
4. For larger corpora, split at ASCII whitespace and add each chunk's
   starting byte offset to its spans. Inside-word splits can change IDs.

Skipped separators and fallback make IDs alone lossy. Retain the source
for exact reconstruction. These rules omit case folding, punctuation
splitting, special control token handling and accent stripping. Check the
preprocessing required by a specific language model before using its
vocabulary. Worst-case search examines up to a quadratic number of
candidate spans per word, bounded by the 100-scalar limit. Benchmark
unusual vocabulary distributions separately.

## Independent use

Copy only the files for the selected language. The shared native CLI
driver in cli/driver.h is unnecessary for imports. Run the examples from
a directory containing the copied files.

| Language | Files |
| --- | --- |
| C11 | c/wordpiece.c and c/wordpiece.h |
| C++17 | cpp/wordpiece.hpp |
| Python 3.9+ | python/wordpiece.py |

### C11

~~~c
#include "wordpiece.h"
#include <stdio.h>
static int emit(wp_token token, void *ctx) {
    (void)ctx;
    return printf("%u\n", (unsigned)token.id) < 0;
}
int main(void) {
    const uint8_t vocab[] = "[UNK]\nplay\n##ing";
    const uint8_t input[] = "playing";
    wp_vocab *model = NULL;
    if (wp_load(vocab, sizeof vocab - 1, &model) != WP_OK) return 1;
    wp_status result = wp_scan(model, input, sizeof input - 1, emit, NULL);
    wp_free(model);
    return result == WP_OK ? 0 : 1;
}
~~~

Compile with wordpiece.c. wp_load copies vocabulary bytes. Release the
model using wp_free. wp_size gives the number of IDs. A nonzero callback
stops immediately with WP_STOP. WP_INVALID, WP_LIMIT and WP_NOMEM signal
validation, resource or allocation failures. Empty input permits a null
data pointer at length zero. An emit callback is always required.

### C++17

~~~cpp
#include "wordpiece.hpp"
#include <cassert>
int main() {
    auto model = wordpiece::Model::load("[UNK]\nplay\n##ing");
    auto tokens = model.encode("playing");
    assert(model.size() == 3 && tokens.size() == 2);
    assert(tokens[1].id == 2 && tokens[1].start == 4 && tokens[1].end == 7);
}
~~~

The header owns the lookup map. encode returns a vector of Token objects.
Use length-aware string views for arbitrary data. Malformed input throws
std::invalid_argument. Size and allocation failures throw std::length_error
and std::bad_alloc respectively.

### Python

~~~python
from wordpiece import Model, Token

model = Model(b"[UNK]\nplay\n##ing")
assert len(model) == 3
assert list(model.encode(b"playing")) == [Token(1, 0, 4), Token(2, 4, 7)]
~~~

Pass bytes to the constructor and encode. The iterator validates input
on first use. Wrong types raise TypeError. Malformed or oversized data
raises ValueError. Allocation failures propagate as MemoryError.

## Verification and measurements

Run **make test** for direct library tests and 144 CLI checks across
the three implementations. The suite compares an independent Unicode
prefix oracle on seeded data. Other checks cover bad UTF-8, size limits,
unknown words, whole-word rollback, literal punctuation, highest ID and
invalid or missing vocabularies.

Run **make bench** to repeat the synthetic benchmark. The fixture uses
the supplied 11-entry vocabulary and repeats a mixed-script sentence
30,000 times. Each run checks all 270,000 output IDs for 990,000 input
bytes. The following medians include launch and pipe overhead on a
shared Linux x86-64 host with GCC/G++ 14.2 at -O2 and Python 3.12.16.

| Implementation | Median seconds over three runs |
| --- | ---: |
| C | 0.0774 |
| C++ | 0.1309 |
| Python | 1.1229 |

To repeat the address and undefined-behavior sanitizer checks with GCC
on Linux, use the following. Leak detection was disabled because the
test environment uses tracing.

~~~sh
make clean
flags='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie'
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  make test CFLAGS="$flags" CXXFLAGS="$flags"
make clean
~~~

## Version history

0.1.0 · 2026-12-30 · Initial release with fixed-vocabulary
greedy segmentation, unknown fallback, byte spans and offline tests.
