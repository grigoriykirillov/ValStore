# Проверка ValStore

## Запуск

Из корня проекта с CMake и компилятором C++23 выполните

```sh
cmake --preset tests
cmake --build --preset tests --parallel
ctest --preset tests --parallel 4
python3 benchmarks/cli/verify.py build/debug/bin/valstore
```

CMake ищет установленный GoogleTest с GoogleMock. Если его нет, используется GoogleTest 1.16.0 через FetchContent. Для автономной сборки передайте при конфигурации `-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=/path/to/googletest` с путём к корню распакованных исходников.

CTest позволяет повторить отдельный случай по имени, например

```sh
ctest --preset tests -R 'Members4096|DeadlineOverflow|UnknownOrigin'
```

Для проверки зависимости от порядка в одном процессе используйте GoogleTest напрямую

```sh
build/debug/tests/valstore_unit_tests --gtest_shuffle --gtest_repeat=10 --gtest_random_seed=2026
build/debug/tests/valstore_integration_tests --gtest_shuffle --gtest_repeat=10 --gtest_random_seed=2026
```

## Структура

- [Модульные тесты](../tests/unit) повторяют домены ядра. Сроками управляют через FakeClock. Проверки HashMap используют эталонную таблицу, а поиск в QuadTree сравнивают с полным перебором.
- [Интеграционные тесты](../tests/integration) выполняют команды через публичный API. Для каждого теста создаётся отдельная база. Сценарии разделены на общие контракты команд, состояние базы, списки, множества, Geo, параметры запуска и клиентские сессии.
- [Проверка CLI](../benchmarks/cli/verify.py) запускает реальное приложение через файл и канал. Её 96 запусков учитываются отдельно от GoogleTest и покрытия.

## Локальная проверка

На macOS ARM64 с Clang 23.1.8 прошли 125 модульных и 89 интеграционных сценариев GoogleTest. Количество зависит от платформы. Три проверки с парами сокетов доступны на POSIX, а сравнение двух способов умножения требует поддержки 128-битного целого.

| Сборка | Проверки |
|---|---|
| Debug без SIMD | 214 сценариев GoogleTest, 96 запусков CLI |
| Release с автоматическим выбором SIMD | 214 сценариев GoogleTest, 96 запусков CLI, проверка запуска Google Benchmark |
| Debug с AddressSanitizer и UndefinedBehaviorSanitizer | 214 сценариев GoogleTest |
| Debug с ThreadSanitizer | 214 сценариев GoogleTest |

В отдельном приложении CMake проверены подключение `valstore::core` при `BUILD_CLI=OFF` и пример из [README](../README.md#встраивание).

### Покрытие

| Область | Строки | Ветви |
|---|---:|---:|
| Ядро и публичный API | 3018/3072 (98,24%) | 1048/1152 (90,97%) |
| Приложение | 256/326 (78,53%) | 108/154 (70,13%) |
| Всего | 3274/3398 (96,35%) | 1156/1306 (88,51%) |

Измерение выполнено в Debug с LLVM 23.1.8, флагами `-fprofile-instr-generate -fcoverage-mapping`, инструментами `llvm-profdata` и `llvm-cov`. В отчёт входят `src`, `include` и `apps`. Для единого профиля общих заголовков обе тестовые цели и точка входа приложения под отдельным именем собраны во временный исполняемый файл. Перед GoogleTest он вызвал CLI с `--help`. Отдельные запуски CLI и нагрузочные проверки в покрытие не входят.

### Сетевые проверки

На POSIX тесты используют `socketpair`. Они проверяют обработку фрагментов команд, CRLF, отправку больших ответов и закрытие простаивающих соединений. Дополнительно под ThreadSanitizer проверена одновременная работа клиентов с чтением, записью, изменением TTL, медленным получателем и разрывом соединения.

Локальное окружение запретило `bind` на `127.0.0.1`. Приём реальных TCP-подключений и повторное подключение требуют отдельного запуска в среде с разрешённым прослушиванием порта. Также остаются нативные проверки Linux и Windows.

```sh
python3 benchmarks/server/bench.py --modes tcp --binary build/release/bin/valstore --clients 1 4
```
