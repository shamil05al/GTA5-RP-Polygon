#pragma once
//
// Аккаунты (ТЗ §3.5 users + §5 bridge): регистрация, вход, токены.
//
// Пароли не хранятся в открытом виде: PBKDF2-HMAC-SHA256, соль на пользователя,
// 120 000 итераций. Токен — случайные 32 байта, живёт в памяти сервера.
//
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

struct sqlite3;

namespace gmp {

/// Правила логина и пароля (проверяются и на сервере, и в лаунчере).
struct AuthRules {
    static constexpr size_t kLoginMin = 3;
    static constexpr size_t kLoginMax = 20;
    static constexpr size_t kPasswordMin = 8;
    static constexpr size_t kPasswordMax = 64;

    /// Логин: буквы, цифры, подчёркивание; начинается с буквы.
    static bool ValidLogin(const std::string& login, std::string& error);

    /// Пароль: не короче 8, есть буква и цифра, без пробелов.
    static bool ValidPassword(const std::string& password, std::string& error);
};

/// Аккаунт в базе.
struct UserRecord {
    uint64_t id = 0;
    std::string login;
    std::string salt;   ///< hex
    std::string hash;   ///< hex
    uint32_t characterId = 0;
};

class AuthService {
public:
    AuthService() = default;

    /// Подключает базу. Без базы работает только dev-вход.
    bool AttachDatabase(const std::string& path);

    /// Регистрация. Возвращает токен или пустую строку и текст ошибки.
    std::string Register(const std::string& login, const std::string& password,
                         std::string& error);

    /// Вход. Возвращает токен или пустую строку и текст ошибки.
    std::string Login(const std::string& login, const std::string& password,
                      std::string& error);

    /// Проверка токена: true + login, если токен живой.
    bool ValidateToken(const std::string& token, std::string& login) const;

    /// Выход: токен перестаёт действовать.
    void Logout(const std::string& token);

    bool HasDatabase() const { return db_ != nullptr; }

private:
    bool OpenDatabase(const std::string& path);
    bool EnsureSchema();

    bool FindUser(const std::string& login, UserRecord& out) const;
    bool InsertUser(const std::string& login, const std::string& salt, const std::string& hash);

    static std::string RandomHex(size_t bytes);
    static std::string HashPassword(const std::string& password, const std::string& salt);

    sqlite3* db_ = nullptr;

    mutable std::mutex mutex_;
    std::unordered_map<std::string, std::string> tokens_;   ///< token → login
};

}  // namespace gmp
