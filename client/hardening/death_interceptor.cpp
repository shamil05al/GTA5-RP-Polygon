#include "death_interceptor.h"

#include "natives.h"

namespace polygon {
namespace {

bool g_initialized = false;

}  // namespace

void DeathInterceptor::Initialize() const {
    if (g_initialized) return;
    g_initialized = true;

    // Одиночный скрипт смерти: гасим его, иначе он уводит игрока
    // в больницу и запускает загрузку сохранения.
    MISC::TERMINATE_ALL_SCRIPTS_WITH_THIS_NAME("respawn_controller");
    MISC::TERMINATE_ALL_SCRIPTS_WITH_THIS_NAME("death_arrest");
    MISC::TERMINATE_ALL_SCRIPTS_WITH_THIS_NAME("player_death");
}

void DeathInterceptor::Tick() const {
    if (!g_initialized) return;

    // Не даём экрану затемниться после смерти: игрок остаётся в мире
    // до команды сервера.
    MISC::SET_FADE_OUT_AFTER_DEATH(false);

    const Ped player = PLAYER::PLAYER_PED_ID();
    if (player == 0 || ENTITY::DOES_ENTITY_EXIST(player) == FALSE) return;

    // ВАЖНО: здоровье НЕ поднимаем. Если держать педа на 1 HP, смерть
    // никогда не завершается, и игра висит на загрузке. Пусть умрёт —
    // сервер пришлёт респавн, а NETWORK_RESURRECT_LOCAL_PLAYER поднимет.
}

}  // namespace polygon
