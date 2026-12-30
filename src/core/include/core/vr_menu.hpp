// Pages de la tablette du joueur : accueil, reglages, aide, clavier, et ses barres de boutons. Calcul pur : recoit le pointeur, rend ce
// qu'il faut dessiner.
#pragma once
#include "core/settings.hpp"
#include <string>
#include <vector>

// Conseil a afficher pres d'une main ; nul : rien a dire.
struct HintState { bool bare = false, touching = false, item = false, object = false, menu = false, ladder = false, helm = false, key = false; const char* place = nullptr; const char* gear = nullptr; const char* use = nullptr; bool behind = false, stick = false; unsigned long long since = 0; bool below = false; const char* post = nullptr; };  // post : ce que fait le stick de cette main, au poste ou l'on vient de s'asseoir ;  // gear : place de l'equipement sous la main ; use : a quoi sert celui qu'elle tient ; behind : derriere nous, le dire devant ;  // below : l'ecrire sous la main, une arme se vise par-dessus ;  // place : ce que fait l'interrupteur mural a portee  // since : ms depuis la prise
const char* hint(const HintState& state);

class VrMenu {
public:
    static constexpr int WIDTH = 1200, HEIGHT = 800, HEADER = 88, SIDE = 250, FOOTER = 728;  // pixels, partages avec le dessin
    enum Page { HOME, BODY, COMFORT, SYSTEM, CONTROLS, GESTURES, PAGES, KEYBOARD = PAGES, SEAT, GAME, DOCK };  // sans onglet : clavier, touches du poste, barre sous un ecran du jeu, tablette au repos
    enum Action { NOTHING, CAPITALS, RESUME, RECENTER, PHOTO, DEFAULTS, LEAVE_VR, MAP, PAUSE, SHUT, KEYS, BIG, MENU, SEAT_KEYS };  // MAP, PAUSE, SHUT : ouvrir la carte, le menu du jeu, les fermer ; BIG : agrandir, ou revenir au bras
    static constexpr unsigned GAS_UP = 0x148, GAS_DOWN = 0x150;  // touches des gaz a l'origine ; envoyees selon le choix du joueur
    static constexpr int BAR = 632, REST = 540;     // pixels : en haut de la barre sous un ecran du jeu, et de celle de la tablette au repos
    struct Box { int x = 0, y = 0, w = 0, h = 0; bool has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; } };
    // Tout ce qui se clique. La liste sert a la fois a reagir et a dessiner.
    struct Element {
        enum Kind { TAB, TILE, SLIDER, SWITCH, BUTTON, CLOSE, KEY, ICON } kind = BUTTON;
        Box box;
        std::string label, about;
        wchar_t icon = 0;                       // police d'icones de Windows
        const Settings::Entry* entry = nullptr;
        Action action = NOTHING;
        int page = -1;                          // page a ouvrir
        char letter = 0;                        // touche : caractere a ecrire
        unsigned scan = 0;                      // ou touche du clavier, reperee par sa place, tenue tant qu'on appuie
        Box minus() const { return {box.x + 370, box.y + 8, 66, box.h - 16}; }
        Box track() const { return {box.x + 448, box.y + 8, 262, box.h - 16}; }
        Box plus() const { return {box.x + 836, box.y + 8, 66, box.h - 16}; }
    };
    struct Input { bool on_panel = false; double x = 0, y = 0; bool click = false; bool back = false; unsigned long long now = 0; };  // x, y : 0..1 depuis le coin haut gauche

    bool open() const { return open_; }
    void show(Page page) { open_ = true; page_ = page; ++version_; clicking_ = true; hovered_ = -1; }
    void close() { open_ = false; held_scan_ = 0; }  // la touche du panneau ne reste pas enfoncee pour sa prochaine ouverture
    Action update(const Input& input, Settings& settings);

    Page page() const { return page_; }
    std::vector<Element> elements() const;
    int hovered() const { return hovered_; }    // rang de l'element, -1 : aucun
    int part() const { return part_; }          // curseur : -1 moins, 1 plus, 2 piste
    int version() const { return version_; }    // change des qu'il faut redessiner
    int clicks() const { return clicks_; }
    // Clavier et touches du poste : petits, et le jeu reste utilisable autour.
    bool light() const { return page_ >= PAGES; }
    bool bar() const { return page_ == GAME || page_ == DOCK; }
    int top() const { return page_ == GAME ? BAR : page_ == DOCK ? REST : 0; }          // hauteur occupee, en pixels
    int bottom() const { return light() && !bar() ? 480 : HEIGHT; }
    bool at_bench = false;                      // l'etabli du jeu est ouvert : la page des boutons montre les siens
    bool at_seat = false;                       // assis a un poste : la tablette propose ses touches
    char typed() { const char c = typed_; typed_ = 0; return c; }  // caractere tape depuis la derniere fois
    unsigned pressed_key() const { return open_ && clicking_ ? held_scan_ : 0; }
    std::string about() const;                  // explication de ce qui est vise
private:
    bool open_ = false, clicking_ = false, dragging_ = false;
    Page page_ = HOME;
    int hovered_ = -1, part_ = 0, version_ = 0, clicks_ = 0;
    unsigned long long repeat_at_ = 0;
    char typed_ = 0;
    unsigned held_scan_ = 0;
    bool capitals_ = false;
};
