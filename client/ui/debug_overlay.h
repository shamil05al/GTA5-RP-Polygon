#pragma once
//
// Отладочный оверлей (ТЗ §2.12 debug_overlay): состояние нашего сервера.
// Рисует строку в правом верхнем углу: онлайн, время, подключение.
//
namespace polygon {

struct OverlayData {
    bool authenticated = false;
    int onlinePlayers = -1;   ///< -1 — ещё не знаем
    int worldHour = -1;       ///< -1 — время ещё не пришло
    int worldMinute = 0;
    unsigned int worldEntities = 0;
    unsigned int worldFingerprint = 0;
    int rttMs = -1;
};

class DebugOverlay {
public:
    void Draw(const OverlayData& data) const;
};

}  // namespace polygon
