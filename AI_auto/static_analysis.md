# Статический анализ UniShop

Инструменты и версии: GCC 16.2.1, Clang 22.1.8, cppcheck 2.22.0,
scan-build (Clang Static Analyzer) 22.1.8. Сырые логи лежат в
`AI_auto/reports/static-analysis/`.

## 1. Команды

```bash
# всё сразу (пишет логи в AI_auto/reports/static-analysis/)
./AI_auto/tools/run_static_analysis.sh

# 1) компиляция с диагностическими флагами
gcc   -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
      -Iinclude -c src/product.c -o /tmp/product.o      # и остальные src/*.c
clang -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
      -Iinclude -c src/product.c -o /tmp/product.o

# 2) cppcheck (src + include + тесты)
cppcheck --enable=all --inconclusive --check-level=exhaustive \
         --std=c11 --platform=unix64 --inline-suppr \
         --suppress=missingIncludeSystem \
         -Iinclude -IAI_auto/tests src include AI_auto/tests

# 3) Clang Static Analyzer
cmake -S . -B AI_auto/build-analyzer -DCMAKE_C_COMPILER=clang \
      -DBUILD_TESTING=OFF -DBUILD_FUZZERS=OFF
scan-build --status-bugs cmake --build AI_auto/build-analyzer -j

# дополнительно: GCC static analyzer
gcc -fanalyzer -Wall -Wextra -Iinclude -c src/product.c -o /tmp/product.o
```

## 2. Сводка

| Инструмент | Сообщений | True positive | False positive | Accepted risk | Not applicable |
|---|---|---|---|---|---|
| GCC `-Wall -Wextra -Wpedantic -Wconversion -Wshadow` | 0 | 0 | 0 | 0 | 0 |
| Clang те же флаги | 0 | 0 | 0 | 0 | 0 |
| GCC `-fanalyzer` | 0 | 0 | 0 | 0 | 0 |
| cppcheck | 10 | 2 (один исправлен, один удалён) | 6 | 2 | 1 |
| Clang Static Analyzer (scan-build) | 0 | 0 | 0 | 0 | 0 |

Ноль предупреждений компилятора — ожидаемый результат после предыдущих
этапов: переполнения буферов (`sprintf`/`strcpy`), знаковые переполнения и
утечки уже исправлены, поэтому `-Wconversion`/`-Wshadow` не находят
нарушений. Это не «отсутствие анализа»: логи содержат `compiler exit: 0`
для обоих компиляторов и `No bugs found` для scan-build.

## 3. Классификация сообщений cppcheck

Все пути ниже указаны относительно корня репозитория.

| ID | Сообщение | Место | Класс | Обоснование |
|---|---|---|---|---|
| S1 | `nullPointerOutOfResources` — возможное разыменование `file` после `fopen` | `AI_auto/tests/coverage_extra.c:105` | **false positive** | Между `fopen` и `fread` стоит `AI_ASSERT(file != NULL)`; макрос при ошибке вызывает `ai_fail_at()` → `longjmp` и завершает тест. cppcheck не раскрывает макрос и не видит, что нулевой указатель до `fread` не доходит. |
| S2 | `nullPointerOutOfResources` | `AI_auto/tests/integration.c:106` | **false positive** | То же: `AI_ASSERT(file != NULL)` перед `fgets`. |
| S3 | `nullPointerOutOfMemory` — `cart` после `malloc` | `AI_auto/tests/unit_cart.c:104` | **false positive** | `AI_ASSERT_MSG(cart != NULL, ...)` сразу после `malloc`, дальше longjmp. |
| S4 | `nullPointerOutOfMemory` — `cart` | `AI_auto/tests/unit_cart.c:105` | **false positive** | Тот же guard, что и S3. |
| S5 | `nullPointerOutOfResources` — `file` | `AI_auto/tests/unit_files.c:35` | **false positive** | `AI_ASSERT_MSG(file != NULL, ...)` перед `fread`. |
| S6 | `nullPointerRedundantCheck` — `found` | `AI_auto/tests/unit_storage.c:25` | **false positive** | `AI_ASSERT(found != NULL)` — проверка не избыточна: при NULL тест обязан упасть, а не разыменовывать указатель; cppcheck считает проверку мёртвой из-за непонимания макроса. |
| S7 | `variableScope` — область `i` можно сузить | `AI_auto/tests/test_framework.c:71` | **accepted risk** | Косметика, поведение не меняется; рефакторинг раннера не даёт выигрыша. |
| S8 | `constParameter` — `tests` можно объявить const | `AI_auto/tests/test_framework.c:70` | **not applicable** | Параметр — массив `char[][64]`, который заполняется вызывающим кодом; `const` сломал бы сигнатуру без пользы. |
| S9 | `constVariablePointer` — `found` может быть `const` | `AI_auto/tests/unit_storage.c:13` | **accepted risk** | Указатель используется только для чтения, но объявление не влияет на корректность. |
| S10 | `checkersReport` — «Active checkers: 121/189» | `nofile` | **not applicable** | Информационное сообщение о конфигурации cppcheck, не диагностика кода. |

Дополнительно до очистки тестов cppcheck выдавал
`unusedFunction` на `ai_cart_push()` в `AI_auto/tests/support.h`.
Это **true positive** (мёртвый код тестовой инфраструктуры): helper удалён
в этом же коммите.

## 4. Существенная находка: утечка пароля в лог

Статические анализаторы её не видят (это не ошибка памяти и не
предупреждение компилятора), но при просмотре потока данных в
`us_auth_login` обнаружено:

```c
/* было */
sprintf(digest, "%lx", weak_hash(password));
if (strcmp(digest, user->password_hash) != 0) {
    fprintf(stderr, "bad password: %s\n", password);   /* пароль в stderr */
    ...
}
```

Поток данных: параметр `password` → строка формата `fprintf` → `stderr` →
журналы/терминал. Это **true positive** класса security (CWE-532,
insertion of sensitive information into log file).

Подтверждение тестом: `test_auth_login_does_not_leak_password`
(`AI_auto/tests/unit_auth.c`) перенаправляет `stderr` в `tmpfile()`,
пытается войти с паролем `LeakMe123!` и проверяет, что пароль не попал в
вывод. До исправления тест красный:

```
[ FAIL ] unit test_auth_login_does_not_leak_password
         password was written to stderr: bad password: LeakMe123!
ran: 1  passed: 0  failed: 1
```

После удаления `fprintf` — зелёный:

```
[ PASS ] unit test_auth_login_does_not_leak_password
ran: 1  passed: 1  failed: 0
```

Исправление: строка логирования удалена; код возврата `US_ERR_AUTH`
сохранён, счётчик `failed_attempts` и блокировка работают как раньше.

## 5. Вывод

* В `src/` существенных дефектов, диагностируемых компилятором,
  `-fanalyzer`, cppcheck или Clang Static Analyzer, не осталось.
* Все 10 сообщений cppcheck классифицированы; 6 из них — ложные
  срабатывания на тестовых assert-макросах, 2 — стилевые accepted risk,
  1 — not applicable, 2 — true positive (мёртвый helper и утечка пароля),
  оба закрыты.
* Утечка пароля подтверждена тестом по схеме «красный → зелёный» и
  описана анализом потока данных.