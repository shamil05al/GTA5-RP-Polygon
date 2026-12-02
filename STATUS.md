# GTA5MP — статус работ

Проект автономный: `C:\GTA5MP`. Переносится копированием папки.
Репозиторий: https://github.com/shamil05al/GTA5-RP-Polygon (private)

## Фазы (по спеке v4.0)

| Фаза | Статус |
|---|---|
| 0. Фундамент: shared, кодек, квантование, снапшоты, state bags | **сдано**: собирается, 39 тестов зелёные |
| 1. Серверное ядро: registry, ownership, interest, snapshots | **ядро готово и протестировано**, GNS и main — следующий шаг |
| 2. Клиентский ASI | не начата |
| 3. Интеграция | не начата |
| 3.5. Web & DB | не начата |
| 4. Лаунчер | не начата |
| 5. Polish | не начата |
| 6. Real web | не начата |

## Тулчейн

| Компонент | Версия/путь |
|---|---|
| MSVC | 19.44 (VS 2022 Build Tools) |
| CMake | C:\tools\cmake |
| Git | установлен системно + портативный в `.tools/` |
| vcpkg | C:\tools\vcpkg |
| Catch2 | 3.16.1 |
| nlohmann-json | 3.12.0 |

## Проверено

```
shared.lib        собран
server_core.lib   собран
tests.exe         39 тестов, 171 проверка — ВСЕ ПРОШЛИ
```

## Что покрыто тестами

| Тест | Проверка |
|---|---|
| ZT10 | квантование позиции: ошибка ≤ 1 мм |
| ZT1 | снапшот: кодирование/декодирование без потерь, битые данные |
| ZT4 | кольцо снапшотов: пустое, интерполяция, экстраполяция ≤ 200 мс |
| — | поворот по кратчайшей дуге (350° → 10°) |
| — | реестр: уникальные id, generation (BAN-9), NaN-позиции |
| — | владение: игрок не мигрирует, grace 2 с, гистерезис 50 м |
| — | видимость: enter 400 / exit 450, измерения, лимит |

## Сборка

```
powershell -ExecutionPolicy Bypass -File build.ps1
```

или вручную:

```
C:\tools\cmake\bin\cmake.exe -B build -S . -G "Visual Studio 17 2022" -A x64 -DCMAKE_TOOLCHAIN_FILE=C:/tools/vcpkg/scripts/buildsystems/vcpkg.cmake
C:\tools\cmake\bin\cmake.exe --build build --config Release
build\Release\tests.exe
```

## Дальше (фаза 1, остаток)

1. `gns_server.cpp` — сетевой слой на GameNetworkingSockets.
2. `connection_manager.cpp` — сессии, рукопожатие, тикеты через ITicketValidator.
3. `main.cpp` — тик-луп 30 Гц, снапшоты 20 Гц, интерес 5 Гц.
4. Тест: два клиента подключаются и видят друг друга (T1).

## Отклонения (DEVIATION)

- `vcpkg.json` пока содержит только catch2 и nlohmann-json. GameNetworkingSockets,
  spdlog, prometheus-cpp, lz4 будут добавлены в шаге сетевого слоя — иначе
  манифест тянет многочасовую сборку на этапе конфигурации.