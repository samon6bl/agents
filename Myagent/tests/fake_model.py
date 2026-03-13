#!/usr/bin/env python3

import sys


def main() -> int:
    prompt = sys.stdin.read()

    if "EXIT_CODE 0\nhello world\n" in prompt:
        sys.stdout.write("<final>completed smoke test</final>\n")
        return 0

    if "python3 -c" in prompt:
        sys.stdout.write(
            "<tool name=\"bash\"><command>cat hello.txt</command></tool>\n"
        )
        return 0

    if "EXIT_CODE 0\nhello\n" in prompt:
        sys.stdout.write(
            "<tool name=\"bash\"><command>python3 -c \"from pathlib import Path; Path('hello.txt').write_text('hello world\\\\n')\"</command></tool>\n"
        )
        return 0

    if "printf 'hello\\n' > hello.txt" in prompt:
        sys.stdout.write(
            "<tool name=\"bash\"><command>cat hello.txt</command></tool>\n"
        )
        return 0

    sys.stdout.write(
        "<tool name=\"bash\"><command>printf 'hello\\n' > hello.txt && printf 'wrote hello\\n'</command></tool>\n"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
