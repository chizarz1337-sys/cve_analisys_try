# Фаззинг импорта UniShop

Цель — проверить путь импорта товара (`us_parse_product_line` → инварианты →
`us_repository_*` → `us_cart_*` → `us_calculate_total`) под libFuzzer с
ASan и UBSan.

## 1. Расширение `fuzz/fuzz_import.c`

* **Ограничение ресурсов.**
  * в `LLVMFuzzerInitialize` выставляются `RLIMIT_CORE = 0`,
    `RLIMIT_FSIZE = 1 MiB`, `RLIMIT_NOFILE = 64`;
  * входные данные ограничены 4096 байтами (`FUZZ_MAX_INPUT`);
  * на уровне запуска — `-timeout=5`, `-rss_limit_mb=1024`, `-max_len=4096`.
* **Проверка инвариантов.** После разбора проверяется, что `sku`/`name`
  NUL-терминированы и непусты, `price_cents >= 0`, `stock >= 0`; после
  расчёта цены — `subtotal >= 0`, `0 <= discount <= subtotal`,
  `tax >= 0`, `shipping ∈ {0, 499}`, `total >= 0`. Нарушение вызывает
  `abort()`, поэтому libFuzzer сохраняет артефакт. Неожиданный код ошибки
  (вне `ARGUMENT/RANGE/FORMAT` для парсера и вне `RANGE` для pricing) тоже
  считается нарушением.
* **Реальные потребители.** Разобранный товар кладётся в репозиторий,
  ищется по SKU и имени, затем добавляется в корзину и прогоняется через
  `us_calculate_total` с налогами 0%, 20% и 100%.

Так фаззер покрывает не только токенизатор, но и проверенную арифметику
`us_cart_subtotal`/`us_calculate_total`, где ранее были переполнения.

## 2. Генератор корпуса

`fuzz/gen_corpus.py` (детерминированный, seed `0xA1A070`) создаёт 665
файлов:

* все 256 однобайтовых значений;
* валидные записи на границах длин SKU (1/2/14/15) и name (1/2/62/63);
* цены/остатки `0`, `1`, `-1`, `INT32_MAX`, `INT64_MAX`;
* «огромная цена» как сид для проверки переполнений;
* битые раскладки: пустая строка, лишние/недостающие запятые, мусор после
  `stock`, NUL и байты `0xFF`, пробелы и табы в хвосте;
* входы вокруг лимита буфера парсера (120, 143, 144, 145, 200, 512, 4096);
* 350 детерминированных случайных наборов байт.

```bash
python3 fuzz/gen_corpus.py AI_auto/fuzz-corpus
```

## 3. Сборка и 15-минутный прогон

```bash
cmake -S . -B AI_auto/build-fuzz -DCMAKE_C_COMPILER=clang \
      -DBUILD_FUZZERS=ON -DBUILD_TESTING=OFF -DENABLE_SANITIZERS=ON \
      -DCMAKE_C_FLAGS="-fsanitize=fuzzer-no-link,address,undefined -g -O1"
cmake --build AI_auto/build-fuzz -j

UBSAN_OPTIONS=halt_on_error=1:abort_on_error=1 \
ASAN_OPTIONS=detect_leaks=1 \
./AI_auto/build-fuzz/fuzz_import AI_auto/fuzz-corpus \
    -max_total_time=900 -timeout=5 -max_len=4096 -rss_limit_mb=1024 \
    -artifact_prefix=AI_auto/fuzz-artifacts/ -print_final_stats=1 \
    2>&1 | tee AI_auto/reports/fuzz-15min.log
```

`fuzzer-no-link` добавлен к библиотеке, иначе libFuzzer видел бы покрытие
только самого харнесса (10 рёбер) и мутировал вслепую. С инструментацией
`src/` покрытие выросло до 160 рёбер.

## 4. Уникальное падение

Первый прогон на исходном коде упал на сиде из корпуса
`HUGE,Huge,9223372036854775806,2`:

* артефакт: `AI_auto/fuzz-artifacts/crash-5ce36d16b33a48d4082dc9457738c75fde06ee20`
  (31 байт);
* причина: `us_calculate_total` переполнял `int64_t` при
  `subtotal * tax_basis_points`; при `tax_basis_points = 10000` налог
  становился `-1`, нарушался инвариант `tax >= 0`, харнесс вызывал
  `abort()`;
* минимизация не потребовалась: вход уже состоит из минимально
  необходимых полей (SKU, имя, максимальная цена, остаток);
* воспроизведение вне фаззера:
  `AI_auto/tools/repro_fuzz_crash.c` читает артефакт и повторяет шаги
  харнесса. На старом коде:

```
parse rc=0 sku=HUGE price=9223372036854775806 stock=2
cart_add rc=0
tax_bp=0 rc=0 subtotal=9223372036854775807 tax=0 total=8762203435012037017 shipping=0
tax_bp=2000 rc=0 subtotal=9223372036854775807 tax=0 total=8762203435012037017 shipping=0
tax_bp=10000 rc=0 subtotal=9223372036854775807 tax=-1 total=8762203435012037016 shipping=0
```

Исправление: в `us_calculate_total` умножение налога и сложение итога
переведены на `__builtin_mul_overflow`/`__builtin_add_overflow` с возвратом
`US_ERR_RANGE`. После исправления тот же артефакт вне фаззера:

```
tax_bp=0 rc=0 subtotal=9223372036854775807 tax=0 total=8762203435012037017 shipping=0
tax_bp=2000 rc=-2
tax_bp=10000 rc=-2
```

Регрессионный тест: `test_pricing_rejects_arithmetic_overflow`
(`AI_auto/tests/unit_pricing.c`) — проверяет `US_ERR_RANGE` для
переполнения произведения налога и переполнения итоговой суммы.

## 5. Итоги 15-минутного прогона

```
#723343771  DONE  cov: 160 ft: 212 corp: 26/750b lim: 4096 exec/s: 802823 rss: 525Mb
stat::number_of_executed_units: 723343771
stat::average_exec_per_sec:     802823
stat::new_units_added:          0
stat::slowest_unit_time_sec:    0
stat::peak_rss_mb:              525
```

Полное машинное время прогона — 900 секунд (15 минут), 723 миллиона
исполнений, покрытие 160 рёбер, 26 элементов корпуса.

После исправления за 15 минут не найдено ни одного нового уникального
падения: все входы либо корректно разбираются, либо возвращают
`US_ERR_ARGUMENT`/`US_ERR_RANGE`/`US_ERR_FORMAT`. Артефакт первого
падения сохранён и покрыт регрессионным тестом.

## 6. Команды

```bash
# корпус
python3 fuzz/gen_corpus.py AI_auto/fuzz-corpus

# сборка и прогон
cmake -S . -B AI_auto/build-fuzz -DCMAKE_C_COMPILER=clang \
      -DBUILD_FUZZERS=ON -DBUILD_TESTING=OFF -DENABLE_SANITIZERS=ON \
      -DCMAKE_C_FLAGS="-fsanitize=fuzzer-no-link,address,undefined -g -O1"
cmake --build AI_auto/build-fuzz -j
./AI_auto/build-fuzz/fuzz_import AI_auto/fuzz-corpus -max_total_time=900 \
      -timeout=5 -max_len=4096 -rss_limit_mb=1024 \
      -artifact_prefix=AI_auto/fuzz-artifacts/

# воспроизведение артефакта вне фаззера
clang -std=c11 -g -fsanitize=address,undefined -Iinclude \
      AI_auto/tools/repro_fuzz_crash.c \
      src/product.c src/cart.c src/pricing.c src/auth.c src/order.c \
      src/storage.c src/files.c -o /tmp/repro_crash
/tmp/repro_crash AI_auto/fuzz-artifacts/crash-5ce36d16b33a48d4082dc9457738c75fde06ee20

# регрессионный тест
./AI_auto/build/unishop_tests_ai --test test_pricing_rejects_arithmetic_overflow
```