#pragma once

namespace nffa::game {
    // Sera ships with vanilla hair (her FaceGen needs no other mod). When KS Hairdo's.esp is
    // loaded, her hair becomes KS Fontana Di Trevi each time her 3D loads. Soft dep only.
    void RegisterSeraHairSink();
    // After a save loads, for when her 3D was already up before the sink saw it.
    void ApplySeraHairNow();
}
