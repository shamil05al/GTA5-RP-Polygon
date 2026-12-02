#include <catch2/catch_test_macros.hpp>

#include "connection_manager.h"
#include "dev_ticket_validator.h"

using namespace gmp;

TEST_CASE("Подключение регистрируется до авторизации", "[sessions]") {
    auto validator = std::make_shared<DevTicketValidator>();
    ConnectionManager manager(validator);

    ClientSession* session = manager.AddConnection(42);
    REQUIRE(session != nullptr);
    REQUIRE(session->state == SessionState::Connecting);
    REQUIRE(manager.Count() == 1);
}

TEST_CASE("Авторизация по тикету выдаёт clientId", "[sessions]") {
    auto validator = std::make_shared<DevTicketValidator>();
    ConnectionManager manager(validator);

    manager.AddConnection(42);

    const auto outcome = manager.Authenticate(42, "Gamush");
    REQUIRE(outcome.ok);
    REQUIRE(outcome.clientId == DevTicketValidator::HashName("Gamush"));

    const ClientSession* session = manager.Find(42);
    REQUIRE(session != nullptr);
    REQUIRE(session->state == SessionState::Authenticated);
    REQUIRE(session->displayName == "Gamush");
}

TEST_CASE("Пустой тикет отклоняется", "[sessions]") {
    auto validator = std::make_shared<DevTicketValidator>();
    ConnectionManager manager(validator);

    manager.AddConnection(42);

    const auto outcome = manager.Authenticate(42, "");
    REQUIRE_FALSE(outcome.ok);
    REQUIRE_FALSE(outcome.reason.empty());
}

TEST_CASE("Повторный вход тем же clientId отклоняется", "[sessions]") {
    auto validator = std::make_shared<DevTicketValidator>();
    ConnectionManager manager(validator);

    manager.AddConnection(1);
    manager.AddConnection(2);

    REQUIRE(manager.Authenticate(1, "Gamush").ok);

    const auto second = manager.Authenticate(2, "Gamush");
    REQUIRE_FALSE(second.ok);
    REQUIRE(second.reason.find("уже подключён") != std::string::npos);
}

TEST_CASE("Лимит клиентов соблюдается", "[sessions]") {
    auto validator = std::make_shared<DevTicketValidator>();
    ConnectionManager manager(validator, /*maxClients*/ 2);

    REQUIRE(manager.AddConnection(1) != nullptr);
    REQUIRE(manager.AddConnection(2) != nullptr);
    REQUIRE(manager.AddConnection(3) == nullptr);
}

TEST_CASE("Позиция обновляется только после авторизации", "[sessions]") {
    auto validator = std::make_shared<DevTicketValidator>();
    ConnectionManager manager(validator);

    manager.AddConnection(42);

    REQUIRE_FALSE(manager.UpdatePosition(42, Vec3(1, 2, 3), Vec3(), 0.f, 1));

    manager.Authenticate(42, "Gamush");

    REQUIRE(manager.UpdatePosition(42, Vec3(1, 2, 3), Vec3(), 90.f, 5));

    const ClientSession* session = manager.Find(42);
    REQUIRE(session->position.x == 1.f);
    REQUIRE(session->heading == 90.f);
    REQUIRE(session->lastMessageTick == 5);
}

TEST_CASE("NaN-позиция не принимается", "[sessions]") {
    auto validator = std::make_shared<DevTicketValidator>();
    ConnectionManager manager(validator);

    manager.AddConnection(42);
    manager.Authenticate(42, "Gamush");

    const float nan = std::numeric_limits<float>::quiet_NaN();
    REQUIRE_FALSE(manager.UpdatePosition(42, Vec3(nan, 0, 0), Vec3(), 0.f, 1));
}

TEST_CASE("Отключение убирает сессию", "[sessions]") {
    auto validator = std::make_shared<DevTicketValidator>();
    ConnectionManager manager(validator);

    manager.AddConnection(42);
    manager.Remove(42);

    REQUIRE(manager.Count() == 0);
    REQUIRE(manager.Find(42) == nullptr);
}

TEST_CASE("Лимит частоты RPC срабатывает", "[sessions]") {
    auto validator = std::make_shared<DevTicketValidator>();
    ConnectionManager manager(validator);

    manager.AddConnection(42);
    manager.Authenticate(42, "Gamush");

    // ведро на 30 токенов: 30 проходят, 31-й нет
    int allowed = 0;
    for (int i = 0; i < 40; ++i) {
        if (manager.AllowRpc(42, 0.0)) ++allowed;
    }

    REQUIRE(allowed == 30);

    // после секунды пополнения снова можно
    REQUIRE(manager.AllowRpc(42, 1.0));
}
