# Команды ValStore

В консоли `CLEAR` очищает экран, `QUIT` и `EXIT` завершают сеанс.

## String

Строки — базовый тип. Каждый ключ хранит одно строковое значение.

| Команда | Синтаксис | Описание |
|---------|-----------|----------|
| `SET` | `SET key value` | Установить значение ключа |
| `GET` | `GET key` | Получить значение ключа |
| `STRLEN` | `STRLEN key` | Вернуть длину строкового значения |
| `APPEND` | `APPEND key value` | Добавить строку к существующему значению |
| `MSET` | `MSET key value [key value ...]` | Записать несколько пар |
| `MGET` | `MGET key [key ...]` | Прочитать значения в порядке запроса |
| `GETSET` | `GETSET key value` | Записать значение и вернуть предыдущее |
| `EXPIRE` | `EXPIRE key seconds` | Установить TTL ключа в секундах |
| `TTL` | `TTL key` | Вернуть оставшееся время жизни ключа в секундах |

## List

Список — упорядоченная последовательность строк. Элементы можно добавлять и извлекать с обоих концов.

| Команда | Синтаксис | Описание |
|---------|-----------|----------|
| `LPUSH` | `LPUSH key value [value ...]` | Добавить элементы в начало списка |
| `RPUSH` | `RPUSH key value [value ...]` | Добавить элементы в конец списка |
| `LPOP` | `LPOP key [count]` | Извлечь и вернуть элементы из начала списка |
| `RPOP` | `RPOP key [count]` | Извлечь и вернуть элементы из конца списка |
| `LLEN` | `LLEN key` | Вернуть длину списка |
| `LRANGE` | `LRANGE key start stop` | Вернуть подсписок по индексам (поддерживаются отрицательные индексы) |
| `LINDEX` | `LINDEX key index` | Вернуть элемент по индексу |
| `LSET` | `LSET key index value` | Установить значение элемента по индексу |
| `LINSERT` | `LINSERT key BEFORE\|AFTER pivot value` | Вставить элемент до или после опорного значения |

## Set

Множество — неупорядоченная коллекция уникальных строк.

| Команда | Синтаксис | Описание |
|---------|-----------|----------|
| `SADD` | `SADD key member [member ...]` | Добавить элементы в множество |
| `SREM` | `SREM key member [member ...]` | Удалить элементы из множества |
| `SISMEMBER` | `SISMEMBER key member` | Проверить принадлежность элемента множеству |
| `SMEMBERS` | `SMEMBERS key` | Вернуть все элементы множества |
| `SCARD` | `SCARD key` | Вернуть количество элементов |
| `SUNION` | `SUNION key [key ...]` | Объединение нескольких множеств |
| `SINTER` | `SINTER key [key ...]` | Пересечение нескольких множеств |
| `SDIFF` | `SDIFF key [key ...]` | Разность множеств (элементы первого, отсутствующие в остальных) |
| `SMOVE` | `SMOVE source destination member` | Переместить элемент из одного множества в другое |

## Geospatial index

Геопространственный индекс — хранит координаты точек (долгота, широта) и позволяет выполнять запросы по расстоянию.

| Команда | Синтаксис | Описание |
|---------|-----------|----------|
| `GEOADD` | `GEOADD key longitude latitude member [longitude latitude member ...]` | Добавить точки с координатами |
| `GEOPOS` | `GEOPOS key member [member ...]` | Получить координаты точек |
| `GEOCOORDS` | `GEOCOORDS key member` | Получить координаты одной точки |
| `GEOKEYS` | `GEOKEYS key` | Перечислить имена точек |
| `GEODIST` | `GEODIST key member1 member2 [unit]` | Вычислить расстояние между двумя точками. Единицы измерения — `m`, `km`, `mi`, `ft` |
| `GEOSEARCH` | `GEOSEARCH key FROMLONLAT lon lat BYRADIUS radius unit [ASC\|DESC] [COUNT count]` | Найти точки в заданном радиусе от координаты |
| `GEOSEARCHSTORE` | `GEOSEARCHSTORE dest source FROMLONLAT lon lat BYRADIUS radius unit [ASC\|DESC] [COUNT count]` | То же, но сохранить результат в новый ключ |

## Общие команды

| Команда | Синтаксис | Описание |
|---------|-----------|----------|
| `TYPE` | `TYPE key` | Вернуть тип значения — `string`, `list`, `set`, `geo`, `none` |
| `DEL` | `DEL key [key ...]` | Удалить ключи любого типа |
| `EXISTS` | `EXISTS key [key ...]` | Проверить существование ключей любого типа |
| `KEYS` | `KEYS [pattern]` | Перечислить ключи по паттерну |
| `FLUSHDB` | `FLUSHDB` | Удалить все ключи |
| `CONFIG SET` | `CONFIG SET maxmemory <bytes>` | Установить лимит памяти в байтах (0 — без лимита) |
| `CONFIG GET` | `CONFIG GET maxmemory` | Получить текущий лимит памяти |
| `DBSIZE` | `DBSIZE` | Вернуть количество ключей в хранилище |
| `MEMORY USAGE` | `MEMORY USAGE key` | Вернуть оценку потребляемой ключом памяти в байтах |
