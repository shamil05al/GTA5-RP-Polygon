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

# ------------------------------------------------------------------- tests
option(BUILD_TESTS "Build unit tests" ON)

if (BUILD_TESTS)
    enable_testing()

    # Catch2 через vcpkg; если пакета нет — тесты просто не собираются
    find_package(Catch2 3 QUIET)

    if (Catch2_FOUND)
        set(TEST_SOURCES
            tests/test_quantize.cpp
            tests/test_codec.cpp
            tests/test_snapshot_ring.cpp
            tests/test_state_bag.cpp
        )

        add_executable(tests ${TEST_SOURCES})
        target_link_libraries(tests PRIVATE shared Catch2::Catch2WithMain)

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
        message(WARNING "GameNetworkingSockets не найден — сервер не собрать")
    else()
        add_executable(game_server
            server/main.cpp
        )
        target_link_libraries(game_server PRIVATE shared GameNetworkingSockets::GameNetworkingSockets)
    endif()
endif()

# --------------------------------------------------------- client (Фаза 2)
option(BUILD_CLIENT "Build client ASI" OFF)

if (BUILD_CLIENT)
    add_library(polygon_client SHARED
        client/dllmain.cpp
    )
    target_link_libraries(polygon_client PRIVATE shared)
endif()
