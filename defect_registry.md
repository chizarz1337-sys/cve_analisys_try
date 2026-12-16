# Реестр подтверждённых дефектов UniShop

Реестр составлен по сравнению `baseline-buggy` (`4cefc72`) с исправленной
версией. Каждая запись содержит требование, способ обнаружения,
подтверждающий тест или инструмент и коммит с исправлением.

Все дефекты воспроизводятся на baseline и закрыты в текущей версии.
Ссылки на статический анализ — `report/stage3_static.md` (SA-Bxx), на
фаззинг — `report/stage3_fuzz.md`, на мутации — `report/stage3_mutation.md`.

## Товары

| ID | Дефект | Требование | Обнаружение | Подтверждение | Патч |
|---|---|---|---|---|---|
| D-01 | SKU копируется без нормализации: пробелы не удаляются, регистр не меняется, пустой SKU принимается | SKU trim + upper, пустой запрещён | unit + code review | `test_product_sku_normalization` | `2b26418` |
| D-02 | `strcpy` SKU и name без проверки длины переполняет буферы `sku[16]`/`name[64]` | слишком длинный ввод отвергается, нет OOB | static `SA-B02`, ASan | `test_product_length_limits` | `2b26418` |
| D-03 | Отрицательная цена принимается (проверяется только `stock < 0`) | цена неотрицательна | fuzz/static | `test_fuzz_corpus_invariants` | `2b26418` |
| D-04 | `us_product_reserve` отвергает `quantity == stock` из-за `>=` | резервирование всего остатка допустимо | unit | `test_product_reserve_and_release` | `2b26418` |
| D-05 | `us_product_release` не проверяет отрицательное quantity и переполнение `stock` | quantity ≥ 0, нет переполнения `int` | unit + mutation M07 | `test_product_release_boundary` | `2b26418` |

## Корзина

| ID | Дефект | Требование | Обнаружение | Подтверждение | Патч |
|---|---|---|---|---|---|
| D-06 | Повторное добавление SKU заменяет quantity вместо увеличения | существующий SKU увеличивает количество | unit | `test_cart_add_existing_increases_quantity` | `2b26418` |
| D-07 | Нет проверки вместимости: 17-я строка пишется за границу `lines[16]` | превышение вместимости — ошибка без OOB | unit + ASan | `test_cart_capacity_table` | `2b26418` |
| D-08 | `us_cart_remove` копирует лишний элемент и возвращает `US_ERR_NOT_FOUND` для отсутствующей позиции | удаление идемпотентно, массив сдвигается корректно | unit + mutation M18 | `test_cart_remove_existing_and_missing` | `2b26418` |
| D-09 | Сумма корзины считается в `int`, произведение усекается (6e9 → неверно) | промежуточные вычисления в `int64_t` | unit | `test_cart_subtotal_large_values` | `2b26418` |
| D-10 | Нет проверки переполнения quantity при повторном добавлении | переполнение quantity — ошибка | unit + mutation M04 | `test_cart_quantity_boundary` | `2b26418` |

## Цены

| ID | Дефект | Требование | Обнаружение | Подтверждение | Патч |
|---|---|---|---|---|---|
| D-11 | SAVE10 применяется при `subtotal > 10000`, а не `>= 10000` | скидка от 10000 включительно | unit/table | `test_pricing_coupon_table` (10000) | `2fb1388` |
| D-12 | FIXED5 вычитает 500 даже при сумме 400, итог становится отрицательным | скидка не больше суммы | unit/table | `test_pricing_coupon_table` (400) | `2fb1388` |
| D-13 | VIP 5 % считается от `subtotal` до промокода | VIP применяется после промокода | unit/table | `test_pricing_coupon_table` (20000 + SAVE10 + VIP) | `2fb1388` |
| D-14 | Налог считается от `subtotal`, а не от суммы после скидок | налог после всех скидок | unit/table | `test_pricing_coupon_table` (10000 + SAVE10 + 2000 bp) | `2fb1388` |
| D-15 | Бесплатная доставка при `discounted > 5000` вместо `>= 5000` | бесплатно от 5000 включительно | unit/table | `test_pricing_coupon_table` (5000/4999) | `2fb1388` |
| D-16 | Округление выполняется целочисленным делением (вниз) | half-up | unit/table | `test_pricing_coupon_table` (10005 → 1001) | `2fb1388` |
| D-17 | Нет насыщения при переполнении `int64_t` | вычисления не переполняются | unit | `test_pricing_saturation_without_overflow` | `2fb1388` |
| D-18 | Нет проверки отрицательного `tax_basis_points` | диапазон 0..10000 | unit | `test_pricing_invalid_arguments` | `2fb1388` |

## Аутентификация

| ID | Дефект | Требование | Обнаружение | Подтверждение | Патч |
|---|---|---|---|---|---|
| D-19 | Политика пароля: `<= 8` отвергает ровно 8 символов и не требует букв и цифр | минимум 8, буквы и цифры | unit/table | `test_auth_password_policy_table` | `eb38fde` |
| D-20 | Username не приводится к lower-case, уникальность регистрозависима | нормализация и уникальность после неё | unit | `test_auth_register_login_and_normalization` | `eb38fde` |
| D-21 | Пароль хранится как слабый хеш без соли | KDF с солью | static `SA-B05`, code review | `test_auth_passwords_are_salted_and_hashed` | `eb38fde` |
| D-22 | Сравнение пароля/хеша через `strcmp` (ранний выход) | сравнение в постоянное время | code review SEC-04 | анализ кода | `eb38fde` |
| D-23 | Блокировка наступает после 6-й ошибки, успех не сбрасывает счётчик | блокировка после 5-й, успех сбрасывает | unit/table | `test_auth_lockout_after_five_failures`, `test_auth_success_resets_failure_counter` | `eb38fde` |
| D-24 | Reset-токен из `rand()`, 8 hex-символов | CSPRNG, 15 минут, одноразовый | static `SA-B12` | `test_auth_reset_token_lifecycle` | `eb38fde` |
| D-25 | `token_size` игнорируется, `strcpy` переполняет буфер вызывающего | размер буфера проверяется | unit + mutation | `test_auth_reset_token_lifecycle` (буфер 4) | `eb38fde` |
| D-26 | Неверный пароль печатается в `stderr` | секреты не попадают в логи | static `SA-B06` | `test_auth_does_not_log_secrets` | `eb38fde` |
| D-27 | Reset-токен не гасится после использования | токен одноразовый | unit | `test_auth_reset_token_lifecycle` | `eb38fde` |
| D-28 | `strcpy` username/email без проверки длины | слишком длинный username/email отвергается | static `SA-B01`, ASan | `test_auth_length_limits` | `eb38fde` |

## Заказ

| ID | Дефект | Требование | Обнаружение | Подтверждение | Патч |
|---|---|---|---|---|---|
| D-29 | Снимок заказа хранит указатели на исходные товары; изменение товара меняет заказ | независимый снимок корзины | unit | `test_order_snapshot_is_independent` | `245e9ae` |
| D-30 | При ошибке резервирования ранее зарезервированные остатки не возвращаются | полный откат | unit | `test_order_reservation_rollback` | `245e9ae` |
| D-31 | Матрица переходов не enforced: разрешены `PAID -> PAID`, `NEW -> SHIPPED`, отмена оплаченного/отгруженного | только `NEW -> PAID -> SHIPPED` и `NEW -> CANCELLED` | unit/table | `test_order_state_transition_table` | `245e9ae` |
| D-32 | `strcpy` username в заказе без проверки длины и отсутствие проверки `cart->count` | username < 32, count ≤ 16 | static `SA-B03`, mutation M08/M09 | `test_order_username_length_boundary`, `test_order_full_cart` | `245e9ae` |

## Хранение

| ID | Дефект | Требование | Обнаружение | Подтверждение | Патч |
|---|---|---|---|---|---|
| D-33 | Сохранение — сырой дамп структуры без magic, версии, count и длин | формат с magic/version/count/длинами | code review | `test_storage_save_load_roundtrip`, `test_storage_corrupted_files` | `059da22` |
| D-34 | Загрузка повреждённого/неполного файла затирает актуальный репозиторий | повреждённые данные не меняют репозиторий | integration | `test_storage_corrupted_files`, `test_storage_load_missing_keeps_repository` | `059da22` |
| D-35 | Нет проверки длин и значений при загрузке (SKU/name/price/stock) | все длины и значения проверяются | integration | `test_storage_corrupted_files` | `059da22` |
| D-36 | Нет проверки вместимости в `put`, `search` игнорирует `capacity` | 32 товара; search не пишет за `capacity` | unit | `test_storage_capacity_table`, `test_storage_search_respects_capacity` | `059da22` |
| D-37 | Неатомарная запись и непроверенные `fwrite`/`fread`/`fclose` | атомарная замена через `.tmp` + `rename` | code review + static | `test_storage_save_invalid_path` | `059da22` |

## Файлы, CSV и парсер

| ID | Дефект | Требование | Обнаружение | Подтверждение | Патч |
|---|---|---|---|---|---|
| D-38 | CSV не экранирует запятые, кавычки и переводы строк | корректные кавычки и удвоение кавычек | unit/table | `test_files_csv_escaping_table` | `3e0466f` |
| D-39 | Формульные префиксы `=`, `+`, `-`, `@` не нейтрализуются | ячейка не начинается с формульного префикса | unit/table | `test_files_csv_escaping_table` | `3e0466f` |
| D-40 | Имя файла допускает `/`, `\`, `.`, `..` и абсолютный путь | выход из каталога запрещён | unit/security | `test_files_filename_validation`, `test_files_csv_path_traversal` | `3e0466f` |
| D-41 | Backup выполняет `system("cp ...")`, возможна shell-инъекция | копирование через файловый API | static `SA-B09` | `test_files_backup_errors_and_no_shell` | `3e0466f` |
| D-42 | `memcpy` в парсере без проверки `size`, переполнение `buffer[96]` | размер входа проверяется | static `SA-B10`, fuzz | `test_files_parse_size_bound` | `3e0466f` |
| D-43 | `sscanf` не проверяет преобразование числа и игнорирует мусор | malformed-строки отвергаются | static `SA-B11` | `test_files_parse_malformed_table` | `3e0466f` |
| D-44 | Backup не проверяет ошибки чтения/записи/`fclose`/`rename` | ошибка I/O возвращается, временный файл удаляется | static + mutation M12 | `test_backup_rejects_unreadable_source` | `3e0466f` |

## Итог

- Всего подтверждённых дефектов: **44**.
- Покрытие реестра тестами: каждый дефект связан с unit, table-driven,
  integration, fuzz или mutation-проверкой; D-22 подтверждён анализом кода
  (тайминг-тест нестабилен).
- Дефекты, найденные статическим анализом: D-02, D-05 (частично), D-21,
  D-24, D-26, D-28, D-32, D-33 (частично), D-41–D-44.
- Дефекты, найденные фаззингом/мутациями: D-03, D-05, D-10, D-18 (границы),
  D-32, D-44 (усиление тестов).