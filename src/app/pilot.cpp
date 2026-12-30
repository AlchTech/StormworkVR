#define _CRT_SECURE_NO_WARNINGS
#include "pilot.hpp"
#include "quiet.hpp"
#include "game/input.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {
// « Reprendre », dans le menu principal : place mesuree dans une fenetre haute de 1055, l'interface suit la hauteur.
void resume_button(HWND window) {
    RECT area{};
    GetClientRect(window, &area);
    game_input::point(window, int(area.right / 2 - 251.0 * area.bottom / 1055), int(751.0 * area.bottom / 1055));
}
}

void Pilot::run(HWND window, Log log) {
    const ULONGLONG now = GetTickCount64();
    if (key_ && now > key_until_) { game_input::key(window, key_, false); key_ = 0; }
    if (release_click_ && --release_click_ == 0) game_input::button(window, false);
    if (FILE* file = nullptr; GetFileAttributesW(path_.c_str()) != INVALID_FILE_ATTRIBUTES && !_wfopen_s(&file, path_.c_str(), L"r") && file) {  // « quitter » n'attend pas son tour
        char first[16]{};
        std::fgets(first, sizeof(first), file);
        std::fclose(file);
        if (!std::strncmp(first, "quitter", 7)) { DeleteFileW(path_.c_str()); quiet::quit(witness()); }
    }
    for (int i = 0; i < 3; ++i) if (Glide& g = glide_[i]; g.lasts) {
        const double t = (std::min)(1.0, double(now - g.since) / g.lasts), k = t * t * (3 - 2 * t);  // part et arrive en douceur
        (i < 2 ? pose.hands[i].at : pose.place) = {g.from.x + (g.to.x - g.from.x) * k, g.from.y + (g.to.y - g.from.y) * k, g.from.z + (g.to.z - g.from.z) * k};
        if (t >= 1) g.lasts = 0;
    }
    if (now < until_ || key_ || release_click_ || !pose.photo.empty()) return;
    if (resuming_) {  // cliquer sur « Reprendre » jusqu'a ce que la partie commence
        if (!game_input::menu_open(window, log)) { if (!played_since_) played_since_ = now; if (now - played_since_ > 3000) { resuming_ = false; played_since_ = 0; log("pilote : en partie"); } return; }
        played_since_ = 0;
        if (now - clicked_at_ > 15000) { clicked_at_ = now; resume_button(window); }
        else if (now - clicked_at_ > 300 && now - clicked_at_ < 340) { resume_button(window); game_input::button(window, true); release_click_ = 8; }
        return;
    }
    if (next_ >= orders_.size()) {
        FILE* file = nullptr;
        if (GetFileAttributesW(path_.c_str()) == INVALID_FILE_ATTRIBUTES || _wfopen_s(&file, path_.c_str(), L"r") || !file) return;
        orders_.clear();
        next_ = 0;
        pose.driven = true;
        char line[200];
        while (std::fgets(line, sizeof(line), file)) orders_.push_back(line);
        std::fclose(file);
        DeleteFileW(path_.c_str());
        if (orders_.empty()) return;
    }
    const std::string order = orders_[next_++];  // copie : « clic » agrandit la liste
    int a = 0, b = 0, c = 0;
    SimulatedPose::Hand& side = pose.hands[pose.side];
    char name[100]{};
    if (std::sscanf(order.c_str(), "clic %d %d", &a, &b) == 2) { game_input::point(window, a, b); until_ = now + 200; orders_.insert(orders_.begin() + next_, "presser " + std::to_string(a) + " " + std::to_string(b)); }
    else if (std::sscanf(order.c_str(), "presser %d %d", &a, &b) == 2) { game_input::point(window, a, b); game_input::button(window, true); release_click_ = 8; }
    else if (std::sscanf(order.c_str(), "touche %x %d", &a, &b) == 2) { key_ = unsigned(a); key_until_ = now + b; game_input::key(window, key_, true); }
    else if (order.rfind("entree", 0) == 0) { enter = true; until_ = now + 100; }
    else if (std::sscanf(order.c_str(), "tenir %x %d", &a, &b) == 2) game_input::key(window, unsigned(a), b != 0);
    else if (std::sscanf(order.c_str(), "marque %99s", name) == 1) mark = name;
    else if (std::sscanf(order.c_str(), "ecran %99s", name) == 1) { screen = name; until_ = now + 200; }
    else if (std::sscanf(order.c_str(), "releve %99s", name) == 1) { record = name; until_ = now + 100; }
    else if (std::sscanf(order.c_str(), "aveugle %d", &a) == 1) blind = a != 0;
    else if (std::sscanf(order.c_str(), "libre %d", &a) == 1) idle = a != 0;
    else if (std::sscanf(order.c_str(), "recul %d", &a) == 1) recoils = a != 0;
    else if (order.rfind("arriere", 0) == 0) SendMessageW(window, WM_KILLFOCUS, 0, 0);
    else if (std::sscanf(order.c_str(), "regard %d %d", &a, &b) == 2) game_input::look(window, a, b);
    else if (std::sscanf(order.c_str(), "attendre %d", &a) == 1) until_ = now + a;
    else if (std::sscanf(order.c_str(), "vr %d", &a) == 1) { vr = a != 0; until_ = now + 300; }
    else if (std::sscanf(order.c_str(), "tete %d %d", &a, &b) == 2) { pose.yaw = a / 57.29578; pose.pitch = b / 57.29578; until_ = now + 300; }
    else if (int slow = 0; std::sscanf(order.c_str(), "piece %d %d %d %d", &a, &b, &c, &slow) == 4) glide_[2] = {pose.place, {a / 100.0, b / 100.0, c / 100.0}, now, (std::max)(1, slow)};
    else if (std::sscanf(order.c_str(), "visee %d", &a) == 1) aim = a != 0;
    else if (std::sscanf(order.c_str(), "main %d %d", &a, &b) == 2) { side.yaw = a / 57.29578; side.pitch = b / 57.29578; }
    else if (order.rfind("reprendre", 0) == 0) resuming_ = true;
    else if (std::sscanf(order.c_str(), "poser %d %d %d", &a, &b, &c) == 3) { side.at = {a / 100.0, b / 100.0, c / 100.0}; follow[pose.side].part.clear(); }
    else if (int lasts = 0; std::sscanf(order.c_str(), "glisser %d %d %d %d", &a, &b, &c, &lasts) == 4) { glide_[pose.side] = {side.at, {a / 100.0, b / 100.0, c / 100.0}, now, lasts}; follow[pose.side].part.clear(); }
    else if (int time = 0; std::sscanf(order.c_str(), "tirer %d %d %d %d", &a, &b, &c, &time) == 4) { glide_[pose.side] = {side.at, {side.at.x + a / 100.0, side.at.y + b / 100.0, side.at.z + c / 100.0}, now, time}; follow[pose.side].part.clear(); }
    else if (std::sscanf(order.c_str(), "pres %99s %d %d %d", name, &a, &b, &c) == 4) follow[pose.side] = {name, {a / 100.0, b / 100.0, c / 100.0}};
    else if (std::sscanf(order.c_str(), "poignet %d", &a) == 1) side.wrist = a / 57.29578;
    else if (std::sscanf(order.c_str(), "serrer %d", &a) == 1) side.squeeze = a ? 1.0f : 0.0f;
    else if (std::sscanf(order.c_str(), "perdre %d", &a) == 1) side.lost = a != 0;
    else if (std::sscanf(order.c_str(), "gachette %d", &a) == 1) side.trigger = a ? 1.0f : 0.0f;
    else if (std::sscanf(order.c_str(), "molette %d", &a) == 1) game_input::wheel(window, a);
    else if (std::sscanf(order.c_str(), "cote %d", &a) == 1) pose.side = a ? 1 : 0;
    else if (std::sscanf(order.c_str(), "panneau %d", &a) == 1) { panel = a; until_ = now + 100; }
    else if (std::sscanf(order.c_str(), "stick %d %d", &a, &b) == 2) { side.stick_x = a / 100.0f; side.stick_y = b / 100.0f; }
    else if (std::sscanf(order.c_str(), "bouton %99s %d", name, &a) == 2) (name[0] == 'm' ? side.menu : name[0] == 'h' ? side.high : name[0] == 'b' ? side.low : side.stick_click) = a != 0;
    else if (order.rfind("silence", 0) == 0) quiet::mute(witness());
    else if (order.rfind("quitter", 0) == 0) quiet::quit(witness());
    else if (std::sscanf(order.c_str(), "cadence %d", &a) == 1) quiet::pace(a);
    else if (std::sscanf(order.c_str(), "forme %d", &a) == 1) pose.fits = a;  // la forme d'un oeil en partie, un ecran large dans les menus
    else if (std::sscanf(order.c_str(), "fenetre %d %d", &a, &b) == 2) quiet::resize(window, a, b);
    else if (std::sscanf(order.c_str(), "mesure %d", &a) == 1) measure = a != 0;
    else if (std::sscanf(order.c_str(), "manette %d", &a) == 1) game_input::try_pad(a != 0);
    else if (order.rfind("interface", 0) == 0) { listing = true; until_ = now + 300; }
    else if (std::sscanf(order.c_str(), "conseil %d", &a) == 1) { hint = a != 0; until_ = now + 100; }
    else if (std::sscanf(order.c_str(), "taper %99s", name) == 1) { for (const char* letter = name; *letter; ++letter) game_input::type(window, *letter); until_ = now + 100; }
    else if (order.rfind("reglage ", 0) == 0) { setting = order.substr(8); until_ = now + 100; }
    else if (std::sscanf(order.c_str(), "photo %99s", name) == 1) pose.photo = std::wstring(name, name + std::strlen(name));
    log(("pilote : " + order.substr(0, order.find_last_not_of("\r\n") + 1)).c_str());
}
