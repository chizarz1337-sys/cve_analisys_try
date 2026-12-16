# UniShop API map and data flow

Слой: `include/unishop/*.h` (публичный API) и `src/*.c` (реализация).
Все функции библиотеки возвращают `int` со значением из `us_status_t`
(`include/unishop/common.h`), кроме чистых геттеров/утилит.

## 1. Модули

| Модуль | Заголовок | Ответственность | Хранилище |
|---|---|---|---|
| common | `common.h` | коды статусов, лимиты буферов | — |
| product | `product.h` | карточка товара, резерв/освобождение остатка | `us_product_t` |
| cart | `cart.h` | корзина: строки товар+количество | `us_cart_t` |
| pricing | `pricing.h` | скидки, налог, доставка, итог | `us_price_t` |
| auth | `auth.h` | регистрация, вход, блокировка, сброс пароля | `us_auth_t` |
| order | `order.h` | заказ и его состояния | `us_order_t` |
| storage | `storage.h` | каталог товаров, поиск, save/load | `us_repository_t` |
| files | `files.h` | CSV-экспорт, резервная копия, парсинг строки | файлы |

## 2. Карта API

### common.h

```
US_OK 0, US_ERR_ARGUMENT -1, US_ERR_RANGE -2, US_ERR_MEMORY -3,
US_ERR_NOT_FOUND -4, US_ERR_STOCK -5, US_ERR_STATE -6, US_ERR_AUTH -7,
US_ERR_IO -8, US_ERR_FORMAT -9

US_SKU_MAX 16, US_NAME_MAX 64, US_USER_MAX 32, US_EMAIL_MAX 96,
US_TOKEN_MAX 32, US_CART_MAX 16, US_USERS_MAX 16, US_PRODUCTS_MAX 32
```

### product.h

| Функция | Вход | Выход | Ошибки |
|---|---|---|---|
| `us_product_init` | `us_product_t*`, sku, name, price_cents, stock | заполненная карточка | `ARGUMENT` (NULL/пусто/stock<0), `RANGE` (длина полей) |
| `us_product_reserve` | карточка, quantity | stock -= quantity | `ARGUMENT` (NULL/q<0), `STOCK` (q>stock) |
| `us_product_release` | карточка, quantity | stock += quantity | `ARGUMENT` (NULL/q<0) |

### cart.h

| Функция | Вход | Выход | Ошибки |
|---|---|---|---|
| `us_cart_init` | `us_cart_t*` | count=0 | — |
| `us_cart_add` | корзина, товар, quantity | строка добавлена/количество увеличено | `ARGUMENT` (NULL/q<=0), `RANGE` (переполнение `US_CART_MAX`) |
| `us_cart_remove` | корзина, sku | строка удалена, массив сдвинут | `ARGUMENT`, `NOT_FOUND` |
| `us_cart_subtotal` | корзина | `int64_t` сумма price*qty | — |
| `us_cart_clear` | корзина | count=0 | — |

### pricing.h

| Функция | Вход | Выход | Ошибки |
|---|---|---|---|
| `us_calculate_total` | корзина, coupon, vip, tax_basis_points, `us_price_t*` | subtotal, discount, tax, shipping, total | `ARGUMENT` (NULL, bp вне 0..10000) |

Правила: `SAVE10` — 10% при subtotal > 10000; `FIXED5` — 500, но не больше
subtotal; `vip` — +5%; налог на сумму после скидки; доставка 499 при
discounted <= 5000, иначе 0.

### auth.h

| Функция | Вход | Выход | Ошибки |
|---|---|---|---|
| `us_auth_init` | `us_auth_t*` | count=0 | — |
| `us_auth_register` | auth, username, password, email | пользователь добавлен | `ARGUMENT` (NULL, password<8), `RANGE` (длина полей/лимит), `STATE` (дубликат) |
| `us_auth_login` | auth, username, password, now | проверка пароля, блокировка после 6 ошибок | `ARGUMENT`, `AUTH` |
| `us_auth_issue_reset` | auth, username, now, token, token_size | одноразовый токен на 900 секунд | `ARGUMENT`, `NOT_FOUND`, `RANGE` (мал буфер) |
| `us_auth_reset_password` | auth, username, token, new_password, now | смена пароля, токен гасится | `ARGUMENT` (NULL, password<8), `AUTH` (токен/срок) |

### order.h

`us_order_status_t`: `US_ORDER_NEW`, `US_ORDER_PAID`, `US_ORDER_SHIPPED`,
`US_ORDER_CANCELLED`.

| Функция | Вход | Выход | Ошибки |
|---|---|---|---|
| `us_order_create` | order, id, username, cart, coupon, vip, tax_bp | резерв остатков, расчёт цены, очистка корзины | `ARGUMENT`, `STOCK`, `RANGE`, проброс ошибок pricing |
| `us_order_pay` | order | NEW → PAID | `ARGUMENT`, `STATE` |
| `us_order_ship` | order | PAID → SHIPPED | `ARGUMENT`, `STATE` |
| `us_order_cancel` | order | NEW → CANCELLED, возврат остатков | `ARGUMENT`, `STATE` |

### storage.h

| Функция | Вход | Выход | Ошибки |
|---|---|---|---|
| `us_repository_init` | repo | count=0 | — |
| `us_repository_put` | repo, product | insert/replace по sku | `ARGUMENT`, `RANGE` (переполнение `US_PRODUCTS_MAX`) |
| `us_repository_find` | repo, sku | указатель или NULL | — |
| `us_repository_search` | repo, text, results, capacity | число найденных, не больше capacity | — |
| `us_repository_save` | repo, path | бинарный дамп | `ARGUMENT`, `IO` |
| `us_repository_load` | repo, path | чтение дампа | `ARGUMENT`, `IO`, `FORMAT` |

### files.h

| Функция | Вход | Выход | Ошибки |
|---|---|---|---|
| `us_export_csv` | repo, directory, filename | CSV `sku,name,price_cents,stock` | `ARGUMENT`, `RANGE` (длинный путь), `IO` |
| `us_backup_file` | source, destination | копия файла | `ARGUMENT` (в т.ч. shell-метасимволы), `IO` |
| `us_parse_product_line` | data, size, product | разбор `sku,name,price,stock` | `ARGUMENT`, `RANGE`, `FORMAT` |

## 3. Поток данных

```
            +-------------------+
 CSV/строка | us_parse_product_line
            +---------+---------+
                      | us_product_t
                      v
              +-------+--------+        us_repository_save/load
              | us_repository| <-----> file (binary dump)
              |  (каталог)   | -----> us_export_csv -> file (csv)
              +-------+------+
                      | указатель на товар
                      v
  us_cart_add -> [us_cart_t: product*, quantity] -> us_cart_subtotal
                      |                                      |
                      |                    us_calculate_total  |
                      |                    (coupon, vip, tax)  |
                      v                                      v
              us_order_create --- reserve stock ---> us_price_t
                      |                                subtotal/discount/
                      |                                tax/shipping/total
                      v
                 [us_order_t]  NEW --pay--> PAID --ship--> SHIPPED
                      |                    \--cancel--> CANCELLED (release stock)
                      |                    (из PAID/SHIPPED отмена запрещена)
                      v
             us_order_cancel -> us_product_release

  us_auth_register -> us_auth_login (lock after 6 failures)
        |                    ^
        v                    |
  us_auth_issue_reset -> token (900 s, single use) -> us_auth_reset_password
```

Ключевые инварианты:

1. Резерв остатка выполняется при создании заказа; при любой ошибке создания
   ранее зарезервированные позиции возвращаются в stock.
2. Корзина очищается только после успешного создания заказа.
3. Отмена заказа возвращает остаток ровно один раз.
4. Все буферы фиксированного размера проверяются до копирования.
5. Ошибки не смешиваются: аргументы → `ARGUMENT`, границы/длины → `RANGE`,
   бизнес-состояние → `STATE`/`STOCK`, аутентификация → `AUTH`,
   ввод/формат → `IO`/`FORMAT`.

## 4. Команды

Сборка тестового проекта (исходники библиотеки берутся из `../src`):

```bash
cmake -S AI_auto -B AI_auto/build -DCMAKE_BUILD_TYPE=Debug
cmake --build AI_auto/build -j
```

Запуск тестов:

```bash
./AI_auto/build/unishop_tests_ai                     # все 70 тестов
./AI_auto/build/unishop_tests_ai --list              # список тестов
./AI_auto/build/unishop_tests_ai --suite unit        # только unit
./AI_auto/build/unishop_tests_ai --suite table       # table-driven наборы
./AI_auto/build/unishop_tests_ai --suite integration # интеграционные
./AI_auto/build/unishop_tests_ai --suite order       # переходы заказа
./AI_auto/build/unishop_tests_ai --test <test_name>  # один тест
./AI_auto/build/unishop_tests_ai --filter <substr>   # по подстроке
ctest --test-dir AI_auto/build --output-on-failure   # через CTest
```

Санитайзеры (ASan/UBSan) для тестов и библиотеки:

```bash
# отдельная конфигурация: AI_auto/build-san, флаги -fsanitize=address,undefined
./AI_auto/tools/run_sanitizers.sh                    # все тесты
./AI_auto/tools/run_sanitizers.sh --suite unit       # выбор тестов как у раннера
```

Проверка памяти и утечек Valgrind:

```bash
./AI_auto/tools/run_valgrind.sh                      # memcheck, --no-fork, exit 99 при ошибке
```

Фаззинг импорта (libFuzzer + ASan/UBSan, корпус и артефакты):

```bash
python3 fuzz/gen_corpus.py AI_auto/fuzz-corpus
cmake -S . -B AI_auto/build-fuzz -DCMAKE_C_COMPILER=clang \
      -DBUILD_FUZZERS=ON -DBUILD_TESTING=OFF -DENABLE_SANITIZERS=ON \
      -DCMAKE_C_FLAGS="-fsanitize=fuzzer-no-link,address,undefined -g -O1"
cmake --build AI_auto/build-fuzz -j
./AI_auto/build-fuzz/fuzz_import AI_auto/fuzz-corpus -max_total_time=900 \
      -timeout=5 -max_len=4096 -rss_limit_mb=1024 \
      -artifact_prefix=AI_auto/fuzz-artifacts/
```

Мутационное тестирование Mull (контейнер `mull-dev-try`):

```bash
./AI_auto/tools/run_mull.sh
```

Покрытие gcovr (HTML + текстовые отчёты по строкам и веткам):

```bash
./AI_auto/tools/run_coverage.sh AI_auto/reports/coverage-after
cat AI_auto/reports/coverage-after/coverage.txt
cat AI_auto/reports/coverage-after/coverage-branches.txt
# HTML: AI_auto/reports/coverage-after/index.html
```

Печать карты API:

```bash
cat AI_auto/api_map.md
./AI_auto/tools/api_map.sh
```

Формат бинарного дампа каталога: `size_t count` + `count` записей
`us_product_t` (только инициализированные поля). Это убирает запись
неинициализированных байтов, которую фиксировал Valgrind.

Требования к тестовым условиям и классификация: `AI_auto/test_conditions.md`.