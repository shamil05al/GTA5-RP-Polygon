#include "auth_service.h"

#include <cctype>
#include <cstring>
#include <vector>

#include <openssl/evp.h>
#include <openssl/rand.h>
#include <sqlite3.h>

#include "logging.h"

namespace gmp {

namespace {

constexpr int kIterations = 120000;
constexpr size_t kSaltBytes = 16;
constexpr size_t kTokenBytes = 32;

std::string ToHex(const unsigned char* data, size_t size) {
    static const char* digits = "0123456789abcdef";

    std::string result;
    result.reserve(size * 2);

    for (size_t i = 0; i < size; ++i) {
        result.push_back(digits[data[i] >> 4]);
        result.push_back(digits[data[i] & 0x0F]);
    }

    return result;
}

std::string Pbkdf2(const std::string& password, const std::string& saltHex) {
    std::vector<unsigned char> salt(saltHex.size() / 2);

    for (size_t i = 0; i < salt.size(); ++i) {
        salt[i] = static_cast<unsigned char>(std::stoi(saltHex.substr(i * 2, 2), nullptr, 16));
    }

    unsigned char derived[32] = {0};

    if (PKCS5_PBKDF2_HMAC(password.c_str(), static_cast<int>(password.size()),
                          salt.data(), static_cast<int>(salt.size()),
                          kIterations, EVP_sha256(), sizeof(derived), derived) != 1) {
        return {};
    }

    return ToHex(derived, sizeof(derived));
}

}  // namespace

// ---------------------------------------------------------------- правила

bool AuthRules::ValidLogin(const std::string& login, std::string& error) {
    if (login.size() < kLoginMin || login.size() > kLoginMax) {
        error = "логин: от 3 до 20 символов";
        return false;
    }

    if (!std::isalpha(static_cast<unsigned char>(login[0]))) {
        error = "логин: должен начинаться с буквы";
        return false;
    }

    for (const char character : login) {
        const bool allowed = std::isalnum(static_cast<unsigned char>(character)) || character == '_';
        if (!allowed) {
            error = "логин: только буквы, цифры и подчёркивание";
            return false;
        }
    }

    return true;
}

bool AuthRules::ValidPassword(const std::string& password, std::string& error) {
    if (password.size() < kPasswordMin) {
        error = "пароль: минимум 8 символов";
        return false;
    }

    if (password.size() > kPasswordMax) {
        error = "пароль: максимум 64 символа";
        return false;
    }

    bool hasLetter = false;
    bool hasDigit = false;

    for (const char character : password) {
        if (std::isspace(static_cast<unsigned char>(character))) {
            error = "пароль: без пробелов";
            return false;
        }

        if (std::isalpha(static_cast<unsigned char>(character))) hasLetter = true;
        if (std::isdigit(static_cast<unsigned char>(character))) hasDigit = true;
    }

    if (!hasLetter || !hasDigit) {
        error = "пароль: нужны буквы и цифры";
        return false;
    }

    return true;
}

// ------------------------------------------------------------------ база

bool AuthService::AttachDatabase(const std::string& path) {
    if (!OpenDatabase(path)) return false;
    return EnsureSchema();
}

bool AuthService::OpenDatabase(const std::string& path) {
    if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK) {
        Log("[auth] база не открыта: %s", db_ != nullptr ? sqlite3_errmsg(db_) : "?");

        if (db_ != nullptr) {
            sqlite3_close(db_);
            db_ = nullptr;
        }

        return false;
    }

    return true;
}

bool AuthService::EnsureSchema() {
    constexpr const char* kSql = R"SQL(
CREATE TABLE IF NOT EXISTS users (
    id            INTEGER PRIMARY KEY AUTOINCREMENT,
    login         TEXT NOT NULL UNIQUE,
    salt          TEXT NOT NULL,
    hash          TEXT NOT NULL,
    character_id  INTEGER NOT NULL DEFAULT 0,
    created_at    INTEGER NOT NULL DEFAULT 0
);
)SQL";

    char* error = nullptr;

    if (sqlite3_exec(db_, kSql, nullptr, nullptr, &error) != SQLITE_OK) {
        Log("[auth] схема users не создана: %s", error == nullptr ? "?" : error);
        if (error != nullptr) sqlite3_free(error);
        return false;
    }

    return true;
}

bool AuthService::FindUser(const std::string& login, UserRecord& out) const {
    if (db_ == nullptr) return false;

    constexpr const char* kSql =
        "SELECT id, login, salt, hash, character_id FROM users WHERE login = ?1";

    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, kSql, -1, &statement, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(statement, 1, login.c_str(), -1, SQLITE_TRANSIENT);

    bool found = false;

    if (sqlite3_step(statement) == SQLITE_ROW) {
        out.id = static_cast<uint64_t>(sqlite3_column_int64(statement, 0));
        out.login = reinterpret_cast<const char*>(sqlite3_column_text(statement, 1));
        out.salt = reinterpret_cast<const char*>(sqlite3_column_text(statement, 2));
        out.hash = reinterpret_cast<const char*>(sqlite3_column_text(statement, 3));
        out.characterId = static_cast<uint32_t>(sqlite3_column_int64(statement, 4));
        found = true;
    }

    sqlite3_finalize(statement);
    return found;
}

bool AuthService::InsertUser(const std::string& login, const std::string& salt,
                             const std::string& hash) {
    if (db_ == nullptr) return false;

    constexpr const char* kSql =
        "INSERT INTO users (login, salt, hash, created_at) VALUES (?1, ?2, ?3, strftime('%s','now'))";

    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, kSql, -1, &statement, nullptr) != SQLITE_OK) return false;

    sqlite3_bind_text(statement, 1, login.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, salt.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 3, hash.c_str(), -1, SQLITE_TRANSIENT);

    const bool ok = sqlite3_step(statement) == SQLITE_DONE;
    sqlite3_finalize(statement);

    return ok;
}

// ------------------------------------------------------------- аккаунты

std::string AuthService::RandomHex(size_t bytes) {
    std::vector<unsigned char> buffer(bytes);

    if (RAND_bytes(buffer.data(), static_cast<int>(bytes)) != 1) {
        return {};
    }

    return ToHex(buffer.data(), buffer.size());
}

std::string AuthService::HashPassword(const std::string& password, const std::string& salt) {
    return Pbkdf2(password, salt);
}

std::string AuthService::Register(const std::string& login, const std::string& password,
                                  std::string& error) {
    if (!HasDatabase()) {
        error = "база не подключена";
        return {};
    }

    if (!AuthRules::ValidLogin(login, error)) return {};
    if (!AuthRules::ValidPassword(password, error)) return {};

    UserRecord existing;
    if (FindUser(login, existing)) {
        error = "такой логин уже занят";
        return {};
    }

    const std::string salt = RandomHex(kSaltBytes);
    const std::string hash = HashPassword(password, salt);

    if (salt.empty() || hash.empty()) {
        error = "ошибка хеширования";
        return {};
    }

    if (!InsertUser(login, salt, hash)) {
        error = "не удалось создать аккаунт";
        return {};
    }

    Log("[auth] аккаунт создан: %s", login.c_str());

    std::string tokenError;
    return Login(login, password, tokenError);
}

std::string AuthService::Login(const std::string& login, const std::string& password,
                               std::string& error) {
    if (!HasDatabase()) {
        error = "база не подключена";
        return {};
    }

    UserRecord user;
    if (!FindUser(login, user)) {
        error = "неверный логин или пароль";
        return {};
    }

    const std::string hash = HashPassword(password, user.salt);

    if (hash.empty() || hash != user.hash) {
        error = "неверный логин или пароль";
        return {};
    }

    const std::string token = RandomHex(kTokenBytes);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        tokens_[token] = login;
    }

    Log("[auth] вход: %s", login.c_str());
    return token;
}

bool AuthService::ValidateToken(const std::string& token, std::string& login) const {
    std::lock_guard<std::mutex> lock(mutex_);

    const auto it = tokens_.find(token);
    if (it == tokens_.end()) return false;

    login = it->second;
    return true;
}

void AuthService::Logout(const std::string& token) {
    std::lock_guard<std::mutex> lock(mutex_);
    tokens_.erase(token);
}

}  // namespace gmp
