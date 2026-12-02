#pragma once
//
// Проверка тикета при подключении (§1.2, auth спеки).
// Тикет выдаёт веб-бэкенд; сервер проверяет его и достаёт clientId.
//
#include <cstdint>
#include <string>

namespace gmp {

struct TicketInfo {
    bool valid = false;
    uint32_t clientId = 0;
    std::string displayName;
    std::string error;
};

class TicketValidator {
public:
    /// secret пустой -> dev-режим: принимаем любой непустой тикет.
    explicit TicketValidator(std::string secret, bool allowDevMode = true)
        : secret_(std::move(secret)), allowDevMode_(allowDevMode) {}

    TicketInfo Validate(const std::string& ticket, const std::string& displayName) const {
        TicketInfo info;
        info.displayName = displayName;

        if (ticket.empty()) {
            info.error = "тикет отсутствует";
            return info;
        }

        // dev-режим: веб-бэкенда ещё нет, разрешаем подключение
        if (secret_.empty() && allowDevMode_) {
            info.valid = true;
            info.clientId = HashName(displayName);
            return info;
        }

        // формат тикета: <clientId>:<hmac>. Проверка HMAC появится в фазе 3.5,
        // когда веб начнёт выдавать тикеты.
        const auto separator = ticket.find(':');
        if (separator == std::string::npos) {
            info.error = "неверный формат тикета";
            return info;
        }

        try {
            info.clientId = static_cast<uint32_t>(std::stoul(ticket.substr(0, separator)));
        } catch (const std::exception&) {
            info.error = "неверный clientId в тикете";
            return info;
        }

        info.valid = info.clientId != 0;
        if (!info.valid) info.error = "clientId равен нулю";

        return info;
    }

    /// Стабильный id по имени: чтобы можно было тестировать без веба.
    static uint32_t HashName(const std::string& name) {
        uint32_t hash = 2166136261u;   // FNV-1a
        for (const char character : name) {
            hash ^= static_cast<uint8_t>(character);
            hash *= 16777619u;
        }
        return hash == 0 ? 1 : hash;
    }

private:
    std::string secret_;
    bool allowDevMode_ = true;
};

}  // namespace gmp
