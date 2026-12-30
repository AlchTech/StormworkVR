#include "game/held_objects.hpp"
#include "game/scene.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
// Version 1.15.33. Dans l'objet : sa place ; de lui a son enveloppe physique, puis au corps du moteur Bullet, en double
// precision. Dans ce corps : place, activite (1 : eveille), temps depuis lequel il dort, vitesses.
constexpr size_t PLACE = 0x68, SHELL = 0x200, BODY = 0xB8;
constexpr size_t BODY_PLACE = 0x70, ACTIVITY = 0x1B0, ASLEEP = 0x1B8, SPEED = 0x390, SPIN = 0x3B0, LIGHTNESS = 0x3D0;
constexpr double CLOSE = 0.35;
// Son dossier dans le tri des collisions : le corps concerne, ce qu'il est, ce qu'il heurte, puis la boite qui l'entoure.
constexpr size_t FILE_OF = 0x180, HITS = 0x0C, LOW = 0x20, HIGH = 0x40, BODY_DRAWN = 0xF0;  // BODY_DRAWN : place interpolee
constexpr uint32_t PEOPLE = 0x120;  // groupes du personnage ; les objets sont aussi du groupe 1, ils se heurtent donc encore
struct Held { uint8_t* object = nullptr; } held[2];

// Le corps, seulement si tout confirme que c'en est un : son type, sa place identique a celle de l'objet, une masse.
uint8_t* body_of(uint8_t* object) {
    if (scene::value<const uint8_t*>(object) != scene::table(scene::MOVABLE) || !scene::rigid_body()) return nullptr;
    uint8_t* const shell = scene::value<uint8_t*>(object + SHELL);
    uint8_t* const body = shell ? scene::value<uint8_t*>(shell + BODY) : nullptr;
    if (!body || scene::value<const uint8_t*>(body) != scene::rigid_body()) return nullptr;
    double a[3], b[3];
    if (!scene::read(object + PLACE, a, sizeof(a)) || !scene::read(body + BODY_PLACE, b, sizeof(b))) return nullptr;
    const double lightness = scene::value<double>(body + LIGHTNESS);
    return std::hypot(a[0] - b[0], std::remainder(a[1] - b[1], 1000), a[2] - b[2]) < 1.0 && lightness > 0.002 && lightness < 1000 ? body : nullptr;  // moins de 500 kg
}

uint8_t* file_of(uint8_t* body) {
    uint8_t* const file = scene::value<uint8_t*>(body + FILE_OF);
    return file && scene::value<uint8_t*>(file) == body ? file : nullptr;
}

// Objets qui traversent encore le personnage. Changer le filtre ne separe pas deux corps deja voisins : Bullet n'oublie leur
// paire que si leurs boites se quittent. L'objet passe donc mille metres plus haut le temps d'un calcul, puis revient ;
// comme tout se mesure a mille metres pres, il reste dessine dans la main.
struct Ghost { uint8_t* object; double home; enum { UP, DOWN, DONE } leap; };
std::vector<Ghost> ghosts;
constexpr double LEAP = 1000;

bool wake(uint8_t* body) {
    const double rested = 0;
    const int awake = 1;
    return scene::write(body + ACTIVITY, &awake, sizeof(awake)) && scene::write(body + ASLEEP, &rested, sizeof(rested));
}

void lift(uint8_t* body, double by) {
    for (const size_t place : {BODY_PLACE, BODY_DRAWN}) { const double y = scene::value<double>(body + place + 8) + by; scene::write(body + place + 8, &y, sizeof(y)); }
}

uint8_t* nearest(const double at[3]) {
    uint8_t* best = nullptr;
    double least = CLOSE;
    for (uint8_t* object : scene::all(scene::MOVABLE)) {
        double p[3];
        if (!scene::read(object + PLACE, p, sizeof(p))) continue;
        const double d = std::hypot(std::remainder(p[0] - at[0], 1000), p[1] - at[1], std::remainder(p[2] - at[2], 1000));
        if (d < least && body_of(object)) { least = d; best = object; }
    }
    return best;
}
}

bool held_objects::find(const double at[3]) {
    if (!scene::table(scene::MOVABLE)) return false;
    if (nearest(at)) return true;
    scene::look_again();  // apparu depuis le dernier inventaire
    return false;
}
bool held_objects::take(int hand, const double at[3]) {
    uint8_t* const object = held[hand].object = nearest(at);
    if (!object) return false;
    uint8_t* const file = file_of(body_of(object));
    if (file && std::none_of(ghosts.begin(), ghosts.end(), [&](const Ghost& g) { return g.object == object; })) {
        const uint32_t hits = scene::value<uint32_t>(file + HITS) & ~PEOPLE;
        if (scene::write(file + HITS, &hits, sizeof(hits))) ghosts.push_back({object, scene::value<double>(object + PLACE + 8), Ghost::UP});
    }
    return true;
}

void held_objects::tend(cam::Vec3 me) {
    constexpr double ROOM = 0.40;  // metres autour de l'axe du personnage
    std::erase_if(ghosts, [&](Ghost& ghost) {
        uint8_t* const body = body_of(ghost.object);
        uint8_t* const file = body ? file_of(body) : nullptr;
        double low[3], high[3];
        if (!file || !scene::read(file + LOW, low, sizeof(low)) || !scene::read(file + HIGH, high, sizeof(high))) return true;  // il n'existe plus
        // Le jeu calcule sur un autre fil et peut effacer ce qu'on ecrit : verifier, et recommencer.
        const bool above = scene::value<double>(body + BODY_PLACE + 8) > ghost.home + LEAP / 2;
        if (ghost.leap != Ghost::DONE) wake(body);  // endormi, sa boite ne suivrait plus
        if (ghost.leap == Ghost::UP) {
            if (low[1] > ghost.home + LEAP / 2) ghost.leap = Ghost::DOWN;
            else if (!above) lift(body, LEAP);
        }
        if (ghost.leap == Ghost::DOWN) { if (above) lift(body, -LEAP); else if (low[1] < ghost.home + LEAP / 2) ghost.leap = Ghost::DONE; }
        if (ghost.leap != Ghost::DONE || ghost.object == held[0].object || ghost.object == held[1].object) return false;
        const auto beside = [&](double at, double a, double b) { const double middle = (a + b) / 2; return std::abs(std::remainder(at - middle, 1000)) > (b - a) / 2 + ROOM; };
        if (!beside(me.x, low[0], high[0]) && !beside(me.z, low[2], high[2])) return false;
        const uint32_t hits = scene::value<uint32_t>(file + HITS) | PEOPLE;
        scene::write(file + HITS, &hits, sizeof(hits));
        return true;
    });
}
bool held_objects::holding(int hand) { return held[hand].object != nullptr; }
void held_objects::drop(int hand) { held[hand] = {}; }
void held_objects::pass(int from, int to) { held[to] = held[from]; held[from] = {}; }

bool held_objects::push(int hand, cam::Vec3 speed, cam::Vec3 spin) {
    uint8_t* const body = held[hand].object ? body_of(held[hand].object) : nullptr;
    if (!body) { held[hand] = {}; return false; }
    if (std::any_of(ghosts.begin(), ghosts.end(), [&](const Ghost& g) { return g.object == held[hand].object && g.leap != Ghost::DONE; })) return true;
    const double v[3] = {speed.x, speed.y, speed.z}, w[3] = {spin.x, spin.y, spin.z};
    return wake(body) && scene::write(body + SPEED, v, sizeof(v)) && scene::write(body + SPIN, w, sizeof(w));
}
