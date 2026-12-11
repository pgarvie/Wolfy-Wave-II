// =============================================================================
//  PLEXIS Labs — Wolfy Wave
//  WavetableLibrary.h : tables d'usine, construites à la demande hors du fil audio, puis conservées
//  (immuables, jamais libérées : un pointeur obtenu reste valable pour toute la durée du processus).
//  Sûr entre fils (verrou à la construction seulement).
// =============================================================================
#pragma once
#include "FactoryTables.h"
#include <mutex>

namespace plexis
{
class WavetableLibrary
{
public:
    static WavetableLibrary& instance() { static WavetableLibrary lib; return lib; }

    // Table d'usine i (0..29), construite au premier appel (~40 ms)
    const WaveTable* factory (int i)
    {
        i = std::clamp (i, 0, kNumFactoryTables - 1);
        std::lock_guard<std::mutex> g (m);
        auto& slot = tables[(size_t) i];
        if (! slot) slot = buildWaveTable (factoryTableName (i), generateFactoryFrames (i));
        return slot.get();
    }

private:
    std::mutex m;
    std::shared_ptr<const WaveTable> tables[kNumFactoryTables];
};
} // namespace plexis
