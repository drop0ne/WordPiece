"""Emit WordPiece spans or space-separated IDs."""
import sys
from wordpiece import Model, MAX_INPUT, MAX_VOCAB_BYTES


def main(args):
    usage = "Usage: wordpiece [--ids] VOCAB < input"
    if args == ["--help"]:
        print(usage)
        return 0
    compact = len(args) == 2 and args[0] == "--ids"
    if not compact and (len(args) != 1 or args[0].startswith("--")):
        print(usage, file=sys.stderr)
        return 2
    dest = sys.stdout.buffer
    try:
        with open(args[-1], "rb") as f:
            model = Model(f.read(MAX_VOCAB_BYTES + 1))
        first = True
        for token in model.encode(sys.stdin.buffer.read(MAX_INPUT + 1)):
            if compact:
                line = ("" if first else " ") + str(token.id)
                first = False
            else:
                line = f"{token.id}\t{token.start}\t{token.end}\n"
            dest.write(line.encode("ascii"))
        if compact:
            dest.write(b"\n")
        dest.flush()
    except ValueError:
        print("invalid vocabulary, input or limit", file=sys.stderr)
        return 2
    except (OSError, MemoryError):
        print("I/O or allocation failure", file=sys.stderr)
        try:
            dest.close()
        except OSError:
            pass
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
