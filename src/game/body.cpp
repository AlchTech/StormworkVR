#include "game/body.hpp"
#include "game/carrier.hpp"
#include "game/scene.hpp"
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <cstring>

namespace {
// Sa place dans l'objet, au dernier calcul du jeu (60 par seconde) : une matrice de seize « double », trois axes puis la position.
constexpr size_t MATRIX = 0x08;
// Version 1.15.33 : code de sa posture (3 en l'air, 4 debout, 5 a l'echelle, 6 a la nage, 9 a la barre), son siege, son echelle (nuls si aucun).
constexpr size_t POSE = 0x46C, SEAT = 0x2100, LADDER = 0x2168;
constexpr size_t SHELLS[] = {0x478, 0x480, 0x488}, BODY = 0xB8, SPEED = 0x390, ACTIVITY = 0x1B0, PLACE = 0x70, LIGHTNESS = 0x3D0;  // torse, jambes, pieds (une boule de 19 cm de rayon, que le jeu fait rouler) ; voir held_objects
constexpr double SOLE = 0.19;
constexpr uint32_t POSE_AIRBORNE = 3, POSE_LADDER = 5, POSE_SWIMMING = 6, POSES = 64;
uint8_t* mine = nullptr;         // celui du joueur
int state = 0;                   // 1 : type inconnu, 2 : trouve

// L'ecart a ces yeux, au moins 1,5 m s'il n'est pas a leur hauteur ; une tres grande valeur si ce n'est plus un personnage.
double gap(uint8_t* who, cam::Vec3 eyes, game_body::Body& body) {
    alignas(8) uint8_t bytes[MATRIX + 128];
    double m[16];
    const double* const p = m + 12;
    if (!scene::read(who, bytes, sizeof(bytes)) || *reinterpret_cast<const uint8_t**>(bytes) != scene::table(scene::CHARACTER)) return 1e9;
    std::memcpy(m, bytes + MATRIX, sizeof(m));
    const double dx = std::remainder(p[0] - eyes.x, 1000), dy = p[1] - eyes.y, dz = std::remainder(p[2] - eyes.z, 1000);  // le jeu recentre son monde par pas de 1000 m
    body.at = {eyes.x + dx, p[1], eyes.z + dz};
    body.up = {m[4], m[5], m[6]};
    if (std::abs(cam::length(body.up) - 1) > 0.01) body.up = {0, 1, 0};
    const double high = std::abs(dy + 0.5);  // un corps est a 50 cm sous ses yeux ; bien plus haut ou plus bas : un autre, ou lui en plein bond
    return high < 1.2 ? std::hypot(dx, dz) : 1.5 + std::hypot(high, std::hypot(dx, dz));
}

Posture posture(const uint8_t* who) {
    static Posture last = Posture::UNKNOWN;
    static ULONGLONG doubt = 0;
    uint32_t pose = 0;
    uint64_t seat = 0, ladder = 0;
    const bool read = scene::read(who + POSE, &pose, 4) && scene::read(who + SEAT, &seat, 8) && scene::read(who + LADDER, &ladder, 8);
    // Les deux se contredisent un instant quand le jeu les change ; toujours, si une mise a jour du jeu les a deplaces.
    if (read && pose < POSES && (ladder != 0) == (pose == POSE_LADDER) && !(seat && ladder)) {
        doubt = 0;
        return last = ladder ? Posture::LADDER : seat ? Posture::SEATED : pose == POSE_SWIMMING ? Posture::SWIMMING : pose == POSE_AIRBORNE ? Posture::AIRBORNE : Posture::FREE;
    }
    const ULONGLONG now = GetTickCount64();
    if (!doubt) doubt = now;
    return now - doubt < 300 ? last : last = Posture::UNKNOWN;
}
}

// Relevees dans le jeu, regard a l'horizon : debout 0,65 m au-dessus du centre du corps, accroupi 0,23 m au-dessous, a la nage 0,50.
// Accroupi, le jeu met les yeux a 50 cm du sol : on n'y voit ni n'y fait plus rien (partie du 29/12). Un metre, comme une personne qui se baisse ;
// moins si quelque chose est au-dessus de la tete.
constexpr double LOW = 0.24, LOWEST = -0.23;
double room = LOW;
bool in_menu = false;
double eyes_above(Posture posture) {
    unsigned keys = 0;
    bool crouched = false;
    if (posture == Posture::SWIMMING) return 0.50;
    if (posture != Posture::FREE && posture != Posture::AIRBORNE) return 0;
    return game_body::obeys(keys, crouched) && crouched ? (std::max)(LOWEST, (std::min)(LOW, room)) : 0.65;
}

bool game_body::read(cam::Vec3 eyes, Body& body) {
    if (!scene::table(scene::CHARACTER)) { state = 1; return false; }
    // Le jeu assoit le personnage d'un bond, parfois de plus de deux metres, et sa camera ne suit qu'ensuite : ne pas le perdre pour si peu. Le
    // rechercher prend des secondes, sans posture. Mais un autre personnage n'est pas lui : pas plus d'une seconde.
    static ULONGLONG apart_since = 0;
    const ULONGLONG tick = GetTickCount64();
    const double off = mine ? gap(mine, eyes, body) : 1e9;
    if (off < 1.5) apart_since = 0;
    else if (mine && !apart_since) apart_since = tick;
    if (mine && (off < 1.5 || (off < 6 && tick - apart_since < 1000))) { body.posture = posture(mine); body.eyes = eyes_above(body.posture); if (Now here; now(here)) body.speed = here.speed; return true; }
    // La carte regarde ailleurs, des avant que l'on sache qu'un menu est ouvert : le personnage, lui, n'a pas bouge.
    if (mine && off < 1e8 && (in_menu || tick - apart_since < 1000)) return false;
    mine = nullptr;
    apart_since = 0;
    if (scene::looking()) return false;
    double nearest = 0.8;
    for (uint8_t* who : scene::all(scene::CHARACTER)) { Body here; if (const double d = gap(who, eyes, here); d < nearest) { nearest = d; mine = who; body = here; } }
    if (mine) state = 2;
    else scene::look_again();
    return mine != nullptr;
}

namespace {
bool shells(uint8_t* (&bodies)[3]) {
    if (!mine || !scene::rigid_body()) return false;
    for (int i = 0; i < 3; ++i) {
        const uint8_t* const shell = scene::value<const uint8_t*>(mine + SHELLS[i]);
        bodies[i] = shell ? scene::value<uint8_t*>(shell + BODY) : nullptr;
        if (!bodies[i] || scene::value<const uint8_t*>(bodies[i]) != scene::rigid_body()) return false;
    }
    return true;
}
}

bool game_body::push(cam::Vec3 speed, bool flat, const Lean* lean) {
    uint8_t* bodies[3];
    if (!shells(bodies)) return false;
    const double v[3] = {speed.x, speed.y, speed.z};
    const int awake = 1;
    cam::Vec3 given;   // l'elan que cela lui donne, en kilos metres par seconde
    for (uint8_t* body : bodies) {
        double was[3]{}, lightness = 0;
        if (lean && scene::read(body + SPEED, was, sizeof(was)) && scene::read(body + LIGHTNESS, &lightness, 8) && lightness > 0.01) given = {given.x + (v[0] - was[0]) / lightness, given.y + (flat ? 0 : (v[1] - was[1]) / lightness), given.z + (v[2] - was[2]) / lightness};
        const bool written = flat ? scene::write(body + SPEED, &v[0], 8) && scene::write(body + SPEED + 16, &v[2], 8) : scene::write(body + SPEED, v, sizeof(v));
        if (!written || !scene::write(body + ACTIVITY, &awake, sizeof(awake))) return false;
    }
    if (double at[3]; lean && scene::read(bodies[lean->feet ? 2 : 0] + PLACE, at, sizeof(at))) {
        const cam::Vec3 off = lean->feet ? cam::Vec3{0, -SOLE, 0} : lean->from;
        carrier::recoil(bodies[2], given, {at[0] + off.x, at[1] + off.y, at[2] + off.z}, lean->speed);
    }
    return true;
}

void game_body::headroom(double eyes) { room = eyes; }
void game_body::menu(bool open) { in_menu = open; }

bool game_body::carried(cam::Vec3 from, cam::Vec3 about, cam::Vec3& exact) {
    uint8_t* bodies[3];
    double at[3];
    return shells(bodies) && scene::read(bodies[0] + PLACE, at, sizeof(at)) && carrier::speed(bodies[2], {at[0] + from.x, at[1] + from.y, at[2] + from.z}, about, exact);
}

bool game_body::now(Now& now) {
    uint8_t* bodies[3];
    double v[3], m[16];
    if (!shells(bodies) || !scene::read(bodies[0] + SPEED, v, sizeof(v)) || !scene::read(mine + MATRIX, m, sizeof(m)) || !(std::abs(v[0]) + std::abs(v[1]) + std::abs(v[2]) < 500)) return false;
    now.speed = {v[0], v[1], v[2]};
    now.at = {m[12], m[13], m[14]};
    now.posture = posture(mine);
    return true;
}

bool game_body::obeys(unsigned& keys, bool& crouched) {
    constexpr size_t KEYS = 0x23A0, HEIGHT = 0xB0;  // version 1.15.33 ; hauteur : 1 debout, 0,6 accroupi
    uint32_t held = 0;
    double height = 1;
    if (!mine || !scene::read(mine + KEYS, &held, 4) || !scene::read(mine + HEIGHT, &height, 8) || !(height > 0.3 && height <= 1.01)) return false;
    keys = held;
    crouched = height < 0.9;
    return true;
}

Inventory game_body::inventory() {
    // Version 1.15.33 : fiche du personnage ; dedans, la case choisie, puis les cases, 28 octets chacune, en tete le numero de l'equipement.
    constexpr size_t SHEET = 0x258, CHOSEN = 0x240, BAG = 0x268, CASE = 0x1C;
    Inventory bag;
    const uint8_t* const sheet = mine ? scene::value<const uint8_t*>(mine + SHEET) : nullptr;
    alignas(4) uint8_t bytes[BAG - CHOSEN + CASE * Inventory::SLOTS];
    if (!sheet || !scene::read(sheet + CHOSEN, bytes, sizeof(bytes))) return bag;
    int chosen = 0;
    std::memcpy(&chosen, bytes, 4);
    if (chosen < 0 || chosen >= Inventory::CHOICES) return bag;
    for (int s = 0; s < Inventory::SLOTS; ++s) {
        std::memcpy(&bag.id[s], bytes + BAG - CHOSEN + CASE * s, 4);
        const uint8_t* const rest = bytes + BAG - CHOSEN + CASE * s + 4;  // batterie, nombre, puis en marche ou non (releves du 29/12)
        std::memcpy(&bag.charge[s], rest, 4);
        std::memcpy(&bag.count[s], rest + 4, 4);
        bag.on[s] = rest[8] == 1;
        if (bag.id[s] < 0 || bag.id[s] > 1000) return {};  // ce n'est pas un inventaire
    }
    bag.chosen = chosen ? chosen - 1 : Inventory::NOTHING;  // le jeu compte a partir de 1, et 0 veut dire « rien »
    bag.known = true;
    return bag;
}

void game_body::tell(Log log) {
    static int told = 0;
    if (!state || state == told) return;
    told = state;
    log(state == 2 ? "corps du personnage trouve" : "corps du personnage : type inconnu, vue calculee d'apres la tete");
}
