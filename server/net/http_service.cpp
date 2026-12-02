#include "http_service.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace gmp {

namespace {

#ifdef _WIN32
using SocketType = SOCKET;
constexpr SocketType kInvalidSocket = INVALID_SOCKET;

void CloseSocket(SocketType socket) { closesocket(socket); }
#else
using SocketType = int;
constexpr SocketType kInvalidSocket = -1;

void CloseSocket(SocketType socket) { close(socket); }
#endif

std::string ReadRequestPath(SocketType socket) {
    char buffer[4096] = {0};
    const int received = recv(socket, buffer, sizeof(buffer) - 1, 0);
    if (received <= 0) return {};

    std::istringstream stream(std::string(buffer, received));
    std::string method;
    std::string path;
    stream >> method >> path;

    // отрезаем query
    const auto question = path.find('?');
    if (question != std::string::npos) path = path.substr(0, question);

    return path;
}

void SendAll(SocketType socket, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        const int chunk = send(socket, data.data() + sent, static_cast<int>(data.size() - sent), 0);
        if (chunk <= 0) return;
        sent += static_cast<size_t>(chunk);
    }
}

void SendText(SocketType socket, int code, const std::string& body, const char* contentType) {
    std::ostringstream response;
    response << "HTTP/1.1 " << code << " OK\r\n"
             << "Content-Type: " << contentType << "\r\n"
             << "Content-Length: " << body.size() << "\r\n"
             << "Connection: close\r\n\r\n"
             << body;

    SendAll(socket, response.str());
}

}  // namespace

HttpService::~HttpService() { Stop(); }

bool HttpService::Start(uint16_t port, std::string rootDir) {
    if (running_) return true;

#ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) return false;
#endif

    port_ = port;
    rootDir_ = std::move(rootDir);
    running_ = true;
    thread_ = std::thread(&HttpService::Run, this);

    return true;
}

void HttpService::Stop() {
    if (!running_) return;

    running_ = false;
    if (thread_.joinable()) thread_.join();

#ifdef _WIN32
    WSACleanup();
#endif
}

void HttpService::SetVersions(std::string launcher, std::string client) {
    launcherVersion_ = std::move(launcher);
    clientVersion_ = std::move(client);
}

void HttpService::SetStatusProvider(std::function<std::string()> provider) {
    statusProvider_ = std::move(provider);
}

std::string HttpService::BuildVersionJson() const {
    std::ostringstream json;
    json << "{\"launcher\":\"" << launcherVersion_ << "\","
         << "\"client\":\"" << clientVersion_ << "\"}";
    return json.str();
}

void HttpService::Run() {
    const SocketType listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == kInvalidSocket) return;

    int reuse = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port_);

    if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        CloseSocket(listener);
        return;
    }

    if (listen(listener, 16) != 0) {
        CloseSocket(listener);
        return;
    }

    while (running_) {
        const SocketType client = accept(listener, nullptr, nullptr);
        if (client == kInvalidSocket) continue;

        Handle(client);
        CloseSocket(client);
    }

    CloseSocket(listener);
}

void HttpService::Handle(int socket) {
    const std::string path = ReadRequestPath(static_cast<SocketType>(socket));
    if (path.empty()) return;

    if (path == "/api/version") {
        SendText(static_cast<SocketType>(socket), 200, BuildVersionJson(), "application/json");
        return;
    }

    if (path == "/api/status") {
        const std::string body = statusProvider_ ? statusProvider_() : "{}";
        SendText(static_cast<SocketType>(socket), 200, body, "application/json");
        return;
    }

    constexpr const char* kFilePrefix = "/files/";
    if (path.rfind(kFilePrefix, 0) == 0) {
        const std::string relative = path.substr(std::strlen(kFilePrefix));
        if (!ServeFile(socket, relative)) {
            SendText(static_cast<SocketType>(socket), 404, "not found", "text/plain");
        }
        return;
    }

    SendText(static_cast<SocketType>(socket), 404, "not found", "text/plain");
}

bool HttpService::ServeFile(int socket, const std::string& relativePath) const {
    // защита от выхода за пределы каталога
    if (relativePath.find("..") != std::string::npos) return false;

    const std::string fullPath = rootDir_ + "/" + relativePath;

    std::ifstream file(fullPath, std::ios::binary);
    if (!file.is_open()) return false;

    std::ostringstream content;
    content << file.rdbuf();
    const std::string bytes = content.str();

    std::ostringstream header;
    header << "HTTP/1.1 200 OK\r\n"
           << "Content-Type: application/octet-stream\r\n"
           << "Content-Length: " << bytes.size() << "\r\n"
           << "Connection: close\r\n\r\n";

    SendAll(static_cast<SocketType>(socket), header.str());
    SendAll(static_cast<SocketType>(socket), bytes);

    return true;
}

}  // namespace gmp
