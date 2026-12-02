#pragma once
//
// Блокировка паузы (ТЗ §2.4 pause_controller).
// В сюжетном режиме пауза останавливает и мир, и синхронизацию,
// поэтому меню паузы не даём открыться.
//
namespace polygon {

class PauseController {
public:
    /// Вызывать каждый кадр скрипта.
    void Tick() const;
};

}  // namespace polygon
