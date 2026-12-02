#include "pause_controller.h"

#include "natives.h"

namespace polygon {

void PauseController::Tick() const {
    // INPUT_FRONTEND_PAUSE_ALTERNATE / INPUT_FRONTEND_PAUSE
    PAD::DISABLE_CONTROL_ACTION(0, 199, true);
    PAD::DISABLE_CONTROL_ACTION(0, 200, true);

    MISC::SET_GAME_PAUSED(false);
}

}  // namespace polygon
