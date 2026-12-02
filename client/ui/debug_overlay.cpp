#include "debug_overlay.h"

#include <cstdio>

#include "natives.h"

namespace polygon {

void DebugOverlay::Draw(const OverlayData& data) const {
    if (!data.authenticated) return;

    char line[160];

    if (data.onlinePlayers < 0) {
        std::snprintf(line, sizeof(line), "Polygon RP  |  подключаюсь");
    } else {
        if (data.rttMs >= 0) {
            std::snprintf(line, sizeof(line),
                          "Polygon RP | онлайн %d | %02d:%02d | мир %u:%04X | %d мс",
                          data.onlinePlayers, data.worldHour < 0 ? 0 : data.worldHour,
                          data.worldMinute, data.worldEntities,
                          data.worldFingerprint & 0xFFFF, data.rttMs);
        } else {
            std::snprintf(line, sizeof(line),
                          "Polygon RP | онлайн %d | %02d:%02d | мир %u:%04X",
                          data.onlinePlayers, data.worldHour < 0 ? 0 : data.worldHour,
                          data.worldMinute, data.worldEntities, data.worldFingerprint & 0xFFFF);
        }
    }

    HUD::SET_TEXT_FONT(4);
    HUD::SET_TEXT_SCALE(0.0f, 0.32f);
    HUD::SET_TEXT_COLOUR(255, 255, 255, 215);
    HUD::SET_TEXT_RIGHT_JUSTIFY(TRUE);
    HUD::SET_TEXT_WRAP(0.0f, 0.985f);
    HUD::SET_TEXT_OUTLINE();
    HUD::BEGIN_TEXT_COMMAND_DISPLAY_TEXT("STRING");
    HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(line);
    HUD::END_TEXT_COMMAND_DISPLAY_TEXT(0.985f, 0.012f, 0);
}

}  // namespace polygon
