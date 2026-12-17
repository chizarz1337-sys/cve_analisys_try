#!/usr/bin/env python3
"""Generate a deterministic seed corpus for the fuzz_import target.

Usage:
    python3 fuzz/generate_corpus.py [output_dir]

The corpus mixes valid records, boundary lengths, malformed field counts,
numeric overflows and binary data (embedded NUL, non-ASCII bytes).
"""

from __future__ import annotations

import argparse
import pathlib
import sys


def record(sku: str, name: str, price: str, stock: str) -> bytes:
    return f"{sku},{name},{price},{stock}".encode("ascii")


def build_seeds() -> list[tuple[str, bytes]]:
    max_int64 = "9223372036854775807"
    max_int = "2147483647"
    # 35 bytes of fixed prefix/suffix; name length controls the total line size.
    fixed = len(b"SKU,") + len(f",{max_int64},{max_int}")

    seeds: list[tuple[str, bytes]] = [
        ("valid-basic", b"SKU,Name,1000,5"),
        ("valid-zero", b"A,B,0,0"),
        ("valid-sku-15", record("ABCDEFGHIJKLMNO", "Name", "1", "1")),
        ("valid-name-63", record("SKU", "n" * 63, "1", "1")),
        ("valid-sku-trimmed", b"  a-1  ,Name,10,2"),
        ("valid-plus-price", b"SKU,Name,+5,2"),
        ("valid-leading-zeros", b"SKU,Name,0005,0002"),
        ("valid-crlf", b"SKU,Name,1,2\r\n"),
        ("valid-tabs", b"\tSKU\t,Name,1,2"),
        ("valid-high-bytes", b"SK\xffU,Nam\xfe,1,2"),
        ("valid-utf8-name", b"SKU,\xd0\x98\xd0\xbc\xd1\x8f,1,2"),
        ("valid-max-price", record("SKU", "Name", max_int64, "1")),
        ("valid-max-stock", record("SKU", "Name", "1", max_int)),
        ("invalid-empty", b""),
        ("invalid-no-commas", b"SKU"),
        ("invalid-missing-field", b"SKU,Name,1"),
        ("invalid-extra-field", b"SKU,Name,1,2,3"),
        ("invalid-empty-sku", b",Name,1,2"),
        ("invalid-empty-name", b"SKU,,1,2"),
        ("invalid-negative-price", b"SKU,Name,-1,2"),
        ("invalid-negative-stock", b"SKU,Name,1,-2"),
        ("invalid-price-overflow", b"SKU,Name,9223372036854775808,2"),
        ("invalid-stock-overflow", b"SKU,Name,1,2147483648"),
        ("invalid-price-garbage", b"SKU,Name,1x,2"),
        ("invalid-embedded-nul", b"A\x00B,Name,1,2"),
        ("invalid-sku-16", record("ABCDEFGHIJKLMNOP", "Name", "1", "1")),
        ("invalid-name-64", record("SKU", "n" * 64, "1", "1")),
        ("invalid-only-commas", b",,,"),
        ("boundary-95", record("SKU", "n" * (95 - fixed), max_int64, max_int)),
        ("boundary-96", record("SKU", "n" * (96 - fixed), max_int64, max_int)),
    ]
    return seeds


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "output",
        nargs="?",
        default="fuzz/corpus",
        help="output directory (default: fuzz/corpus)",
    )
    args = parser.parse_args()

    out = pathlib.Path(args.output)
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("seed-*.bin"):
        old.unlink()

    seeds = build_seeds()
    for name, data in seeds:
        (out / f"seed-{name}.bin").write_bytes(data)

    sizes = ", ".join(str(len(data)) for _, data in seeds)
    print(f"generated {len(seeds)} seeds in {out} (bytes: {sizes})")
    return 0


if __name__ == "__main__":
    sys.exit(main())