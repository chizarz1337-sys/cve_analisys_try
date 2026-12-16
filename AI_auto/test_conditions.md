# Тестовые условия UniShop (AI_auto)

Классы условий:

* **normal** — штатный сценарий, ожидается успех;
* **boundary** — граница диапазона/лимита/порога;
* **malformed** — некорректные или неполные входные данные;
* **failure injection** — искусственно созданный сбой (нет остатка, битый
  файл, исчерпан лимит);
* **state transition** — проверка перехода/запрета перехода состояния;
* **security** — переполнение буфера, инъекция, повторное использование
  токена, утечка/обход аутентификации.

Ниже 84 условия. Колонка «Тест» указывает, где условие реализовано:
`uN` — unit, `TN` — table-driven набор, `IN` — интеграционный, `OTN` —
переходы заказа. Часть условий покрыта несколькими тестами.

## Product

| ID | Условие | Класс | Ожидание | Тест |
|---|---|---|---|---|
| P1 | Корректная инициализация карточки | normal | `US_OK`, поля заполнены | u1 |
| P2 | `us_product_init(NULL, ...)` | malformed | `US_ERR_ARGUMENT` | u2 |
| P3 | `sku == NULL` / `name == NULL` | malformed | `US_ERR_ARGUMENT` | u2 |
| P4 | Отрицательный `stock` | malformed | `US_ERR_ARGUMENT` | u2, T1 |
| P5 | Длина `sku` = 17 (лимит 16) | boundary, security | `US_ERR_RANGE`, нет записи за структуру | u3, T1 |
| P6 | Длина `name` = 65 (лимит 64) | boundary, security | `US_ERR_RANGE`, нет записи за структуру | u3, T1 |
| P7 | Пустые `sku`/`name` | malformed | `US_ERR_ARGUMENT` | T1 |
| P8 | Резерв ровно всего остатка `q == stock` | boundary | `US_OK`, stock = 0 | u4, T2 |
| P9 | Резерв больше остатка `q > stock` | boundary | `US_ERR_STOCK`, stock не меняется | T2 |
| P10 | Резерв нуля при нулевом остатке | boundary | `US_OK`, stock = 0 | T2 |
| P11 | Резерв отрицательного количества | malformed | `US_ERR_ARGUMENT` | T2 |
| P12 | Освобождение отрицательного количества | malformed | `US_ERR_ARGUMENT`, stock не меняется | u5, T2 |
| P13 | Освобождение нуля | boundary | `US_OK` | T2 |
| P14 | Освобождение остатка с переполнением `int` (stock = `INT_MAX`) | boundary, failure injection | `US_ERR_RANGE`, stock не меняется | u26 |

## Cart

| ID | Условие | Класс | Ожидание | Тест |
|---|---|---|---|---|
| C1 | Добавление новой строки | normal | `US_OK`, count = 1 | u6 |
| C2 | Повторное добавление того же SKU | normal | количество суммируется | u7, T3 |
| C3 | Добавление с quantity = 0 | boundary | `US_ERR_ARGUMENT`, строка не меняется | T3 |
| C4 | Добавление с quantity < 0 | malformed | `US_ERR_ARGUMENT` | T3 |
| C5 | 17-я уникальная строка (лимит `US_CART_MAX` = 16) | boundary, failure injection | `US_ERR_RANGE`, переполнения нет | u8 |
| C6 | Subtotal 2 × 3 000 000 000 центов | boundary | 6 000 000 000 (int64, без переполнения) | u9 |
| C7 | Удаление средней строки | normal | массив сдвинут, порядок сохранён | u10 |
| C8 | Удаление отсутствующего SKU | malformed | `US_ERR_NOT_FOUND` | u10 |
| C9 | Удаление последней строки полной корзины в heap-объекте | security | чтения за границей массива нет (ASan/Valgrind) | u27 |
| C10 | Subtotal с переполнением `int64_t` | boundary | насыщение до `INT64_MAX`, без signed UB | u28 |

## Pricing

| ID | Условие | Класс | Ожидание | Тест |
|---|---|---|---|---|
| R1 | `cart == NULL` или `out == NULL` | malformed | `US_ERR_ARGUMENT` | u11 |
| R2 | `tax_basis_points = 10001` | boundary | `US_ERR_ARGUMENT` | u12, T5 |
| R3 | `tax_basis_points = -1` | failure injection | `US_ERR_ARGUMENT` | u12, T5 |
| R4 | Налог 0% | normal | tax = 0 | T5 |
| R5 | Налог 20% | normal | tax = subtotal/5 | T5, u14 |
| R6 | Налог 100% (граница) | boundary | tax = subtotal | T5 |
| R7 | SAVE10 при subtotal = 10000 | boundary | скидки нет (порог строго >) | T4 |
| R8 | SAVE10 при subtotal = 10001 | boundary | скидка 10% | T4 |
| R9 | SAVE10 при subtotal = 5000 | boundary | скидки нет | T4 |
| R10 | FIXED5 при subtotal = 300 | boundary | скидка урезана до 300, total >= 0 | u13, T4 |
| R11 | FIXED5 при subtotal = 5000 | normal | скидка 500, доставка 499 | T4 |
| R12 | Неизвестный купон | malformed | скидка 0 | T4 |
| R13 | SAVE10 + vip | normal | сумма скидок 15%, налог после скидки | u14 |
| R14 | Порог бесплатной доставки (5000/5001) | boundary | 499 / 0 | T4 |

## Auth

| ID | Условие | Класс | Ожидание | Тест |
|---|---|---|---|---|
| A1 | Регистрация и вход с верным паролем | normal | `US_OK` | u15 |
| A2 | Вход с неверным паролем | malformed | `US_ERR_AUTH` | u15 |
| A3 | Вход несуществующего пользователя | malformed | `US_ERR_AUTH` | u15 |
| A4 | Пароль 7 символов | boundary | `US_ERR_ARGUMENT` | u16, T6 |
| A5 | Пароль ровно 8 символов | boundary | `US_OK` | u16, T6 |
| A6 | Дубликат имени пользователя | malformed | `US_ERR_STATE` | T6 |
| A7 | `username == NULL` | malformed | `US_ERR_ARGUMENT` | T6 |
| A8 | `username` длиной 47 (лимит 32) | boundary, security | `US_ERR_RANGE`, нет записи за структуру | u17 |
| A9 | 6 неверных входов подряд | failure injection | после 6-й ошибки аккаунт блокируется | u18 |
| A10 | Вход с верным паролем во время блокировки | security, state transition | `US_ERR_AUTH` | u18 |
| A11 | Вход после истечения блокировки | boundary | `US_OK` | u18 |
| A12 | Буфер токена меньше 9 байт | boundary, security | `US_ERR_RANGE`, буфер не переполняется | u19 |
| A13 | Сброс на пароль из 5 символов | boundary, security | `US_ERR_ARGUMENT`, старый пароль работает | u20 |
| A14 | Сброс ровно в момент истечения токена | boundary | `US_ERR_AUTH` | T7 |
| A15 | Сброс с чужим токеном | security | `US_ERR_AUTH` | T7 |
| A16 | Повторное использование токена сброса | security | `US_ERR_AUTH` | I6 |

## Storage

| ID | Условие | Класс | Ожидание | Тест |
|---|---|---|---|---|
| S1 | put/find/update по SKU | normal | count стабилен, поля обновлены | u21 |
| S2 | Поиск отсутствующего SKU | normal | NULL | u21 |
| S3 | 33-й товар (лимит `US_PRODUCTS_MAX` = 32) | boundary, failure injection | `US_ERR_RANGE`, переполнения нет | u22 |
| S4 | Загрузка из усечённого файла | failure injection | `US_ERR_FORMAT` | u23 |
| S5 | Поиск: совпадений больше, чем capacity | boundary, security | записано не больше capacity | I5 |
| S6 | save → load roundtrip | normal | данные совпадают | I4 |
| S7 | Поиск по подстроке имени | normal | найдены совпадения | I5 |
| S8 | save/load пишет только инициализированные байты (нет утечки содержимого стека) | security | Valgrind: 0 uninitialised bytes | I4 |

## Files

| ID | Условие | Класс | Ожидание | Тест |
|---|---|---|---|---|
| F1 | CSV-экспорт каталога | normal | заголовок + строки товаров | u24, I4 |
| F2 | Путь/имя файла с shell-метасимволами | security | `US_ERR_ARGUMENT`, команда не выполняется | u25 |
| F3 | Разбор корректной строки товара | normal | `US_OK` и поля | T8 |
| F4 | Строка без последнего поля | malformed | `US_ERR_FORMAT` | T8 |
| F5 | Строка с мусором после stock | malformed | `US_ERR_FORMAT` | T8 |
| F6 | Пустая строка | malformed | `US_ERR_FORMAT` | T8 |
| F7 | Отрицательная цена | malformed | `US_ERR_FORMAT` | T8 |
| F8 | Отрицательный stock | malformed | `US_ERR_ARGUMENT` | T8 |
| F9 | Путь экспорта длиннее буфера 128 байт | security | `US_ERR_RANGE`, без stack-buffer-overflow | u29 |

## Order

| ID | Условие | Класс | Ожидание | Тест |
|---|---|---|---|---|
| O1 | Создание заказа резервирует остаток | normal, state transition | stock уменьшен, status = NEW | I1 |
| O2 | Создание заказа очищает корзину | state transition | cart.count = 0 | I1 |
| O3 | Ошибка резерва второй позиции | failure injection | первая позиция возвращена в stock | I2 |
| O4 | Отмена заказа возвращает остаток | state transition | stock восстановлен, status = CANCELLED | I3 |
| O5 | Повторная отмена | state transition | `US_ERR_STATE`, остаток не меняется | I3 |
| O6 | Полный цикл NEW → PAID → SHIPPED | state transition | успешные переходы | I1 |
| O7 | pay из NEW | state transition | `US_OK`, PAID | OT1 |
| O8 | pay из PAID/SHIPPED/CANCELLED | state transition | `US_ERR_STATE`, статус не меняется | OT1 |
| O9 | ship из NEW | state transition | `US_ERR_STATE` | OT2 |
| O10 | ship из PAID | state transition | `US_OK`, SHIPPED | OT2 |
| O11 | ship из SHIPPED/CANCELLED | state transition | `US_ERR_STATE` | OT2 |
| O12 | cancel из NEW | state transition | `US_OK`, CANCELLED | OT3 |
| O13 | cancel из PAID/SHIPPED/CANCELLED | state transition | `US_ERR_STATE` | OT3 |

## Матрица состояний заказа

| Текущее \ Событие | pay | ship | cancel |
|---|---|---|---|
| NEW | PAID | `US_ERR_STATE` | CANCELLED |
| PAID | `US_ERR_STATE` | SHIPPED | `US_ERR_STATE` |
| SHIPPED | `US_ERR_STATE` | `US_ERR_STATE` | `US_ERR_STATE` |
| CANCELLED | `US_ERR_STATE` | `US_ERR_STATE` | `US_ERR_STATE` |

## Сводка

| Класс | Условий (условие может иметь две классификации) |
|---|---|
| normal | 16 |
| boundary | 27 |
| malformed | 19 |
| failure injection | 7 |
| state transition | 13 |
| security | 13 |

Всего 84 условия. В коде они реализованы 53 unit-тестами (25 базовых,
4 регрессионных теста на находки санитайзеров, 8 тестов на guard/error
пути, тест на утечку пароля в лог, тест на переполнение в pricing и 14
тестов-канареек для мутантов Mull), 8 table-driven наборами,
6 интеграционными тестами и 3 тестами переходов заказа (12 переходов
матрицы), итого 70 тестов.