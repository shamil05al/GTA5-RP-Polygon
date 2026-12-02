# GTA V CUSTOM MULTIPLAYER — ПОЛНАЯ СПЕЦИФИКАЦИЯ (ЕДИНЫЙ ФАЙЛ)
## Story Mode + Server-Authoritative OneSync + Web/DB Infrastructure
## Версия: 4.0 (Final Consolidated)
## Билд: GTA V Legacy 1.0.3889 | SHV v3889.0 | C++20 | GNS | Drogon | Next.js
##
## ЭТОТ ФАЙЛ — ЕДИНСТВЕННЫЙ ИСТОЧНИК ИСТИНЫ ДЛЯ ИИ-АГЕНТА.

################################################################################
#   ЧАСТЬ I. СТЕК ТЕХНОЛОГИЙ
################################################################################

1.1 ЯЗЫКИ
  Сервер:           C++20
  Клиент (ASI):     C++20
  Веб-бэкенд:       C++20 (Drogon) — общий /shared с игровым сервером
  Лаунчер:          C# .NET 8 (Avalonia/WPF)
  Фронтенд:         TypeScript (Next.js 14+ App Router)
  Конфиги:          JSON
  Протокол:         C++ headers (compile-time truth)
  ЗАПРЕЩЕНО: Python, Lua, JS, Java для сервера/клиента.

1.2 БИБЛИОТЕКИ
  Транспорт:       GameNetworkingSockets    vcpkg install gamenetworkingsockets:x64-windows
  Hook GTA V:      ScriptHookV SDK v3889.0  dev-c.com/gtav/scripthookv/
  ASI Loader:      dinput8.dll              в корень GTA V
  Веб-фреймворк:   Drogon (latest)          vcpkg install drogon:x64-windows
  Тесты:           Catch2 v3.x              vcpkg install catch2:x64-windows
  Логирование:     spdlog                   vcpkg install spdlog:x64-windows
  JSON:            nlohmann/json            vcpkg install nlohmann-json:x64-windows
  Метрики:         prometheus-cpp           vcpkg install prometheus-cpp:x64-windows
  Сжатие (opt):    LZ4                      vcpkg install lz4:x64-windows
  БД (prod):       PostgreSQL 16+
  БД (dev/test):   SQLite (встроен в Drogon)
  ЗАПРЕЩЕНО: ENet, Lidgren, RakNet, Boost.Asio, raw sockets.

1.3 ИНСТРУМЕНТЫ
  CMake >= 3.20, VS2022 MSVC x64 v143+, vcpkg manifest mode, Git, Node.js 20+.

################################################################################
#   ЧАСТЬ II. СТРУКТУРА ПРОЕКТА
################################################################################

gta5_custom_mp/
├── CMakeLists.txt
├── vcpkg.json
├── shared/                         ← ОБЩИЙ КОД (game + web + tests)
│   ├── protocol.h                  PacketType, NetChannel, NetFrame, версии
│   ├── entity_types.h              EntityType, StateKey, AuthorityMode enums
│   ├── quantize.h                  encodePos/Rot/Vel, decode (RAGE scale)
│   ├── codec.h / codec.cpp         Encode/Decode для всех пакетов
│   ├── snapshot_ring.h             Ring buffer[32] + delta logic
│   ├── state_bag.h                 StateBag<Key,Value> + delta serialization
│   ├── math_types.h                Vec3, Quat
│   └── web_types.h                 API DTOs: ShopItemDto, PurchaseRequest/Response
│
├── server/                         ← ИГРОВОЙ СЕРВЕР
│   ├── main.cpp                    Entry point, GNS init, tick loop
│   ├── net/
│   │   ├── gns_server.h/cpp
│   │   ├── connection_manager.h/cpp
│   │   └── rate_limiter.h
│   ├── world/
│   │   ├── entity_registry.h/cpp   Master state + StateBags
│   │   ├── ownership_manager.h/cpp
│   │   ├── interest_manager.h/cpp
│   │   └── population_manager.h/cpp
│   ├── sync/
│   │   ├── snapshot_builder.h/cpp
│   │   ├── state_bag_sync.h/cpp
│   │   └── input_validator.h/cpp
│   ├── rpc/
│   │   ├── rpc_router.h/cpp
│   │   ├── handlers/
│   │   └── rpc_definitions.h
│   ├── auth/
│   │   ├── ticket_validator.h/cpp
│   │   └── session_manager.h/cpp
│   ├── bridge/                     ← СВЯЗЬ С ВЕБ-БЭКЕНДОМ
│   │   ├── game_bridge.h/cpp       Named pipe client (optional!)
│   │   └── bridge_protocol.h
│   └── config/
│       ├── server_config.h/cpp
│       └── default_config.json
│
├── client/                         ← КЛИЕНТСКИЙ ASI МОД
│   ├── dllmain.cpp
│   ├── net/
│   │   ├── gns_client.h/cpp
│   │   ├── inbound_queue.h
│   │   └── outbound_queue.h
│   ├── world/
│   │   ├── entity_map.h/cpp
│   │   ├── spawn_queue.h/cpp
│   │   ├── model_loader.h/cpp
│   │   └── cleanup.h/cpp
│   ├── sync/
│   │   ├── interpolation_buffer.h/cpp
│   │   ├── behavior_ped.h/cpp
│   │   ├── behavior_vehicle.h/cpp
│   │   └── local_prediction.h/cpp
│   ├── hardening/
│   │   ├── population_suppressor.h/cpp
│   │   ├── pause_controller.h/cpp
│   │   ├── death_interceptor.h/cpp
│   │   └── script_killer.h/cpp
│   ├── ui/
│   │   ├── debug_overlay.h/cpp
│   │   └── chat_ui.h/cpp
│   └── config/client_config.h/cpp
│
├── web/                            ← ВЕБ-БЭКЕНД + ФРОНТЕНД
│   ├── CMakeLists.txt              Drogon build
│   ├── server/
│   │   ├── main.cpp                Drogon app entry, DI container
│   │   ├── config/web_config.json
│   │   ├── auth/
│   │   │   ├── i_auth_service.h            ← ИНТЕРФЕЙС
│   │   │   ├── jwt_service.h/cpp
│   │   │   └── auth_middleware.h
│   │   ├── shop/
│   │   │   ├── i_shop_service.h            ← ИНТЕРФЕЙС
│   │   │   ├── shop_service_mock.h/cpp     ← МОК (Фаза 3.5)
│   │   │   ├── shop_service_db.h/cpp       ← REAL DB (Фаза 6)
│   │   │   ├── shop_controller.h/cpp
│   │   │   └── shop_ws_handler.h/cpp
│   │   ├── player/
│   │   │   ├── i_player_service.h
│   │   │   ├── player_service_mock.h/cpp
│   │   │   ├── player_service_db.h/cpp
│   │   │   └── player_controller.h/cpp
│   │   ├── admin/
│   │   │   ├── i_admin_service.h
│   │   │   ├── admin_service_mock.h/cpp
│   │   │   ├── admin_controller.h/cpp
│   │   │   └── admin_middleware.h
│   │   ├── bridge/
│   │   │   ├── web_bridge.h/cpp
│   │   │   └── bridge_protocol.h
│   │   └── db/
│   │       ├── migrations/
│   │       │   ├── 001_create_users.sql
│   │       │   ├── 002_create_characters.sql
│   │       │   ├── 003_create_shop_items.sql
│   │       │   ├── 004_create_transactions.sql
│   │       │   ├── 005_create_inventory.sql
│   │       │   └── 006_seed_shop_items.sql
│   │       └── models/
│   │           ├── user.h, character.h, shop_item.h
│   │           ├── transaction.h, inventory_item.h
│   └── frontend/                   Next.js App Router
│       ├── package.json, next.config.ts, tailwind.config.ts
│       └── src/
│           ├── app/ (layout, login, register, shop, inventory, profile, admin/*)
│           ├── components/ (ui/, shop/, admin/, layout/)
│           ├── lib/ (api.ts, auth.ts, websocket.ts, types.ts)
│           └── stores/
│
├── launcher/                       ← C# .NET 8
│   ├── Launcher.sln, MainWindow.xaml
│   ├── Services/ (Auth, ServerList, GameLauncher, Updater, PipeServer)
│   └── Models/ (ServerInfo, UserSession)
│
├── tests/
│   ├── test_codec.cpp, test_quantize.cpp, test_snapshot_ring.cpp
│   ├── test_state_bag.cpp, test_rate_limiter.cpp
│   ├── test_jwt_service.cpp, test_shop_service_mock.cpp
│   └── test_api_integration.cpp
│
└── docs/PROTOCOL_REFERENCE.md

################################################################################
#   ЧАСТЬ III. ХРАНЕНИЕ ДАННЫХ
################################################################################

3.1 ENTITY REGISTRY (SERVER MASTER STATE)
struct NetEntity {
    EntityNetId netId; EntityType type; uint32_t modelHash;
    Vec3 position; Quat rotation; Vec3 velocity; float heading;
    uint32_t ownerClientId; AuthorityMode authority; uint32_t lastOwnerUpdateTick;
    uint32_t dimension, bucketId; float distanceToClosestPlayer;
    uint32_t createdAtTick; bool isOrphaned, isPersistent;
};
class EntityRegistry {
    unordered_map<uint64_t, NetEntity> m_entities;
    atomic<uint64_t> m_nextId{100000}; atomic<uint32_t> m_generation{1};
    EntityNetId CreateEntity(...); void DestroyEntity(...);
    NetEntity* Find(uint64_t id);
    void SetState(entityId, StateKey, StateValue);
    vector<StateBagDelta> GetPendingDeltas(entityId);
    void MarkOrphan(id); void ResolveOrphans();
};

3.2 STATE BAGS
enum class StateKey : uint16_t {
    POSITION, ROTATION, VELOCITY, HEADING,
    HEALTH, ARMOR, MOVE_SPEED, WEAPON_HASH, IS_AIMING,
    IS_RAGDOLL, IN_COVER, ANIMATION_STATE, CLOTHES_HASH,
    ENGINE_ON, STEERING_ANGLE, THROTTLE, BRAKE,
    DOOR_LOCK, LIVERY, COLORS_PRIMARY, COLORS_SECONDARY,
    MODS_BITMAP, ENGINE_HEALTH, BODY_DAMAGE,
    OWNER_ID, BUCKET_ID, DIMENSION, NAME_TAG, BLIP_DATA,
};
using StateValue = variant<int32_t, float, Vec3, Quat, array<uint8_t,32>, bool>;
struct StateBagDelta { uint64_t entityId; StateKey key; StateValue newValue; uint32_t serverTick; };

3.3 CLIENT ENTITY MAP
struct LocalEntity {
    EntityNetId netId; int localHandle; EntityType type;
    unordered_map<StateKey, StateValue> stateCache;
    uint32_t lastSnapshotTick; float interpolationError;
    enum State { SPAWNING, MODEL_LOADING, ACTIVE, DESTROYING, BROKEN } state;
};

3.4 INTERPOLATION BUFFER
Ring[64] SnapshotSample. interpDelay 120ms adaptive.

3.5 DATABASE SCHEMA
users: id, username, email, password_hash, role, banned_at, ban_reason
characters: id, user_id(FK), name, model_hash, pos(xyz), heading, health, armor, cash, bank
shop_items: id, sku(UQ), name, description, category, price_cash/bank/premium, model_hash, metadata(JSONB), is_active, sort_order
transactions: id, character_id(FK), item_id(FK), type, amount_paid, currency_type, status, metadata(JSONB), created_at
inventory_items: id, character_id(FK), item_id(FK), quantity, metadata(JSONB), acquired_at

Seed: veh_adder(1M bank), veh_zentorno(750K), wpn_carbinerifle(15K cash), cloth_mask_black(500 cash), currency_10k(10K bank)

3.6 CONFIGS
server/default_config.json: network, sync, ownership, interest, rateLimits, buckets, bridge
web/web_config.json: http, db, jwt, bridge

################################################################################
#   ЧАСТЬ IV. ПОШАГОВЫЙ ПЛАН
################################################################################

ФАЗА 0: ФУНДАМЕНТ (недели 1-2)
  0.1 CMake+vcpkg, GNS echo → Z0 PASSED
  0.2 shared/protocol.h, math_types.h, entity_types.h
  0.3 quantize.h + test → ZT10 ≤1mm
  0.4 codec.h/cpp + test → ZT1 identity
  0.5 snapshot_ring.h + test → ZT4 zero baseline
  0.6 state_bag.h + test

ФАЗА 1: СЕРВЕРНОЕ ЯДРО (недели 3-5)
  1.1 gns_server.cpp
  1.2 ticket_validator.cpp
  1.3 entity_registry.cpp + StateBags
  1.4 spawn_request.cpp → OS4+T1
  1.5 snapshot_builder.cpp + distance-freq → OS3+ZT3
  1.6 state_bag_sync.cpp → OS2
  1.7 ownership_manager.cpp → OS5+BT3
  1.8 rate_limiter.h
  1.9 main.cpp tick loop 30Hz+20Hz

ФАЗА 2: КЛИЕНТСКИЙ ASI (недели 5-8)
  2.1 dllmain.cpp+SHV → loads in b3889
  2.2 gns_client.cpp + lock-free queues
  2.3 population_suppressor → CT13
  2.4 pause_controller → CT11
  2.5 death_interceptor + script_killer → CT14
  2.6 entity_map + spawn_queue + model_loader
  2.7 cleanup.cpp
  2.8 interpolation_buffer
  2.9 behavior_ped → BT1
  2.10 behavior_vehicle → BT5
  2.11 local_prediction
  2.12 debug_overlay

ФАЗА 3: ИНТЕГРАЦИЯ (недели 8-10)
  3.1 Full stack → T1+T2+BT1+BT3
  3.2 interest_manager → OS6+OS7
  3.3 enter/exit vehicle → BT3+BT4+OS5
  3.4 shoot+damage → BT6
  3.5 reconnect+resync → ZT8
  3.6 load test 50 bots → OS3+N3

ФАЗА 3.5: WEB & DB ЗАДЕЛ (недели 10-14)
  3.5.1 Drogon setup → GET /health 200
  3.5.2 shared/web_types.h
  3.5.3 DB migrations 001-006 + seed
  3.5.4 IShopService+Mock+controller → GET /api/shop/items
  3.5.5 JWT auth+middleware → POST /api/auth/login
  3.5.6 Bridge protocol+game_bridge → game works WITHOUT web
  3.5.7 Next.js scaffold: landing, login, shop(mock)
  3.5.8 Admin panel scaffold(mock)
  3.5.9 Integration test: login→browse→purchase(mock)

ФАЗА 4: ЛАУНЧЕР (недели 10-12)
  4.1-4.5 Avalonia UI, Auth, GameLauncher(coop-free check), PipeServer, Updater

ФАЗА 5: POLISH (недели 12+)
  5.1-5.5 Prometheus, replay, LZ4, net event hooks, docs

ФАЗА 6: REAL WEB (после стабилизации ядра)
  6.1 ShopServiceDb (swap 1 строка в DI)
  6.2 PlayerServiceDb
  6.3 AdminServiceDb + bridge
  6.4 Frontend real API + WS + payments
  6.5 Production PostgreSQL + Docker Compose
  6.6 CI/CD

################################################################################
#   ЧАСТЬ V. BRIDGE: GAME ↔ WEB
################################################################################

Named pipe / Unix socket. Length-prefixed binary. Shared bridge_protocol.h.

WEB→GAME: CMD_ADD_CURRENCY, CMD_NOTIFY_PURCHASE, CMD_BAN_PLAYER, CMD_KICK_PLAYER, CMD_GET_ONLINE
GAME→WEB: CMD_PLAYER_JOINED, CMD_PLAYER_LEFT, CMD_EARNED_MONEY, CMD_REPORT_CHEAT

ГАРАНТИЯ: game server НИКОГДА не падает без веба. Bridge optional, fallback mock.

################################################################################
#   ЧАСТЬ VI. ONESYNC → НАША РЕАЛИЗАЦИЯ
################################################################################

OneSync                          Наша эмуляция
Server-side entity state         EntityRegistry = master state
CreateVehicleServerSetter        Server→EntityCreate→client CREATE_*(false,false)
Routing buckets                  dimension+bucketId; per-bucket lockdown
Scope events                     Interest+hysteresis→server enter/leave
Distance-based sync freq         Per-entity priority в SnapshotBuilder
State bags                       StateBag map; reliable StateBagDelta
sv_stateBagStrictMode            Client только RPC→server→broadcast
forceMigration+timeout           OwnershipManager 10s→SERVER_OWNED+freeze
Entity lockdown                  Block client spawn without approval
GetEntityCoords on server        EntityRegistry::GetPosition(master state)

################################################################################
#   ЧАСТЬ VII. ПРАВИЛА ДЛЯ ИИ-АГЕНТА
################################################################################

7.1 ПРИОРИТЕТ: этот файл > всё остальное.

7.2 ЗАПРЕТЫ
  [BAN-1] TCP для геймплея           [BAN-6] Нативы GTA из net thread
  [BAN-2] Client CREATE_* без EntityCreate  [BAN-7] Библиотеки кроме Части I
  [BAN-3] Client меняет state bags   [BAN-8] GTA Online session
  [BAN-4] GTA handle как network ID  [BAN-9] EntityId reuse без generation++
  [BAN-5] Блокировка game thread

7.3 КОД: ≤500 строк/файл, Doxygen, zero alloc hot path, wraparound-safe,
    lock-free cross-thread, no exceptions in hot path.

7.4 ПОРЯДОК: фазы 0→6 строго. Тесты ДО кода. Commit [Phase.Step].
    Неясность→спрашивать. Отклонения→DEVIATION в README.

7.5 WEB-ПРАВИЛА
  [W1] Все сервисы через интерфейсы. DI swap=1 строка.
  [W2] Game server НЕ зависит от web. Bridge optional.
  [W3] shared/web_types.h=single truth. TS зеркальны.
  [W4] Миграции forward only.
  [W5] Моки с реалистичными данными.
  [W6] JWT из env, NEVER hardcoded.
  [W7] OpenAPI на всех endpoints.
  [W8] Frontend: только REST/WS.
  [W9] Bridge versioned, backward compatible.
  [W10] Tests: unit→integration→e2e.

7.6 DEFINITION OF DONE
  Исходный баг: T1,T2,T4,T7 + CT11,CT13,CT14 + BT1,BT3,BT5 + OS1,OS2,OS4,OS5
  + вручную: спавн, вождение чужой машины, анимации, пауза не стопит мир.
  Web задел: /health 200, /api/shop/items mock, JWT, game works without web,
  Next.js shop renders, admin loads. НИ ОДИН файл Фаз 0-3 не изменён.

################################################################################
КОНЕЦ ДОКУМЕНТА
################################################################################