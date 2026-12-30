#include "core/vr_menu.hpp"
#include "core/words.hpp"
#include <algorithm>
#include <cmath>

const char* hint(const HintState& s) {
    if (s.gear) return s.gear;
    if (s.menu) return "Menus : la tablette, \xC3\xA0 l'avant-bras gauche";
    if (s.key) return "Le contact se met";
    if (s.helm && s.stick) return s.since > 8000 ? nullptr : "Pouce : palonnier et gaz   -   X : quitter";
    if (s.helm) return s.since > 8000 ? nullptr : "Tourner : diriger   -   X : quitter le poste";
    if (s.ladder) return s.since > 6000 ? nullptr : "Tirer vers le bas : monter";
    if (s.item) return s.since > (s.use ? 7000u : 4000u) ? nullptr : s.bare ? "Pouce + majeur : utiliser" : s.use ? s.use : "G\xC3\xA2" "chette : utiliser";
    if (s.object) return s.since > 3000 ? nullptr : "Ouvrir la main : poser";
    if (s.place) return s.place;
    if (s.touching) return s.bare ? "Pouce + index : saisir" : "Poign\xC3\xA9" "e : saisir";
    if (s.post && s.since < 12000) return s.post;
    return nullptr;
}

std::vector<VrMenu::Element> VrMenu::elements() const {
    using E = Element;
    std::vector<E> out;
    const auto add = [&](E::Kind kind, Box box, const char* label, const char* about, wchar_t icon) -> E& { E e; e.kind = kind; e.box = box; e.label = label; e.about = about; e.icon = icon; out.push_back(e); return out.back(); };
    if (page_ == KEYBOARD) {
        static const char* const french[4] = {"1234567890", "azertyuiop", "qsdfghjklm", "wxcvbn,.-_"}, * const us[4] = {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm,._"};
        const char* const* const rows = words::english() ? us : french;
        constexpr int X = 16, Y = HEADER + 10, W = 97, H = 74;
        for (int row = 0; row < 4; ++row)
            for (int i = 0; i < 10; ++i) {
                char c = rows[row][i];
                if (capitals_ && c >= 'a' && c <= 'z') c = char(c - 32);
                E& e = add(E::KEY, {X + i * (W + 4), Y + row * (H + 4), W, H}, "", "", 0);
                e.letter = c;
                e.label = std::string(1, c);
            }
        const auto wide = [&](int row, const char* label, wchar_t icon) -> E& { return add(E::KEY, {X + 1014, Y + row * (H + 4), 154, H}, label, "", icon); };
        wide(0, "", 0xE750).scan = 0x0E;      // effacer
        wide(1, "Entr\xC3\xA9" "e", 0).scan = 0x1C;
        wide(2, "", 0xE8E8).action = CAPITALS;
        E& slash = wide(3, "/", 0);
        slash.letter = '/';
        E& left = add(E::KEY, {X, Y + 4 * (H + 4), 198, H - 6}, "", "", 0xE76B);
        left.scan = 0x14B;
        E& space = add(E::KEY, {X + 202, Y + 4 * (H + 4), 604, H - 6}, "espace", "", 0);
        space.letter = ' ';
        E& right = add(E::KEY, {X + 810, Y + 4 * (H + 4), 198, H - 6}, "", "", 0xE76C);
        right.scan = 0x14D;
        E& leave = add(E::KEY, {X + 1014, Y + 4 * (H + 4), 154, H - 6}, "\xC3\x89" "chap", "", 0);
        leave.scan = 0x01;
        add(E::CLOSE, {WIDTH - 84, 12, 64, 64}, "", "", 0xE8BB).action = RESUME;
        return out;
    }
    if (page_ == SEAT) {
        for (int i = 0; i < 6; ++i) { E& e = add(E::KEY, {16 + i * 196, HEADER + 14, 188, 190}, "", "", 0); e.label = std::to_string(i + 1); e.scan = unsigned(0x02 + i); }
        add(E::KEY, {16, HEADER + 218, 188, 160}, "Gaz +", "", 0).scan = GAS_UP;
        add(E::KEY, {212, HEADER + 218, 188, 160}, "Gaz -", "", 0).scan = GAS_DOWN;
        add(E::KEY, {408, HEADER + 218, 188, 160}, "G\xC3\xA2" "chette", "", 0).scan = 0x39;
        add(E::KEY, {604, HEADER + 218, 286, 160}, "Quitter le poste", "", 0).scan = 0x21;
        add(E::BUTTON, {898, HEADER + 218, 286, 160}, "Menu VR", "", 0xE80F).page = HOME;
        add(E::CLOSE, {WIDTH - 84, 12, 64, 64}, "", "", 0xE8BB).action = RESUME;
        return out;
    }
    if (bar()) {  // de grands boutons, pour le bout du doigt
        struct Item { const char* label; wchar_t icon; Action action; };
        static const Item game[] = {{"Fermer", 0xE8BB, SHUT}, {"Clavier", 0xE765, KEYS}, {"Agrandir", 0xE740, BIG}, {"Menu VR", 0xE80F, MENU}};
        static const Item rest[] = {{"Menu", 0xE80F, MENU}, {"Carte", 0xE707, MAP}, {"Jeu", 0xE769, PAUSE}, {"Poste", 0xEC4E, SEAT_KEYS}};
        const int count = page_ == GAME || at_seat ? 4 : 3, wide = (WIDTH - 16) / count;
        for (int i = 0; i < count; ++i) { const Item& item = (page_ == GAME ? game : rest)[i]; add(E::ICON, {8 + i * wide + 4, top() + 8, wide - 8, HEIGHT - top() - 16}, item.label, "", item.icon).action = item.action; }
        return out;
    }
    struct Tab { const char* label; wchar_t icon; const char* about; };
    static const Tab tabs[PAGES] = {{"Accueil", 0xE80F, "Les actions les plus utiles"},
                                    {"Corps", 0xE77B, "Taille, mains et objets tenus"},
                                    {"Confort", 0xE790, "Rotation, marche, vibrations"},
                                    {"Mod", 0xE713, "Langue, image, affichage"},
                                    {"Boutons", 0xE7FC, "\xC3\x80 quoi sert chaque bouton des manettes"},
                                    {"Gestes", 0xE815, "Portes, \xC3\xA9" "chelles, objets : que faire avec les mains"}};
    for (int i = 0; i < PAGES; ++i) add(E::TAB, {14, HEADER + 14 + i * 90, SIDE - 28, 82}, tabs[i].label, tabs[i].about, tabs[i].icon).page = i;
    add(E::CLOSE, {WIDTH - 84, 12, 64, 64}, "", "Fermer (ou bouton B)", 0xE8BB).action = RESUME;
    add(E::CLOSE, {WIDTH - 156, 12, 64, 64}, "", "Voir les menus et la carte en grand, devant soi, ou sur la tablette", 0xE740).action = BIG;
    constexpr int LEFT = SIDE + 18, TOP = HEADER + 18, ROOM = WIDTH - LEFT - 22;
    if (page_ == HOME) {
        const auto tile = [&](int i, const char* label, const char* about, wchar_t icon) -> E& { return add(E::TILE, {LEFT + (i % 5) * 183, TOP + (i / 5) * 304, 175, 290}, label, about, icon); };
        tile(0, "Carte", "Ouvrir la carte du jeu (ou bouton Y)", 0xE707).action = MAP;
        tile(1, "Menu du jeu", "Ouvrir le menu de Stormworks : pause, sauvegarde, options (ou bouton Menu)", 0xE769).action = PAUSE;
        tile(2, "Clavier", "\xC3\x89" "crire dans le jeu ; il vient seul devant un pav\xC3\xA9 num\xC3\xA9rique", 0xE765).action = KEYS;
        tile(3, "Poste", "Touches 1 \xC3\xA0 6 du si\xC3\xA8ge ou de la barre : allumage, gaz, phares", 0xEC4E).page = SEAT;
        tile(4, "Agrandir", "Voir les menus et la carte en grand, devant soi, ou sur la tablette", 0xE740).action = BIG;
        tile(5, "Recentrer", "La t\xC3\xAAte, l\xC3\xA0 o\xC3\xB9 elle est maintenant, devient les yeux du personnage", 0xE1D2).action = RECENTER;
        tile(6, "Ma taille", "R\xC3\xA9gler la hauteur des yeux, la taille et les mains", 0xE77B).page = BODY;
        tile(7, "Aide", "\xC3\x80 quoi sert chaque bouton", 0xE897).page = CONTROLS;
        tile(8, "Photo", "Photographier un d\xC3\xA9" "faut : vous avez 3 secondes pour le montrer", 0xE722).action = PHOTO;
        tile(9, "Quitter la VR", "Revenir \xC3\xA0 l'\xC3\xA9" "cran ; Ctrl+Tab pour revenir en VR", 0xE7E8).action = LEAVE_VR;
    } else if (page_ == BODY || page_ == COMFORT || page_ == SYSTEM) {
        int y = TOP - 6;
        const int row = page_ == BODY ? 51 : 58;
        for (const auto& e : Settings::entries()) {
            if (e.page != int(page_) - int(BODY)) continue;
            add(e.highest == 1 ? E::SWITCH : E::SLIDER, {LEFT, y, ROOM, row - 5}, e.label, e.about, 0).entry = &e;
            y += row;
        }
        if (page_ == SYSTEM) add(E::BUTTON, {LEFT, y + 10, ROOM, 76}, "Remettre les r\xC3\xA9glages d'origine", "Efface tous vos r\xC3\xA9glages, sur toutes les pages", 0xE777).action = DEFAULTS;
    }
    return out;
}

std::string VrMenu::about() const {
    const auto all = elements();
    return hovered_ >= 0 && hovered_ < int(all.size()) ? all[size_t(hovered_)].about : std::string();
}

VrMenu::Action VrMenu::update(const Input& in, Settings& settings) {
    if (!open_) return NOTHING;
    if (in.back) { close(); return NOTHING; }
    const int px = int(in.x * WIDTH), py = int(in.y * HEIGHT);
    const std::vector<Element> all = elements();
    int hovered = -1, part = 0;
    if (dragging_ && in.click) { hovered = hovered_; part = 2; }  // le curseur suit la main meme si elle sort de la piste
    else if (in.on_panel) for (int i = 0; i < int(all.size()); ++i) if (all[size_t(i)].box.has(px, py)) {
        hovered = i;
        const Element& e = all[size_t(i)];
        if (e.kind == Element::SLIDER) part = e.minus().has(px, py) ? -1 : e.plus().has(px, py) ? 1 : e.track().has(px, py) ? 2 : 0;
    }
    if (hovered != hovered_ || part != part_) { hovered_ = hovered; part_ = part; ++version_; }
    const bool pressed = in.click && !clicking_, held = in.click && clicking_ && repeat_at_ && in.now >= repeat_at_;
    if (!in.click) { repeat_at_ = 0; dragging_ = false; }
    clicking_ = in.click;
    if (!in.click) held_scan_ = 0;
    if (hovered < 0) return NOTHING;
    const Element& e = all[size_t(hovered)];
    if (e.kind == Element::SLIDER) {
        const Settings::Entry& entry = *e.entry;
        int& value = settings.*entry.value;
        const int before = value;
        if (part == 2 && (pressed || dragging_)) {  // glisser
            dragging_ = true;
            const double t = (std::max)(0.0, (std::min)(1.0, double(px - e.track().x - 14) / (e.track().w - 28)));
            value = entry.lowest + int(std::lround(t * (entry.highest - entry.lowest) / entry.step)) * entry.step;
            value = (std::max)(entry.lowest, (std::min)(entry.highest, value));
        } else if ((part == 1 || part == -1) && (pressed || held)) {
            settings.change(entry, part);
            repeat_at_ = in.now + (pressed ? 450 : 110);  // garder la gachette appuyee fait defiler
        }
        if (value != before) { ++version_; ++clicks_; }
        return NOTHING;
    }
    if (e.kind == Element::KEY && held && e.letter) { typed_ = e.letter; repeat_at_ = in.now + 90; return NOTHING; }
    if (!pressed) return NOTHING;
    ++clicks_;
    ++version_;
    if (e.kind == Element::KEY) {
        if (e.action == CAPITALS) { capitals_ = !capitals_; return NOTHING; }
        typed_ = e.letter;
        held_scan_ = e.scan;
        repeat_at_ = in.now + 500;
        return NOTHING;
    }
    if (e.kind == Element::SWITCH) { settings.change(*e.entry, 1); return NOTHING; }
    if (e.page >= 0) { page_ = Page(e.page); hovered_ = -1; return NOTHING; }
    if (e.action == DEFAULTS) {
        const int helped = settings.helped;
        settings = {};
        settings.helped = helped;
    } else if (!bar() && e.action != KEYS && e.action != BIG) {
        close();
    }
    return e.action;
}
