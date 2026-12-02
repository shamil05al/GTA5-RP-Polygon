# GTA5MP — статус работ

Проект автономный: `C:\GTA5MP`. Переносится копированием папки.

## Фазы (по спеке v4.0)

| Фаза | Статус |
|---|---|
| 0. Фундамент: shared, кодек, квантование, снапшоты, тесты | **код готов, сборка не проверена** |
| 1. Серверное ядро: GNS, registry, ownership, interest, snapshots | следующая |
| 2. Клиентский ASI: entity map, spawn, interp, behavior, hardening | не начата |
| 3. Интеграция: full stack, вождение, урон, resync, нагрузка | не начата |
| 3.5. Web & DB: Drogon, JWT, shop mock, Next.js | не начата |
| 4. Лаунчер: Avalonia | не начата |
| 5. Polish: метрики, replay, LZ4 | не начата |
| 6. Real web: PostgreSQL, реальные сервисы | не начата |

## Написано в фазе 0

```
shared/math_types.h        Vec3, Quat, heading, кратчайшая дуга
shared/entity_types.h      EntityNetId, EntityType, AuthorityMode, StateKey, MoveSpeed
shared/protocol.h          PacketType, NetChannel, NetFrame (20 байт), HandshakeError
shared/quantize.h          позиция 0.5 мм, угол 0.01°, скорость 1 см/с
shared/codec.h + .cpp      ByteWriter/ByteReader, EntitySnapshot, Snapshot
shared/snapshot_ring.h     кольцо 64 сэмпла, интерполяция, экстраполяция ≤ 4 тика
shared/state_bag.h         StateBag на std::variant
tests/                     4 файла: ZT10, ZT1, ZT4, state bags
```

821 строка C++, файлы 60–130 строк (спека: ≤ 500).

## Блокер

Нет C++-тулчейна: ни MSVC, ни CMake, ни vcpkg; прав администратора у агента нет.

Статус установки: `C:\Users\Ideal\Documents\GTA\gta5_custom_mp\toolchain-install.log`
(старая папка — временная, удалить после установки).

### Разблокировка

1. `install-toolchain.ps1` от администратора (VS Build Tools 20–40 мин).
2. `build.ps1` — сборка и тесты.

Ожидаемо: тесты `[quantize]`, `[codec]`, `[ring]`, `[statebag]` проходят.

## Отклонения (DEVIATION)

Пока нет.
