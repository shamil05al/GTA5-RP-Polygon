#pragma once
//
// Минимальный HTTP-сервер для лаунчера (§9: /api/version, раздача файлов).
// Не веб-фреймворк: один поток, блокирующие сокеты, простые GET-запросы.
// Нужен, чтобы лаунчер мог проверить версии и скачать обновление.
//
#include <atomic>
#include <functional>
#include <cstdint>
#include <string>
#include <thread>

namespace gmp {

class HttpService {
public:
    HttpService() = default;
    ~HttpService();

    HttpService(const HttpService&) = delete;
    HttpService& operator=(const HttpService&) = delete;

    /// Запускает сервер. rootDir — папка, из которой раздаются файлы.
    bool Start(uint16_t port, std::string rootDir);

    void Stop();

    /// Версия лаунчера и клиента, которые отдаются в /api/version.
    void SetVersions(std::string launcher, std::string client);

    /// Обработчик /api/* (кроме version/status): путь + тело → JSON-ответ.
    void SetApiHandler(std::function<std::string(const std::string& path,
                                               const std::string& body)> handler);

    /// Дополнительные данные для /api/status (онлайн и т.п.).
    void SetStatusProvider(std::function<std::string()> provider);

private:
    void Run();
    void Handle(int clientSocket);

    std::string BuildVersionJson() const;
    bool ServeFile(int clientSocket, const std::string& relativePath) const;

    std::atomic<bool> running_{false};
    std::thread thread_;
    uint16_t port_ = 0;
    std::string rootDir_;

    std::function<std::string()> statusProvider_;
    std::function<std::string(const std::string&, const std::string&)> apiHandler_;
    mutable std::string launcherVersion_ = "0.0.0";
    mutable std::string clientVersion_ = "0.0.0";
};

}  // namespace gmp
