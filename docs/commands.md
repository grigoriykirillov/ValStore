<div align="center">

# ValStore commands

[Keys](#keys) · [Strings](#strings) · [Lists](#lists) · [Sets](#sets) · [Geospatial indexes](#geospatial-indexes) · [Database](#database)

</div>

The [console and TCP server](testing.md#console-and-tcp-server) accept one command per line. Enclose arguments that contain spaces in double quotes.

```text
SET cart:42 "ready for checkout"
EXPIRE cart:42 60
GET cart:42
```

`CLEAR` clears the console. `QUIT` and `EXIT` end the current console or TCP session.

In the tables, square brackets indicate optional arguments. An ellipsis (`...`) means the preceding argument or group can repeat.

## Keys

These commands work with every value type.

| Syntax | Effect |
|---|---|
| `TYPE key` | Return `string`, `list`, `set`, `geo`, or `none`. |
| `EXISTS key [key ...]` | Count the supplied keys that exist. |
| `KEYS [pattern]` | List matching keys. `*` matches any sequence and `?` matches one byte. Omit the pattern to list all keys. |
| `DEL key [key ...]` | Delete keys and return the number removed. |
| `EXPIRE key seconds` | Set the key's lifetime in seconds. |
| `TTL key` | Return whole seconds remaining, `(no key)` for a missing key, or `(no expiry)` for a persistent key. |
| `MEMORY USAGE key` | Estimate the key's memory usage in bytes. |

## Strings

| Syntax | Effect |
|---|---|
| `SET key value` | Store a string. |
| `GET key` | Read a string. |
| `GETSET key value` | Replace a string and return the previous value. |
| `STRLEN key` | Return the length in bytes. |
| `APPEND key value` | Append text to a string. |
| `MSET key value [key value ...]` | Store multiple key-value pairs. |
| `MGET key [key ...]` | Read values in the requested order. Missing keys and non-string values return `(nil)`. |

## Lists

Indexes start at zero. Negative indexes count backward from the end, so `LRANGE jobs 0 -1` reads the entire list.

| Syntax | Effect |
|---|---|
| `LPUSH key value [value ...]` | Push values onto the front. |
| `RPUSH key value [value ...]` | Push values onto the back. |
| `LPOP key [count]` | Remove and return values from the front. |
| `RPOP key [count]` | Remove and return values from the back. |
| `LLEN key` | Count the elements. |
| `LRANGE key start stop` | Read a range, including both endpoints. |
| `LINDEX key index` | Read one element. |
| `LSET key index value` | Replace one element. |
| `LINSERT key BEFORE\|AFTER pivot value` | Insert a value next to the pivot. |

## Sets

A set stores unique strings. For example, `SDIFF active blocked` returns the active members that do not appear in `blocked`.

| Syntax | Effect |
|---|---|
| `SADD key member [member ...]` | Add members. |
| `SREM key member [member ...]` | Remove members. |
| `SISMEMBER key member` | Check membership. |
| `SMEMBERS key` | List all members. |
| `SCARD key` | Count the members. |
| `SUNION key [key ...]` | Return members present in any set. |
| `SINTER key [key ...]` | Return members present in every set. |
| `SDIFF key [key ...]` | Return members found only in the first set. |
| `SMOVE source destination member` | Move a member between sets. |

## Geospatial indexes

Coordinates are in degrees, longitude first (−180 to 180), then latitude (−85.05112878 to 85.05112878). Distance units are `m`, `km`, `mi`, and `ft`.

| Syntax | Effect |
|---|---|
| `GEOADD key longitude latitude member [longitude latitude member ...]` | Add or update named points. |
| `GEOPOS key member [member ...]` | Read coordinates for several points. |
| `GEOCOORDS key member` | Read coordinates for one point. |
| `GEOKEYS key` | List point names. |
| `GEODIST key member1 member2 [unit]` | Measure the distance between two points. The default unit is metres. |

### Radius search

```text
GEOSEARCH key FROMLONLAT lon lat BYRADIUS radius unit [ASC|DESC] [COUNT n]
GEOSEARCHSTORE destination source FROMLONLAT lon lat BYRADIUS radius unit [ASC|DESC] [COUNT n]
```

`GEOSEARCH` returns matching names. `GEOSEARCHSTORE` saves the matches under the destination key. The default order is nearest first (`ASC`). Use `DESC` for farthest first. An empty result removes the destination key.

The following query finds up to five cafés within one kilometre of the search point.

```text
GEOADD cafes 2.3522 48.8566 central
GEOSEARCH cafes FROMLONLAT 2.35 48.86 BYRADIUS 1 km ASC COUNT 5
```

## Database

> [!WARNING]
> `FLUSHDB` clears the entire database for every connected client. This action cannot be undone.

| Syntax | Effect |
|---|---|
| `DBSIZE` | Count the keys in the database. |
| `CONFIG GET maxmemory` | Read the memory limit in bytes. |
| `CONFIG SET maxmemory size` | Set the memory limit in bytes or with a binary unit, such as `512kb` or `1 MB`. Use `0` for unlimited storage. |
| `FLUSHDB` | Delete all keys. |
