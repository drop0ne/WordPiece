"""Independent reference, direct API and command-line equivalence tests."""
from pathlib import Path
from random import Random
import re
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "python"))
from wordpiece import Model, Token

COMMANDS = [
    [ROOT / "build/wordpiece-c"],
    [ROOT / "build/wordpiece-cpp"],
    [sys.executable, ROOT / "python/wordpiece_cli.py"],
]
RUNS = 0
EXAMPLE = (ROOT / "examples/vocab.txt").read_bytes()


def reference(vocab, data):
    """Slow Unicode scalar oracle using prefix comparison against every entry."""
    text = data.decode()
    table = vocab.decode().splitlines()
    rows = []
    for found in re.finditer(r"[^ \t\n\r\v\f]+", text):
        word = found.group()
        left = len(text[:found.start()].encode())
        pos = left
        parts = []
        while word:
            candidates = []
            for i, item in enumerate(table):
                if item == "[UNK]" or item.startswith("##") != bool(parts):
                    continue
                piece = item[2:] if parts else item
                if word.startswith(piece):
                    candidates.append((len(piece), i, piece))
            if not candidates:
                parts = [(table.index("[UNK]"), left, left + len(found.group().encode()))]
                break
            length, token, piece = max(candidates)
            parts.append((token, pos, pos + len(piece.encode())))
            pos += len(piece.encode())
            word = word[length:]
        rows.extend(parts)
    return b"".join(f"{i}\t{a}\t{b}\n".encode() for i, a, b in rows)


class Tests(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name) / "vocab file.txt"

    def check(self, vocab, data, wanted=b"", status=0, compact=False, args=None):
        global RUNS
        if vocab is not None:
            self.path.write_bytes(vocab)
        if args is None:
            args = (["--ids"] if compact else []) + [self.path]
        for cmd in COMMANDS:
            with self.subTest(program=cmd[0], input=data[:20], args=args):
                RUNS += 1
                result = subprocess.run(cmd + args, input=data, capture_output=True, timeout=30)
                self.assertEqual(result.returncode, status, result.stderr)
                self.assertEqual(result.stdout, wanted)
                self.assertEqual(bool(result.stderr), bool(status))

    def test_python(self):
        model = Model(EXAMPLE)
        self.assertEqual(len(model), 11)
        self.assertEqual(list(model.encode(b"playing")), [Token(1, 0, 4), Token(2, 4, 7)])
        with self.assertRaises(ValueError):
            next(model.encode(b"playing \xff"))
        with self.assertRaises(TypeError):
            next(model.encode("playing"))

    def test_expected(self):
        self.check(EXAMPLE, "playing café 世界\nunfairly xx".encode(),
                   b"1\t0\t4\n2\t4\t7\n8\t8\t13\n9\t14\t17\n10\t17\t20\n"
                   b"5\t21\t23\n6\t23\t27\n7\t27\t29\n0\t30\t32\n")
        self.check(EXAMPLE.replace(b"\n", b"\r\n"), b"played play! PLAY playx", b"1 3 0 0 0\n",
                   compact=True)
        self.check(b"a\n[UNK]\nab\n##bc", b"abc a ##bc", b"1 0 1\n", compact=True)
        self.check(b"a\n[UNK]\n##b\n##c", b"a\rb\vab\fabc\tc\n", b"0 1 0 2 0 2 3 1\n",
                   compact=True)
        self.check(EXAMPLE, b" \t\n")
        self.check(EXAMPLE, b"", b"\n", compact=True)
        self.check(b"[UNK]\nplay\n##!\n##x", b"[UNK]x play!", b"0 1 2\n", compact=True)
        self.check("x\n[UNK]\nx\u00a0x".encode(), "x\u00a0x".encode(), b"2\n", compact=True)

    def test_limits(self):
        vocab = "界\n##界\n[UNK]".encode()
        self.check(vocab, ("界" * 100 + " " + "界" * 101).encode(),
                   b"0 " + b"1 " * 99 + b"2\n", compact=True)
        large = b"[UNK]\n" + b"".join(f"t{i}\n".encode() for i in range(65535))
        self.check(large, b"t65534", b"65535\n", compact=True)
        self.check(large + b"more\n", b"", status=2)
        self.check(b"[UNK]\n" + b"y" * 256, b"", b"")
        self.check(b"[UNK]\n" + b"y" * 257, b"", status=2)
        self.check(EXAMPLE, b"z" * 1048576, b"0\t0\t1048576\n")
        self.check(EXAMPLE, b"z" * 1048577, status=2)
        self.check(b"x" * 8388609, b"", status=2)

    def test_errors(self):
        self.check(None, b"", status=1)
        for v in [b"", b"abc\n", b"[UNK]\n##", b"[UNK]\n\n", b"[UNK]\na\r",
                  b"[UNK]\na b", b"[UNK]\nx\tx", b"[UNK]\n[UNK]", b"x\n[UNK]\nx\n",
                  b"\xef\xbb\xbf[UNK]", b"[UNK]\n\x00", b"[UNK]\n\xed\xa0\x80"]:
            self.check(v, b"play", status=2)
        for bad in [b"\0", b"\xc0\xaf", b"\xe0\x9f\xbf", b"\xff", b"\xed\xa0\x80",
                    b"\xf4\x90\x80\x80", b"\xf0\x8f\xbf\xbf", b"\xf0\x9f\x80"]:
            self.check(EXAMPLE, b"play " + bad, status=2)
        for args in [[], ["--ids"], ["--bad", self.path]]:
            self.check(EXAMPLE, b"", status=2, args=args)

    def test_seeded_reference(self):
        rng = Random(730)
        alphabet = "abé日🌔"
        for _ in range(8):
            entries = sorted({rng.choice(["", "##"]) +
                              "".join(rng.choices(alphabet, k=rng.randrange(1, 5)))
                              for _ in range(60)}) + ["[UNK]"]
            rng.shuffle(entries)
            vocab = "\n".join(entries).encode()
            data = "".join(rng.choices(alphabet + " \r\t\n", k=2048)).encode()
            self.check(vocab, data, reference(vocab, data))


if __name__ == "__main__":
    suite = unittest.main(verbosity=2, exit=False)
    print(f"CLI invocations: {RUNS}")
    sys.exit(not suite.result.wasSuccessful())
