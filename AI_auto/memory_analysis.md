# Анализ памяти: ASan+UBSan и Valgrind

Документ фиксирует найденные ошибки памяти/UB, регрессионные тесты,
исправления и объясняет, почему ASan, UBSan и Valgrind видят разные дефекты.
Рабочая папка — `AI_auto/`, коммиты — в ветке `AI_auto`.

## 1. Конфигурации

| Конфигурация | Каталог | Флаги | Назначение |
|---|---|---|---|
| Debug | `AI_auto/build` | `-O0 -g`, без санитайзеров | обычные тесты и Valgrind |
| ASan+UBSan | `AI_auto/build-san` | `-fsanitize=address,undefined -fno-omit-frame-pointer` | поиск ошибок памяти и UB |
| Valgrind memcheck | `AI_auto/build` | внешний инструмент, `--no-fork` | неинициализированные данные, утечки |

Сборка и прогон:

```bash
# ASan+UBSan (отдельная конфигурация)
./AI_auto/tools/run_sanitizers.sh
./AI_auto/tools/run_sanitizers.sh --suite unit
./AI_auto/tools/run_sanitizers.sh --test test_cart_remove_last_line_within_bounds

# Valgrind memcheck + leak-check
./AI_auto/tools/run_valgrind.sh

# то же вручную
cmake -S AI_auto -B AI_auto/build-san -DCMAKE_BUILD_TYPE=Debug -DENABLE_SANITIZERS=ON
cmake --build AI_auto/build-san -j
ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  ./AI_auto/build-san/unishop_tests_ai

cmake -S AI_auto -B AI_auto/build -DCMAKE_BUILD_TYPE=Debug
cmake --build AI_auto/build -j
valgrind --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all \
         --track-origins=yes --error-exitcode=99 \
         ./AI_auto/build/unishop_tests_ai --no-fork
```

Исходные 42 теста санитайзеры не задевали: они проверяли поведение API,
но не границы буферов и переполнения. Поэтому были добавлены 4
регрессионных теста, каждый из которых сначала воспроизвёл срабатывание
санитайзера, а затем был закрыт исправлением.

## 2. Найденные дефекты

| ID | Инструмент | Диагностика | Место | Регрессионный тест | Fix-коммит |
|---|---|---|---|---|---|
| M1 | ASan | `heap-buffer-overflow` (read) | `src/cart.c`, `us_cart_remove` | `test_cart_remove_last_line_within_bounds` | `dca60f2` |
| M2 | UBSan | `signed integer overflow: 2147483647 + 10` | `src/product.c`, `us_product_release` | `test_product_release_rejects_stock_overflow` | `072dce3` |
| M3 | UBSan | `signed integer overflow: 9223372036854775802 * 2` | `src/cart.c`, `us_cart_subtotal` | `test_cart_subtotal_saturates_on_overflow` | `0917d2d` |
| M4 | ASan | `stack-buffer-overflow` (write) | `src/files.c`, `us_export_csv` | `test_files_export_csv_rejects_long_path` | `7adb46b` |
| M5 | Valgrind | `Syscall param write(buf) points to uninitialised byte(s)` | `src/storage.c`, `us_repository_save` | `test_integration_repository_persist_and_export` | `955b842` |

Тесты и конфигурация санитайзеров добавлены коммитом
`1332819 test: add ASan+UBSan configuration and regression tests for sanitizer findings`,
конфигурация Valgrind — отдельным коммитом
`4ed1ec9 test: add valgrind memcheck configuration for leak and memory checks`.

### M1. Чтение за границей массива в `us_cart_remove`

`memmove` копировал `(count - i)` элементов вместо `(count - i - 1)`.
При удалении последней строки читался `lines[count]`, то есть элемент за
концом массива. На стеке это внутриобъектное чтение инструментами не
видно, поэтому тест размещает корзину в heap: ASan ставит redzone сразу
после `sizeof(us_cart_t)`.

```
==ERROR: AddressSanitizer: heap-buffer-overflow ...
READ of size 8 at ... thread T0
    #0 ... in us_cart_remove /src/cart.c:38
SUMMARY: AddressSanitizer: heap-buffer-overflow src/cart.c:38 in us_cart_remove
```

Исправление: размер копирования `(cart->count - i - 1)`.

### M2. Переполнение `int` при возврате остатка

```
src/product.c:36:20: runtime error: signed integer overflow:
2147483647 + 10 cannot be represented in type 'int'
```

Исправление: проверка `quantity > INT_MAX - product->stock` и возврат
`US_ERR_RANGE`, остаток не меняется.

### M3. Переполнение `int64_t` в `us_cart_subtotal`

```
src/cart.c:54:54: runtime error: signed integer overflow:
9223372036854775802 * 2 cannot be represented in type 'long int'
```

Исправление: `__builtin_mul_overflow` / `__builtin_add_overflow` с
насыщением результата до `INT64_MAX` (определённое поведение вместо UB).

### M4. Переполнение стекового буфера в `us_export_csv`

`sprintf(path, "%s/%s", directory, filename)` в `char path[128]`.

```
==ERROR: AddressSanitizer: stack-buffer-overflow ...
WRITE of size ... at ...
    #0 ... in us_export_csv /src/files.c:14
SUMMARY: AddressSanitizer: stack-buffer-overflow src/files.c:14 in us_export_csv
```

Исправление: `snprintf` с проверкой усечения и `US_ERR_RANGE`.

### M5. Запись неинициализированных байтов в `us_repository_save`

Функция писала весь `us_repository_t` (`fwrite(repo, sizeof(*repo), 1, ...)`),
включая незаполненные элементы массива и padding структур.

```
==...== Syscall param write(buf) points to uninitialised byte(s)
==...==    at ... write
==...==    by ... fclose
==...==    by 0x...: us_repository_save (storage.c:70)
==...==  Address ... is 5 bytes inside a block of size 4,096 alloc'd
```

То есть в файл могли попасть байты стека/кучи — это и утечка информации,
и недетерминированный дамп. Исправление:

* `us_product_init` обнуляет структуру (`memset`) перед заполнением;
* `us_repository_put` копирует товар через нулевой слот и `snprintf`;
* формат файла: `size_t count` + `count` полностью инициализированных
  `us_product_t`, без «хвоста» массива и padding;
* `us_repository_load` проверяет `count <= US_PRODUCTS_MAX` и усечённое
  чтение (`US_ERR_FORMAT`).

## 3. Сопоставление инструментов и расхождения

| Дефект | ASan | UBSan | Valgrind |
|---|---|---|---|
| M1 heap OOB read | да | нет (не UB-проверка) | да по природе memcheck (heap-блоки), но прогон Valgrind выполнялся уже после фикса |
| M2 signed overflow | нет | да | нет |
| M3 signed overflow | нет | да | нет |
| M4 stack OOB write | да | нет | нет |
| M5 uninitialised write | нет | нет | да |
| Утечки памяти | LSan: 0 | — | 0 |

Почему расхождения:

1. **ASan vs Valgrind на стеке.** ASan — компиляторная инструментация:
   вокруг стековых объектов создаются redzone, и каждое обращение
   проверяется по границам объекта. Valgrind транслирует уже собранный
   код и отслеживает *адресуемость* памяти; стек процесса целиком
   адресуем, поэтому выход за границу локального буфера (M4) memcheck
   не видит. На heap оба инструмента работают: ASan через redzone,
   Valgrind через карту блоков malloc.
2. **Почему ASan не увидел M5.** AddressSanitizer не является checker'ом
   инициализированности; для этого нужен MemorySanitizer (MSan), который
   требует отдельной инструментированной сборки всех зависимостей.
   Valgrind же ведёт «definedness»-биты и поэтому поймал запись
   неинициализированных байтов.
3. **Почему Valgrind не увидел M2/M3.** Знаковое переполнение —
   не ошибка адресации, а undefined behaviour на уровне языка; memcheck
   не является UB-детектором. UBSan вставляет проверки арифметики и
   типовых преобразований, поэтому ловит именно эти случаи.
4. **Почему ASan не увидел M2/M3.** Ошибки арифметики не нарушают
   границы объектов, инструментация доступа к памяти их не замечает.
5. **Внутриобъектные чтения.** ASan по умолчанию не ставит redzone между
   полями структуры, Valgrind считает байты стека адресуемыми. Поэтому
   M1 воспроизводится только при размещении корзины в отдельном
   heap-блоке — это осознанное решение в регрессионном тесте.
6. **Утечки.** Библиотека не использует `malloc`; единственный heap-объект
   в тестах (`test_cart_remove_last_line_within_bounds`) освобождается.
   LSan и Valgrind независимо подтверждают: утечек нет.

## 4. Итоговое состояние (ноль подтверждённых ошибок)

```
$ ./AI_auto/build/unishop_tests_ai
ran: 46  passed: 46  failed: 0

$ ./AI_auto/tools/run_sanitizers.sh
ran: 46  passed: 46  failed: 0
(ни одного ERROR/runtime error в выводе)

$ ./AI_auto/tools/run_valgrind.sh
==...== in use at exit: 0 bytes in 0 blocks
==...== ERROR SUMMARY: 0 errors from 0 contexts (suppressed: 0 from 0)
```

Проверка всех тестов после каждого исправления выполнялась обычной и
санитайзерной сборками; финальный прогон Valgrind — после последнего
fix-коммита.

## 5. Команды для анализа вывода

```bash
# список тестов и выбор одного/набора
./AI_auto/build/unishop_tests_ai --list
./AI_auto/build/unishop_tests_ai --test <test_name>
./AI_auto/build/unishop_tests_ai --suite unit|table|integration|order

# только санитайзеры, с сохранением лога
./AI_auto/tools/run_sanitizers.sh 2>&1 | tee /tmp/ai_san.log
grep -E "ERROR|runtime error|SUMMARY" /tmp/ai_san.log

# Valgrind с детализацией по каждому тесту
./AI_auto/tools/run_valgrind.sh --test <test_name> 2>&1 | tee /tmp/ai_vg.log
grep -E "Invalid|uninitialised|definitely lost|indirectly lost|ERROR SUMMARY" /tmp/ai_vg.log
```