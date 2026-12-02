#pragma once
//
// Проверка тикета по аккаунту (ТЗ §3.5 users + §5 bridge).
// Тикет = токен, выданный AuthService при входе через лаунчер.
// Если токен пуст и включён dev-режим — пускаем по имени (для ботов и тестов).
//
#include <memory>
#include <string>

#include "auth_service.h"
#include "i_ticket_validator.h"

namespace gmp {

class AccountTicketValidator : public ITicketValidator {
public:
    AccountTicketValidator(std::shared_ptr<AuthService> auth, bool allowDevMode)
        : auth_(std::move(auth)), allowDevMode_(allowDevMode) {}

    TicketValidationResult Validate(const std::string& ticket) override;

private:
    std::shared_ptr<AuthService> auth_;
    bool allowDevMode_ = true;
};

}  // namespace gmp
