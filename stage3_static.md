# Статический анализ UniShop (этап 3.2.5)

## 1. Цель и объект

Цель этапа — прогнать обязательные средства статического анализа, сопоставить
их вывод с требованиями спецификации, классифицировать каждое сообщение и
подтвердить существенные находки.

Анализировались два состояния кода:

| Состояние | Коммит | Описание |
|---|---|---|
| baseline | `4cefc72`, тег `baseline-buggy` | исходная версия с намеренными дефектами |
| исправленная | `HEAD` | текущая версия после этапов 3.2.1–3.2.4 |

Baseline разворачивается отдельным worktree, чтобы не менять рабочее дерево:

```bash
git worktree add --detach /tmp/opencode/unishop-baseline baseline-buggy
```

## 2. Среда и инструменты

| Инструмент | Версия |
|---|---|
| ОС | Fedora release 44 |
| GCC | 16.2.1 20261029 (Red Hat 16.2.1-3) |
| Clang / scan-build / clang-tidy | 22.1.8 (Fedora 22.1.8-4.fc44) |
| Cppcheck | 2.22.0 |
| CMake | 4.3.0 |
| Ninja | 1.13.2 |

Версии зафиксированы в `artifacts/static/tool-versions.txt`.

## 3. Методика и артефакты

Основные команды взяты из исходного README и дополнены режимами, которые
повышают чувствительность анализа.

| Режим | Команда | Лог |
|---|---|---|
| cppcheck (README) | `cppcheck --enable=warning,style,performance,portability --inconclusive --error-exitcode=1 -Iinclude src` | `artifacts/static/cppcheck-<state>.log` |
| cppcheck (расширенный) | то же с `--enable=all` | `artifacts/static/cppcheck-all-<state>.log` |
| scan-build (README) | `scan-build --status-bugs cmake --build <build>` | `artifacts/static/scan-build-<state>/` |
| clang-tidy (расширенный) | `clang-tidy -p <build> --checks='-*,clang-analyzer-*,bugprone-*,cert-*' src/*.c` | `artifacts/static/clang-tidy-<state>.log` |
| Clang SA, security-правила | `clang --analyze` с `security.insecureAPI.*` и `security.ArrayBound` | `artifacts/static/clang-security-<state>.log` |
| GCC Static Analyzer | `gcc -fanalyzer -std=c11 -Wall -Wextra -Iinclude -c src/*.c` | `artifacts/static/gcc-fanalyzer-<state>.log` |

Для воспроизведения добавлен скрипт:

```bash
tooling/static.sh current
tooling/static.sh baseline
```

Он создаёт baseline-worktree при необходимости, собирает проект под
`scan-build` с `-DBUILD_TESTING=OFF` и пишет все логи в `artifacts/static/`.
Дополнительно сохранён прогон с тестами
(`scan-build-current-with-tests-*.log`).

## 4. Сводка результатов

| Инструмент / режим | Baseline | Исправленная версия |
|---|---:|---:|
| Компилятор, `-Wall -Wextra -Wpedantic -Wconversion -Wshadow` | 0 | 0 |
| cppcheck, конфигурация README | **0** | 1 (FP) |
| cppcheck, `--enable=all` | 18 (конфигурационные) | 19 (18 N/A + 1 FP) |
| scan-build, набор по умолчанию | **0** | 2 (FP) |
| scan-build, с тестами | — | 4 (2 FP в `src`, 2 N/A в `tests`) |
| Clang SA, расширенные security-правила | 17 (18 TP с учётом `rand`) | 33 (31 FP + 2 FP) |
| clang-tidy, `clang-analyzer-*`, `bugprone-*`, `cert-*` | 37 | 38 |
| GCC `-fanalyzer` | 0 | 0 |

Ключевой результат: **обязательная конфигурация из README на baseline не
находит ни одного дефекта**. Намеренные ошибки проекта — это в основном
нарушения контрактов, арифметика и работа с состоянием, а не шаблоны, которые
ловят правила по умолчанию. Содержательные находки появляются только при
расширении набора правил.

## 5. Классификация находок на baseline

### 5.1. Содержательные находки

| № | Место | Правило | Суть | Класс | Связь с исправлением |
|---|---|---|---|---|---|
| SA-B01 | `src/auth.c:42`, `:44` | `security.insecureAPI.strcpy` | `strcpy` имени и email в буферы фиксированного размера | **TP**, CWE-119 | проверка длины + `memcpy` (`eb38fde`) |
| SA-B02 | `src/product.c:10`, `:11` | `security.insecureAPI.strcpy` | `strcpy` SKU и name без ограничения длины | **TP**, CWE-119 | нормализация и лимиты SKU/name (`2b26418`) |
| SA-B03 | `src/order.c:23` | `security.insecureAPI.strcpy` | `strcpy` username в снимок заказа | **TP**, CWE-119 | проверка длины (`245e9ae`) |
| SA-B04 | `src/auth.c:88` | `security.insecureAPI.strcpy` | `strcpy` reset-токена с игнорированием `token_size` | **TP**, CWE-119 | проверка `token_size` (`eb38fde`) |
| SA-B05 | `src/auth.c:43`, `:62`, `:103` | `security.insecureAPI.DeprecatedOrUnsafeBufferHandling` | `sprintf` слабого хеша пароля | **TP**, слабый KDF | PBKDF2-HMAC-SHA256 с солью (`eb38fde`) |
| SA-B06 | `src/auth.c:64` | то же | пароль попадает в `stderr` | **TP**, CWE-532 | вывод секретов удалён (`eb38fde`) |
| SA-B07 | `src/files.c:14` | то же | `sprintf` пути из `directory` и `filename` | **TP**, CWE-119/22 | `snprintf` + проверка имени файла (`3e0466f`) |
| SA-B08 | `src/files.c:34` | то же | `sprintf` shell-команды `cp` | **TP**, CWE-119/78 | копирование через файловый API (`3e0466f`) |
| SA-B09 | `src/files.c:35` | `bugprone-command-processor` | вызов `system()` | **TP**, CWE-78 | shell полностью убран (`3e0466f`) |
| SA-B10 | `src/files.c:47` | `security.insecureAPI.DeprecatedOrUnsafeBufferHandling` | `memcpy` размера `size` без проверки границы | **TP**, CWE-787 | проверка `size` и NUL (`3e0466f`) |
| SA-B11 | `src/files.c:49` | `bugprone-unchecked-string-to-number-conversion` | `sscanf` не сообщает об ошибках преобразования | **TP**, CWE-20 | `strtoll`/`strtol` с `errno` и `end` (`3e0466f`) |
| SA-B12 | `src/auth.c:85` | `cert-msc30-c` | `rand()` для reset-токена | **TP**, CWE-338 | CSPRNG из `/dev/urandom` (`eb38fde`) |
| SA-B13 | `src/auth.c:10` | `bugprone-signed-char-misuse` | знаковое расширение `char` при хешировании | **TP**, низкая | заменено на байтовый PBKDF2 (`eb38fde`) |

### 5.2. Ложные срабатывания и принятые риски

| № | Место | Правило | Класс | Обоснование |
|---|---|---|---|---|
| SA-B14 | `src/auth.c:86` | `DeprecatedOrUnsafeBufferHandling` | FP | `snprintf` ограничен `sizeof` |
| SA-B15 | `src/cart.c:35` | то же | FP | `memmove` ограничен `count`, переполнения нет |
| SA-B16 | `src/files.c:21` | то же | FP | `fprintf` пишет в `FILE`, буфера фиксированного размера нет |
| SA-B17 | `src/product.c:6`, `src/pricing.c:5` | `bugprone-easily-swappable-parameters` | FP | осознанный публичный API, покрыт unit-тестами |
| SA-B18 | 14 сообщений `cert-err33-c` в `auth.c`, `files.c`, `storage.c` | `cert-err33-c` | accepted risk | baseline намеренно не обрабатывает коды возврата; в текущей версии I/O проверяется |

Итого по baseline: **18 TP, 5 FP, 14 accepted risk**.

## 6. Классификация находок на исправленной версии

| № | Место | Инструмент | Класс | Обоснование |
|---|---|---|---|---|
| SA-C01 | `src/product.c:27` | cppcheck `knownConditionTrueFalse` | FP | Условие `length == 0 \|\| length >= US_SKU_MAX` не всегда истинно. Тесты `test_product_sku_normalization` и `test_product_length_limits` дают `US_OK` для `" a-1 "` и `US_ERR_ARGUMENT` для `""`, `"   "`, 16-символьного SKU |
| SA-C02 | `src/files.c:177` (2 сообщения) | scan-build `unix.Stream` | FP | Путь анализа противоречив: анализатор предполагает EOF/ошибку, затем «входит в тело цикла» с `count > 0`. На практике `fread` при EOF возвращает 0, цикл завершается; после цикла проверяются `ferror` и оба `fclose` |
| SA-C03 | 31 сообщение в `src/*.c` | `DeprecatedOrUnsafeBufferHandling` | FP / not applicable | `memset`, `memcpy`, `memmove`, `snprintf` вызываются с `sizeof` или предварительно проверенными длинами; `_s`-варианты не входят в C11 |
| SA-C04 | 3 сообщения (`auth.c:203`, `auth.c:287`, `pricing.c:29`) | `bugprone-easily-swappable-parameters` | FP | API固定, порядок аргументов проверяется тестами |
| SA-C05 | `src/files.c:173`, `src/storage.c:198` | `cert-err33-c` | accepted risk | `fclose` в ветках ошибки; результат не может изменить уже возвращаемый `US_ERR_IO`/`US_ERR_FORMAT` |
| SA-C06 | 16 `unusedFunction`, 2 `staticFunction` | cppcheck `--enable=all` | not applicable | Публичный API библиотеки; cppcheck анализирует только `src/`, а вызовы находятся в `tests/` и `main.c` |
| SA-C07 | `tests/test_util.c:99`, `:102` (2 сообщения) | scan-build `unix.Errno` | not applicable | Тестовая обвязка вне области анализа `src/`; ошибки чтения проверяются возвратами helper-функций |

Остальные сообщения `--enable=all` — `missingIncludeSystem` (30) и
`normalCheckLevelMaxBranches` (5): это информационные сообщения cppcheck, не
дефекты.

Итого на исправленной версии: **0 подтверждённых дефектов**, 36 FP,
2 accepted risk, 20 not applicable.

## 7. Подтверждение находок и текущие исправления

| Находка baseline | Чем подтверждена | Текущее поведение |
|---|---|---|
| Переполнение SKU/name (`SA-B02`) | `test_product_length_limits`, `test_product_sku_normalization` | длина проверяется до копирования |
| Переполнение username/email (`SA-B01`, `SA-B03`) | `test_auth_length_limits` | проверка длины в `us_auth_register` |
| `token_size` игнорируется (`SA-B04`) | `test_auth_reset_token_lifecycle` (буфер 4 байта → `US_ERR_ARGUMENT`) | размер проверяется |
| Слабый хеш пароля (`SA-B05`) | `test_auth_passwords_are_salted_and_hashed`, `test_auth_long_password_and_salt_forms` | PBKDF2-HMAC-SHA256, соль 16 байт |
| Пароль в `stderr` (`SA-B06`) | `test_auth_does_not_log_secrets` | секреты не выводятся |
| `sprintf` пути и shell-команды (`SA-B07`–`SA-B09`) | `test_files_filename_validation`, `test_files_csv_path_traversal`, `test_files_backup_errors_and_no_shell` | `snprintf`, валидация имени, файловый API без `system` |
| `memcpy` без границы (`SA-B10`) | `test_files_parse_size_bound`, `test_files_parse_malformed_table` | проверка `size < sizeof(buffer)` и отсутствия NUL |
| `sscanf` без проверки (`SA-B11`) | `test_files_parse_malformed_table` | `strtoll`/`strtol` с `errno` и проверкой хвоста |
| `rand()` (`SA-B12`) | `test_auth_reset_token_lifecycle` | `/dev/urandom`, 15 байт, одноразовый токен |

Существенные находки дополнительно подтверждены прогонами ASan/UBSan и
Valgrind на текущем наборе тестов (65 тестов, 0 ошибок).

## 8. Исправление по итогам этапа

Единственная подтверждённая находка в текущем коде —
`constVariablePointer` в `src/files.c`:

```diff
-    char *stock_text;
+    const char *stock_text;
```

Указатель только читается и передаётся в `parse_int_field(const char *, int *)`.
После исправления конфигурация cppcheck из README оставляет только
`knownConditionTrueFalse` (FP, см. `SA-C01`).

Проверки после изменения:

- `./build/plain/unishop_tests` — 65 тестов, 0 failures;
- ASan + UBSan — 65 тестов, диагностик нет;
- cppcheck (README) — 1 FP;
- scan-build — 2 FP (`unix.Stream`);
- clang-tidy — 38 сообщений, все классифицированы выше.

## 9. Выводы

1. Cppcheck и scan-build в конфигурации по умолчанию **не находят** дефектов
   baseline. Это ожидаемо: ошибки проекта — нарушения контрактов, арифметика,
   состояния и слабая криптография, а не типовые шаблоны работы с памятью.
2. Расширение набора правил (`security.insecureAPI.*`, `bugprone-*`, `cert-*`)
   даёт 18 подтверждённых находок на baseline. Все они соответствуют реальным
   дефектам и уже закрыты исправлениями.
3. Доля ложных срабатываний высока: 5 из 37 на baseline и 36 из 38 на
   исправленной версии. Без ручной классификации SAST-отчёт непригоден.
4. GCC `-fanalyzer` на этом коде не дал ни одного сообщения ни до, ни после
   исправлений.
5. Статический анализ не заменяет динамические методы: основные ошибки
   (переполнения, откат заказа, блокировки) подтверждались тестами и
   санитайзерами. Для CI разумно оставить компиляторные флаги, cppcheck из
   README и scan-build с расширенным набором security-правил.

## 10. Воспроизведение

```bash
# текущая версия
tooling/static.sh current

# baseline (worktree создаётся автоматически)
tooling/static.sh baseline

# только обязательная конфигурация из README
cppcheck --enable=warning,style,performance,portability --inconclusive \
    --error-exitcode=1 -Iinclude src
mkdir -p /tmp/unishop-static-build
scan-build --status-bugs -o artifacts/static/scan-build-current \
    cmake --build /tmp/unishop-static-build
```

Все логи и HTML-отчёты scan-build находятся в `artifacts/static/`.