#pragma once
//
// Dev-валидатор тикетов (фазы 1–3, до появления веб-бэкенда).
//
// Принимает любой непустой тикет. clientId считается из имени стабильным
// хешем — этого достаточно для тестов транспорта и репликации.
//
// В фазе 3.5 заменяется на HmacTicketValidator (HMAC-SHA256 + expiry)
// одной строкой в DI.
//
#include <string>

#include "i_ticket_validator.h"

namespace gmp {

class DevTicketValidator : public ITicketValidator {
public:
    TicketValidationResult Validate(const std::string& ticket) override {
        TicketValidationResult result;

        if (ticket.empty()) {
            result.error = "тикет отсутствует";
            return result;
        }

        result.displayName = ticket;
        result.clientId = HashName(ticket);
        result.valid = result.clientId != 0;

        if (!result.valid) result.error = "не удалось получить clientId";

        return result;
    }

    /// Стабильный id по имени (FNV-1a): одинаков на всех машинах.
    static uint32_t HashName(const std::string& name) {
        uint32_t hash = 2166136261u;

        for (const char character : name) {
            hash ^= static_cast<uint8_t>(character);
            hash *= 16777619u;
        }

        return hash == 0 ? 1 : hash;
    }
};

}  // namespace gmp
