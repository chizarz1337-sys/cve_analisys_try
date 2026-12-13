#!/bin/sh
# Генератор стартового корпуса для fuzz_import.
# Использование: ./fuzz/gen_corpus.sh [corpus_dir]
set -eu

dir="${1:-corpus}"
mkdir -p "$dir"

# Валидные строки
printf 'SKU-1,Keyboard,1000,5\n' > "$dir/valid-basic"
printf 'A B,Long Name,0,0\n' > "$dir/valid-spaces"
printf 'ABCDEFGHIJKLMNO,Item,9223372036854775807,0\n' > "$dir/boundary-price"
printf 'SKU-16,Item,1,2147483647\n' > "$dir/boundary-stock"

# Malformed: меньше четырёх полей
printf 'SKU,Thing\n' > "$dir/malformed-short"
printf ',,,\n' > "$dir/malformed-empty"
printf ',Name,100,1\n' > "$dir/malformed-sku"
printf 'SKU,,100,1\n' > "$dir/malformed-name"
printf 'SKU,Name,abc,1\n' > "$dir/malformed-price"
printf 'SKU,Name,1,abc\n' > "$dir/malformed-stock"

# Границы и переполнения
printf 'SKU,Name,-1,1\n' > "$dir/negative-price"
printf 'SKU,Name,1,-1\n' > "$dir/negative-stock"
printf 'SKU,Name,9223372036854775808,1\n' > "$dir/overflow-price"
printf 'ABCDEFGHIJKLMNOP,Item,100,1\n' > "$dir/long-sku"

echo "corpus generated in $dir"