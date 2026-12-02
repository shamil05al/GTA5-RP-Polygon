#include "pause_controller.h"

#include "natives.h"

namespace polygon {

void PauseController::Tick() const {
    // 1. Блокируем кнопки паузы (P и ESC). Игра не видит нажатия,
    //    поэтому её собственный сценарий остановки мира не запускается.
    PAD::DISABLE_CONTROL_ACTION(0, 199, true);
    PAD::DISABLE_CONTROL_ACTION(0, 200, true);
    PAD::DISABLE_CONTROL_ACTION(0, 30, true);   // INPUT_FRONTEND_PAUSE из лобби

    // 2. Если пауза всё же включилась (другим модом) — гасим её.
    //    ACTIVATE_FRONTEND_MENU намеренно не вызываем: в нашей сборке
    //    нативов он роняет игру при нажатии ESC.
    if (HUD::IS_PAUSE_MENU_ACTIVE()) {
        HUD::SET_PAUSE_MENU_ACTIVE(false);
    }

    // 3. Мир живёт в реальном времени.
    MISC::SET_TIME_SCALE(1.0f);
    MISC::SET_GAME_PAUSED(false);
}

}  // namespace polygon
