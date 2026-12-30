#include "game/carrier.hpp"
#include "core/recoil.hpp"
#include "game/scene.hpp"
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <cstring>

namespace {
// Version 1.15.33, moteur Bullet en double precision ; voir held_objects. Dans un corps : son dossier dans le tri des collisions, son centre
// de gravite, l'inverse de son inertie (trois lignes de quatre), ses vitesses, un sur sa masse.
constexpr size_t FILE_OF = 0x180, PLACE = 0x70, TURNS = 0x330, SPEED = 0x390, SPIN = 0x3B0, LIGHTNESS = 0x3D0;
// Dans un dossier : le corps, son groupe, la boite qui l'entoure, puis le dossier d'avant et celui d'apres : ils se tiennent en chaine.
constexpr size_t GROUP = 0x08, LOW = 0x20, HIGH = 0x40, BEFORE = 0x68, AFTER = 0x70, FILE_SIZE = 0x80;
constexpr uint32_t VEHICLES = 0x1;
constexpr int LONGEST = 3000;                        // dossiers : 191 au large
constexpr double AROUND = 0.25, SAME = 2.0;          // metres autour du point d'appui ; metres par seconde d'ecart : ce n'est pas lui
constexpr ULONGLONG KEEPS = 100;                     // millisecondes avant de chercher de nouveau : on change de bateau, on descend a quai
uint8_t* under = nullptr;
ULONGLONG looked_at = 0;

template <class T> T part(const uint8_t* file, size_t at) { T v; std::memcpy(&v, file + at, sizeof(v)); return v; }

bool read(const uint8_t* body, recoil::Carrier& c) {
    double at[3], v[3], w[3], turns[12];
    if (scene::value<const uint8_t*>(body) != scene::rigid_body() || !scene::read(body + PLACE, at, sizeof(at)) || !scene::read(body + SPEED, v, sizeof(v)) || !scene::read(body + SPIN, w, sizeof(w)) || !scene::read(body + TURNS, turns, sizeof(turns)) || !scene::read(body + LIGHTNESS, &c.lightness, 8)) return false;
    c.at = {at[0], at[1], at[2]};
    c.speed = {v[0], v[1], v[2]};
    c.spin = {w[0], w[1], w[2]};
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) c.turns[i][j] = turns[i * 4 + j];
    return std::isfinite(c.lightness) && c.lightness > 0 && c.lightness < 1;  // plus d'un kilo
}

// Sa vitesse en ce point, rotation comprise.
cam::Vec3 speed_at(const recoil::Carrier& c, const double (&p)[3]) {
    const double x = p[0] - c.at.x, y = p[1] - c.at.y, z = p[2] - c.at.z;
    return {c.speed.x + c.spin.y * z - c.spin.z * y, c.speed.y + c.spin.z * x - c.spin.x * z, c.speed.z + c.spin.x * y - c.spin.y * x};
}

// Le plus lourd des vehicules autour de ce point qui aille a cette vitesse : une porte, un volant bougent avec lui.
uint8_t* search(const uint8_t* own, const double (&p)[3], cam::Vec3 speed) {
    uint8_t* best = nullptr;
    double least = 1;
    int left = LONGEST;
    alignas(8) uint8_t file[FILE_SIZE];
    for (const size_t link : {AFTER, BEFORE}) for (const uint8_t* next = scene::value<const uint8_t*>(own + FILE_OF); next && left > 0; next = part<const uint8_t*>(file, link), --left) {
        if (!scene::read(next, file, sizeof(file))) break;
        bool near_ = (part<uint32_t>(file, GROUP) & VEHICLES) != 0;
        for (int i = 0; i < 3 && near_; ++i) near_ = p[i] > part<double>(file, LOW + 8 * i) - AROUND && p[i] < part<double>(file, HIGH + 8 * i) + AROUND;
        if (!near_) continue;
        uint8_t* const body = part<uint8_t*>(file, 0);
        recoil::Carrier c;
        if (!read(body, c) || c.lightness >= least) continue;
        const cam::Vec3 v = speed_at(c, p);
        if (std::hypot(v.x - speed.x, v.z - speed.z) < SAME) { least = c.lightness; best = body; }
    }
    return best;
}
}

namespace {
// Le bateau qui porte ce point, garde d'une image a l'autre.
bool found(const uint8_t* own, const double (&p)[3], cam::Vec3 about, recoil::Carrier& c) {
    if (!scene::rigid_body()) return false;
    const ULONGLONG now = GetTickCount64();
    if (now - looked_at > KEEPS) { looked_at = now; under = search(own, p, about); }
    if (under && read(under, c)) return true;
    under = nullptr;
    return false;
}
}

bool carrier::speed(uint8_t* own, cam::Vec3 from, cam::Vec3 about, cam::Vec3& exact) {
    const double p[3] = {from.x, from.y, from.z};
    recoil::Carrier c;
    if (!found(own, p, about, c)) return false;
    exact = speed_at(c, p);
    return std::hypot(exact.x - about.x, exact.y - about.y, exact.z - about.z) < 4;  // illisible, ou plus le meme
}

bool carrier::recoil(uint8_t* own, cam::Vec3 given, cam::Vec3 from, cam::Vec3 speed) {
    const double p[3] = {from.x, from.y, from.z};
    recoil::Carrier c;
    if (!found(own, p, speed, c)) return false;
    if (!recoil::take(c, given, from)) return false;
    const double v[3] = {c.speed.x, c.speed.y, c.speed.z}, w[3] = {c.spin.x, c.spin.y, c.spin.z};
    return scene::write(under + SPEED, v, sizeof(v)) && scene::write(under + SPIN, w, sizeof(w));
}
