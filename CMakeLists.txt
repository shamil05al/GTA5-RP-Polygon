cmake_minimum_required(VERSION 3.20)

project(gta5_custom_mp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
    # /W4 — строгие предупреждения, /permissive- — соответствие стандарту
    add_compile_options(/W4 /permissive- /EHsc)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ------------------------------------------------------------------ shared
# Общий код: протокол, типы, квантование, кодек, снапшоты, state bags.
# Используется сервером, клиентом и тестами — единственный источник истины.
add_library(shared STATIC
    shared/codec.cpp
)
target_include_directories(shared PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/shared)

# ------------------------------------------------------------- server_core
# Ядро сервера без сетевых зависимостей: реестр, владение, видимость, снапшоты.
# Собирается и тестируется независимо от GameNetworkingSockets.
add_library(server_core STATIC
    server/world/entity_registry.cpp
    server/world/ownership_manager.cpp
    server/world/interest_manager.cpp
    server/sync/snapshot_builder.cpp
    server/net/connection_manager.cpp
    server/auth/auth_service.cpp
    server/auth/account_ticket_validator.cpp
)

# Персистентность персонажей (ТЗ §3.5): SQLite для dev, интерфейс готов под Postgres.
find_package(unofficial-sqlite3 CONFIG QUIET)

if (unofficial-sqlite3_FOUND)
    target_sources(server_core PRIVATE server/persistence/sqlite_persistence_provider.cpp)
    target_link_libraries(server_core PUBLIC unofficial::sqlite3::sqlite3)
    message(STATUS "sqlite3 найден — персонажи сохраняются в файл БД")
else()
    message(STATUS "sqlite3 не найден — персонажи не сохраняются")
endif()

find_package(OpenSSL QUIET)

if (OPENSSL_FOUND)
    target_link_libraries(server_core PUBLIC OpenSSL::Crypto)
    message(STATUS "OpenSSL найден — пароли через PBKDF2")
else()
    message(STATUS "OpenSSL не найден — аккаунты не соберутся")
endif()

target_link_libraries(server_core PUBLIC shared)
target_include_directories(server_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/server
    ${CMAKE_CURRENT_SOURCE_DIR}/server/world
    ${CMAKE_CURRENT_SOURCE_DIR}/server/sync
    ${CMAKE_CURRENT_SOURCE_DIR}/server/config
    ${CMAKE_CURRENT_SOURCE_DIR}/server/net
    ${CMAKE_CURRENT_SOURCE_DIR}/server/auth
    ${CMAKE_CURRENT_SOURCE_DIR}/server/persistence
)

# --- конфиг требует nlohmann/json; без пакета просто не собираем этот файл
find_package(nlohmann_json CONFIG QUIET)

if (nlohmann_json_FOUND)
    target_sources(server_core PRIVATE server/config/server_config.cpp)
    target_link_libraries(server_core PUBLIC nlohmann_json::nlohmann_json)
    message(STATUS "nlohmann/json найден — конфиг сервера включён")
else()
    message(STATUS "nlohmann/json не найден — server_config.cpp пропущен")
endif()

# ------------------------------------------------------------------- tests
option(BUILD_TESTS "Build unit tests" ON)

if (BUILD_TESTS)
    enable_testing()

    find_package(Catch2 3 QUIET)

    if (Catch2_FOUND)
        add_executable(tests
            tests/test_quantize.cpp
            tests/test_codec.cpp
            tests/test_snapshot_ring.cpp
            tests/test_state_bag.cpp
            tests/test_entity_registry.cpp
            tests/test_interest.cpp
            tests/test_ownership.cpp
            tests/test_connection_manager.cpp
        )

        target_link_libraries(tests PRIVATE shared server_core Catch2::Catch2WithMain)

        add_test(NAME unit COMMAND tests)
    else()
        message(STATUS "Catch2 не найден — тесты пропущены (vcpkg install catch2)")
    endif()
endif()

# --------------------------------------------------------- server (Фаза 1)
option(BUILD_SERVER "Build game server" OFF)

if (BUILD_SERVER)
    find_package(GameNetworkingSockets CONFIG QUIET)

    if (NOT GameNetworkingSockets_FOUND)
        message(WARNING "GameNetworkingSockets не найден — сетевой сервер не собрать")
    else()
        add_executable(game_server
            server/main.cpp
            server/net/gns_server.cpp
            server/net/http_service.cpp
        )
        target_link_libraries(game_server PRIVATE server_core GameNetworkingSockets::GameNetworkingSockets)

        # головной тест-клиент: проверка синхронизации без GTA
        add_executable(bot tools/bot/main.cpp)
        target_link_libraries(bot PRIVATE shared GameNetworkingSockets::GameNetworkingSockets)
    endif()
endif()

# --------------------------------------------------------- client (Фаза 2)
option(BUILD_CLIENT "Build client ASI" OFF)

if (BUILD_CLIENT)
    # ASI-плагин: DLL с расширением .asi в папке игры
    add_library(polygon_client SHARED
        client/dllmain.cpp
        client/shv_bridge.cpp
        client/net/gns_client.cpp
        client/world/entity_map.cpp
        client/world/spawn_queue.cpp
        client/hardening/pause_controller.cpp
    client/hardening/death_interceptor.cpp
        client/hardening/population_suppressor.cpp
        client/ui/debug_overlay.cpp
    )

    target_include_directories(polygon_client PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client
        ${CMAKE_CURRENT_SOURCE_DIR}/client/net
        ${CMAKE_CURRENT_SOURCE_DIR}/client/world
        ${CMAKE_CURRENT_SOURCE_DIR}/client/hardening
        ${CMAKE_CURRENT_SOURCE_DIR}/client/ui
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/shv/inc
    )

    target_link_libraries(polygon_client PRIVATE shared GameNetworkingSockets::GameNetworkingSockets)
    target_compile_definitions(polygon_client PRIVATE _CRT_SECURE_NO_WARNINGS)

    set_target_properties(polygon_client PROPERTIES SUFFIX ".asi")
endif()
