# GTA5MP — свой multiplayer для GTA V

Собственный движок синхронизации для GTA V (Legacy 1.0.3889), серверно-авторитетный.
Проект **полностью автономный**: не зависит от других папок, переносится копированием.

Спека: Qwen v4.0 (см. `docs/SPEC.md`, положить туда исходный файл спеки).

## Структура

```
CMakeLists.txt          сборка shared + тестов
vcpkg.json              зависимости (GNS, Catch2, spdlog, nlohmann-json, ...)
install-toolchain.ps1   разовая установка компилятора и зависимостей
build.ps1               сборка и прогон тестов одной командой
STATUS.md               что сделано и что дальше

shared/                 общий код: протокол, типы, кодек, снапшоты, state bags
  protocol.h            PacketType, NetChannel, NetFrame
  entity_types.h        EntityNetId, EntityType, AuthorityMode, StateKey
  quantize.h            квантование позиции/угла/скорости
  codec.h / codec.cpp   сериализация снапшотов
  snapshot_ring.h       буфер интерполяции
  state_bag.h           состояние сущности ключ-значение
  math_types.h          Vec3, Quat

tests/                  модульные тесты (Catch2)
server/                 игровой сервер (Фаза 1)
client/                 клиентский ASI-мод (Фаза 2)
web/                    веб-бэкенд и фронтенд (Фаза 3.5+)
vendor/                 сторонние SDK, которые нельзя ставить пакетом
```

## Требования

- Windows 10/11 x64
- Visual Studio 2022 Build Tools с C++ workload (MSVC v143)
- CMake ≥ 3.20
- vcpkg (для GNS, Catch2, spdlog, nlohmann-json)
- Node.js 20 (для фронтенда, позже)

Всё ставится одним скриптом (от администратора):

```
powershell -ExecutionPolicy Bypass -File install-toolchain.ps1
```

## Сборка

```
powershell -ExecutionPolicy Bypass -File build.ps1
```

Или вручную:

```
cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE=C:/tools/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Переносимость

Проект не ссылается на пути вне своей папки:

- зависимости ставятся в `C:\tools` (CMake, vcpkg) — система, а не проект;
- SDK, которые нельзя получить пакетом, кладутся в `vendor/`;
- `build/` создаётся заново и в перенос не входит;
- никаких абсолютных путей в исходниках.

Чтобы перенести на другую машину: скопировать папку целиком, запустить
`install-toolchain.ps1` (если тулчейна нет) и `build.ps1`.
