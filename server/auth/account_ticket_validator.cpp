#include "account_ticket_validator.h"

namespace gmp {

TicketValidationResult AccountTicketValidator::Validate(const std::string& ticket) {
    TicketValidationResult result;

    // токен от лаунчера — основной путь
    if (auth_ != nullptr && !ticket.empty()) {
        std::string login;

        if (auth_->ValidateToken(ticket, login)) {
            result.valid = true;
            result.displayName = login;
            result.clientId = static_cast<uint32_t>(std::hash<std::string>{}(login) & 0x7FFFFFFF);
            return result;
        }

        if (!allowDevMode_) {
            result.error = "тикет недействителен, войди в лаунчере";
            return result;
        }
    }

    // dev-режим: пускаем без аккаунта (боты, локальные тесты)
    if (!allowDevMode_) {
        result.error = "нужен вход через лаунчер";
        return result;
    }

    if (ticket.empty()) {
        result.error = "пустой тикет";
        return result;
    }

    result.valid = true;
    result.displayName = ticket;
    result.clientId = static_cast<uint32_t>(std::hash<std::string>{}(ticket) & 0x7FFFFFFF);
    return result;
}

}  // namespace gmp
