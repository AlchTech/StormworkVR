#include "recorder.hpp"
#define NOMINMAX
#include <windows.h>

bool Recorder::open() {
    if (file_ || refused_) return file_ != nullptr;
    const auto name = [&](int n) { return folder_ + L"boite-noire" + (n ? L"-" + std::to_wstring(n) : L"") + L".csv"; };
    DeleteFileW(name(KEPT - 1).c_str());
    for (int n = KEPT - 2; n >= 0; --n) MoveFileW(name(n).c_str(), name(n + 1).c_str());
    file_ = _wfsopen(name(0).c_str(), L"w", _SH_DENYWR);  // lisible pendant la partie
    if (!file_) { refused_ = true; return false; }
    std::fputs("ms;posture;auteur;mains;boutons(1 A,2 B,4 X,8 Y,16 stick gauche);menu;sg x;sg y;sd x;sd y;corps x;y;z;vitesse x;y;z;porteur x;y;z;yeux x;y;z;avance x;y;z;tete x;y;z;point x;y;z;cap;cap porteur;objet;traction x;y;z;vitesse gardee x;y;z;cap de la tete;cap du regard;vus(1 main gauche,2 droite,4 corps,8 tablette);repere\n", file_);
    return true;
}

void Recorder::add(const Sample& s) {
    if (s.when - last_ < EVERY || !open()) return;
    last_ = s.when;
    if (std::ftell(file_) > MOST) return;
    std::fprintf(file_, "%.0f;%d;%d;%d;%d;%d;%.2f;%.2f;%.2f;%.2f", s.when * 1000, s.posture, s.author, s.hands, s.buttons, s.menu, s.stick[0], s.stick[1], s.stick[2], s.stick[3]);
    for (const cam::Vec3& v : {s.body, s.speed, s.base, s.eyes, s.lead, s.head, s.under}) std::fprintf(file_, ";%.3f;%.3f;%.3f", v.x, v.y, v.z);
    std::fprintf(file_, ";%.4f;%.4f;%u;%.3f;%.3f;%.3f;%.3f;%.3f;%.3f;%.4f;%.4f;%d;%s\n", s.yaw, s.boat_yaw, s.key, s.pull.x, s.pull.y, s.pull.z, s.kept.x, s.kept.y, s.kept.z, s.look, s.gaze, s.seen, s.mark);
    // Un plantage n'efface que deux secondes ; et un essai lit une etape des qu'elle est finie.
    if (++lines_ % 60 == 0 || mark_ != s.mark) std::fflush(file_);
    mark_ = s.mark;
}
