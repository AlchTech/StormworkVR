#include "number_entry.hpp"
#include "game/input.hpp"

namespace {
// Places relevees dans le jeu, a partir du centre de la fenetre, en hauteurs de fenetre : l'interface suit cette hauteur.
struct Place { double x, y; };
constexpr Place LARGE[] = {{0.091, 0.014}, {0.091, 0.059}, {0.191, 0.136}};  // champ A, champ B, bouton vert
constexpr Place SMALL[] = {{0.091, 0.019}, {0.191, 0.097}};                  // champ, bouton vert
constexpr unsigned RIGHT_ARROW = 0x14D, BACKSPACE = 0x0E;
constexpr int LONGEST = 12;                                                  // caracteres deja dans le champ, au plus
}

void NumberEntry::choose(int field) {
    field_ = field;
    const Place at = count_ == 2 ? LARGE[field] : SMALL[field];
    steps_.push_back({CLICK, at.x, at.y});
    if (field >= count_) return;  // le bouton vert
    steps_.push_back({WAIT, 0, 0, 0, 6});
    for (int i = 0; i < LONGEST; ++i) steps_.push_back({KEY, 0, 0, RIGHT_ARROW});
    for (int i = 0; i < LONGEST; ++i) steps_.push_back({KEY, 0, 0, BACKSPACE});
}

void NumberEntry::open(bool two) {
    count_ = two ? 2 : 1;
    steps_.assign(1, {WAIT, 0, 0, 0, 12});  // la fenetre s'installe
    choose(0);
}

void NumberEntry::enter() { if (active() && !busy() && field_ < count_) choose(field_ + 1); }

void NumberEntry::run(HWND window) {
    if (steps_.empty()) return;
    const Step step = steps_.front();
    bool done = false;
    if (step.kind == WAIT) done = spent_ >= step.frames;
    else if (step.kind == KEY) { game_input::key(window, step.scan, true); game_input::key(window, step.scan, false); done = true; }
    else {
        RECT area{};
        GetClientRect(window, &area);
        if (spent_ == 0) game_input::point(window, int(area.right / 2 + step.x * area.bottom), int(area.bottom / 2 + step.y * area.bottom));
        else if (spent_ == 3) game_input::button(window, true);  // d'abord le survol
        else if (spent_ == 7) { game_input::button(window, false); done = true; }
    }
    ++spent_;
    if (done) { steps_.pop_front(); spent_ = 0; }
}
