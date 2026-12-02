#pragma once
//
// Интерфейс проверки тикета (ответ на вопрос 1, версия 2.0).
//
// Правило: ConnectionManager НЕ содержит логики валидации. Он получает
// ITicketValidator через DI и вызывает Validate(). Переход на настоящие
// HMAC-тикеты в фазе 3.5 = замена реализации, а не правка ядра.
//
#include <cstdint>
#include <memory>
#include <string>

namespace gmp {

/// Результат проверки.
struct TicketValidationResult {
    bool valid = false;
    uint32_t clientId = 0;
    std::string displayName;
    std::string error;
};

class ITicketValidator {
public:
    virtual ~ITicketValidator() = default;

    /// Проверяет тикет. Не бросает исключений: ошибка — это valid == false.
    virtual TicketValidationResult Validate(const std::string& ticket) = 0;
};

using TicketValidatorPtr = std::shared_ptr<ITicketValidator>;

}  // namespace gmp
