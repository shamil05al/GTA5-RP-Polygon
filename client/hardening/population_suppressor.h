#pragma once
//
// Подавление сюжетной популяции (ТЗ §2.3 population_suppressor).
// Без этого на улицах появляются чужие педы и машины, которых нет на сервере.
//
namespace polygon {

class PopulationSuppressor {
public:
    /// Вызывать каждый кадр скрипта.
    void Tick() const;
};

}  // namespace polygon
