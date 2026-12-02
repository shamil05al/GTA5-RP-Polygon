#include "pause_controller.h"

#include <cstdint>
#include <cstring>

#include "natives.h"

namespace polygon {
namespace {

// В этой версии natives.h GET_HASH_KEY закомментирован,
// поэтому считаем joaat сами — тот же алгоритм, что в игре.
std::uint32_t Joaat(const char* text) {
    std::uint32_t hash = 0;

    for (const unsigned char* c = reinterpret_cast<const unsigned char*>(text); *c != 0; ++c) {
        hash += *c;
        hash += hash << 10;
        hash ^= hash >> 6;
    }

    hash += hash << 3;
    hash ^= hash >> 11;
    hash += hash << 15;

    return hash;
}

}  // namespace

void PauseController::Tick() const {
    // 1. Блокируем кнопки паузы (P и ESC): игра не видит нажатие,
    //    поэтому не запускает остановку мира.
    PAD::DISABLE_CONTROL_ACTION(0, 199, true);
    PAD::DISABLE_CONTROL_ACTION(0, 200, true);

    // 2. ESC всё же нажали — открываем меню сами, но без паузы мира
    //    (togglePause = false). Мир продолжает жить, сервер получает пакеты.
    if (PAD::IS_DISABLED_CONTROL_JUST_PRESSED(0, 200)) {
        HUD::ACTIVATE_FRONTEND_MENU(static_cast<Hash>(Joaat("FE_MENU_VERSION_SP_PAUSE")), false, 0);
    }

    // 3. Страховка: если пауза включилась (например, другим модом) — гасим
    if (HUD::IS_PAUSE_MENU_ACTIVE()) {
        HUD::SET_PAUSE_MENU_ACTIVE(false);
    }

    // 4. Страховка от замедления времени (weapon / radio wheel)
    MISC::SET_TIME_SCALE(1.0f);
    MISC::SET_GAME_PAUSED(false);
}

}  // namespace polygon
