#!/usr/bin/env python3
"""Deterministic seed corpus generator for the fuzz_import target.

Creates files under the directory given as the first argument. The corpus
contains valid records, boundary values, malformed layouts and raw byte
patterns, so libFuzzer starts from a meaningful state instead of empty input.
"""
import os
import random
import sys

INT64_MAX = 2**63 - 1
INT32_MAX = 2**31 - 1


def add(files, data: bytes) -> None:
    files.append(data)


def build() -> list[bytes]:
    files: list[bytes] = []

    # Every single byte value: catches tokenizer/format edge cases.
    for value in range(256):
        add(files, bytes([value]))

    # Valid records around field lengths and numeric boundaries.
    for sku_len in (1, 2, 14, 15):
        for name_len in (1, 2, 62, 63):
            sku = ("S" * sku_len).encode()
            name = ("N" * name_len).encode()
            add(files, sku + b"," + name + b",1000,5")

    for price in (0, 1, -1, INT32_MAX, INT64_MAX, -INT64_MAX):
        add(files, f"BOOK,Book,{price},5".encode())
    for stock in (0, 1, -1, INT32_MAX):
        add(files, f"BOOK,Book,1000,{stock}".encode())

    # Huge price is the seed for the checked-arithmetic path in pricing.
    add(files, f"HUGE,Huge,{INT64_MAX},1".encode())
    add(files, f"HUGE,Huge,{INT64_MAX - 1},2".encode())

    # Malformed layouts and separators.
    for line in (
        b"",
        b",",
        b",,",
        b",,,",
        b"BOOK",
        b"BOOK,",
        b"BOOK,Book",
        b"BOOK,Book,1000",
        b"BOOK,Book,1000,5,junk",
        b"BOOK,,1000,5",
        b",Book,1000,5",
        b"BOOK,Book,1000,5 ",
        b"BOOK,Book,1000,5\t",
        b"BOOK,Book,1000,5   \t\r\n",
        b"BOOK,Book, 1000,5",
        b"BOOK,Book,+1000,5",
        b"BOOK,Book,1e5,5",
        b"BOOK,Book,0x10,5",
        b"BOOK,Book,,5",
        b"BOOK,Book,1000,",
        b"BOOK,Book,1000,5,",
        b"BOOK\x00,Book,1000,5",
        b"BOOK,Boo\x00k,1000,5",
        b"\xff\xfe,\x80\x81,1000,5",
    ):
        add(files, line)

    # Long and overlong inputs around the parser buffer limit.
    base = b"BOOK,Book,1000,5"
    for total in (120, 143, 144, 145, 200, 512, 4096):
        add(files, base + b"A" * max(0, total - len(base)))

    # Deterministic random byte soup and random-looking field layouts.
    rng = random.Random(0xA1A070)
    for _ in range(200):
        length = rng.choice((1, 2, 8, 16, 32, 64, 128, 256, 1024))
        add(files, bytes(rng.randrange(256) for _ in range(length)))
    alphabet = b"0123456789,.-+ \tSKUNskun\x00\xff"
    for _ in range(150):
        length = rng.randrange(0, 96)
        add(files, bytes(rng.choice(alphabet) for _ in range(length)))

    return files


def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <corpus-dir>", file=sys.stderr)
        return 2
    corpus_dir = sys.argv[1]
    os.makedirs(corpus_dir, exist_ok=True)
    for index, data in enumerate(build()):
        with open(os.path.join(corpus_dir, f"seed-{index:04d}"), "wb") as handle:
            handle.write(data)
    print(f"wrote {index + 1} seeds to {corpus_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())