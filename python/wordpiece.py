"""Dependency-free WordPiece inference over strict UTF-8 bytes."""
import re
from types import MappingProxyType
from typing import Iterator, NamedTuple

MAX_VOCAB_BYTES = 8 << 20
MAX_INPUT = 1 << 20
MAX_WORD = 100
_SPACE = b" \t\n\r\v\f"
_WORDS = re.compile(rb"[^ \t\n\r\v\f]+")


class Token(NamedTuple):
    id: int
    start: int
    end: int


def _validate(data, limit):
    if not isinstance(data, bytes):
        raise TypeError("expected bytes")
    if len(data) > limit or b"\x00" in data:
        raise ValueError("size limit or embedded NUL")
    data.decode("utf-8")


class Model:
    def __init__(self, vocab: bytes):
        _validate(vocab, MAX_VOCAB_BYTES)
        if vocab.startswith(b"\xef\xbb\xbf"):
            raise ValueError("unexpected vocabulary BOM")
        n = vocab.count(b"\n") + int(not vocab.endswith(b"\n"))
        if n > 65536:
            raise ValueError("too many entries")
        table = {}
        lengths = (set(), set())
        for line in vocab.split(b"\n")[:n]:
            if len(table) + 1 < n or vocab.endswith(b"\n"):
                line = line.removesuffix(b"\r")
            if (not 1 <= len(line) <= 256 or line == b"##" or line in table
                    or any(ch in _SPACE for ch in line)):
                raise ValueError("invalid vocabulary entry")
            lengths[line.startswith(b"##")].add(len(line))
            table[line] = len(table)
        if b"[UNK]" not in table:
            raise ValueError("missing [UNK]")
        self._ids = MappingProxyType(table)
        self._lengths = tuple(map(frozenset, lengths))
        self._unk = table[b"[UNK]"]

    def __len__(self):
        return len(self._ids)

    def _segment(self, word, start):
        unknown = [Token(self._unk, start, start + len(word))]
        if len(word) > 4 * MAX_WORD:
            return unknown
        at = [i for i, b in enumerate(word) if b & 0xc0 != 0x80]
        if len(at) > MAX_WORD:
            return unknown
        at.append(len(word))
        out = []
        i = 0
        while i < len(at) - 1:
            prefix = b"##" if i else b""
            for j in range(len(at) - 1, i, -1):
                if at[j] - at[i] + len(prefix) not in self._lengths[i != 0]:
                    continue
                raw = word[at[i]:at[j]]
                if i == 0 and raw.startswith(b"##"):
                    continue
                token = self._ids.get(prefix + raw)
                if token is not None and token != self._unk:
                    out.append(Token(token, start + at[i], start + at[j]))
                    i = j
                    break
            else:
                return unknown
        return out

    def encode(self, text: bytes) -> Iterator[Token]:
        """Validate before the first token. Offsets count bytes, not scalars."""
        _validate(text, MAX_INPUT)
        for match in _WORDS.finditer(text):
            yield from self._segment(match[0], match.start())
