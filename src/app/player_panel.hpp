// La tablette du joueur : ses menus, son clavier et les ecrans du jeu (carte, pause), a plat sur l'avant-bras gauche. En grand devant soi si
// le joueur l'a demande, ou s'il n'y a pas de tablette (main gauche hors de vue, ecran d'accueil). Et les conseils pres des mains.
#pragma once
#include "core/vr_menu.hpp"
#include "headset/headset.hpp"
#include <windows.h>
#include <string>

class PlayerPanel {
public:
    Settings settings;
    struct Input {
        const Headset::Frame& frame;
        cam::Mat4 origin;          // tete au repos, dans l'espace du casque
        bool on_screen = false;    // accueil, atelier : l'image est un ecran virtuel, tout s'y dessine a plat
        bool dot = false;          // ou la main vise cet ecran, de -1 a 1
        double dot_x = 0, dot_y = 0, aspect = 1;
        bool playing = false;
        bool at_helm = false;      // proposer les touches du poste
        bool bench = false;        // l'etabli du jeu est ouvert
        bool keypad = false;       // un pave numerique vient d'etre ouvert : montrer le clavier
        bool tablet = false;       // la tablette est la, a sa place
        cam::Mat4 place;           // son ecran, dans l'espace du casque : x vers la main, y en haut, z vers l'oeil
        bool reading = false;      // et le joueur la regarde
        bool game = false;         // un ecran du jeu est ouvert en pleine partie : carte, pause, fenetre d'un pave
        bool ours = false;         // ouvert par nos commandes : baisser le bras le ferme
        unsigned long long now = 0;
    };
    void load(const std::wstring& file);         // reglages gardes d'une partie a l'autre
    VrMenu::Action update(const Input& input);   // a chaque image, mains a leur place definitive
    void carry(const cam::Mat4& place);          // la tablette a encore bouge : la suivre jusqu'a l'image

    bool open() const { return menu_.open(); }
    bool full() const { return open() && !menu_.light(); }
    // Une main est prise par un menu : le grand toujours, un petit seulement quand on le vise ou le touche, et sans les boutons.
    bool busy() const { return full() || on_panel_; }
    bool in_front() const { return near_; }      // la main droite est contre la tablette : la dessiner par-dessus
    char typed() { return keys_.typed(); }                 // caractere tape
    unsigned pressed_key() const { return keys_.open() && keys_.pressed_key() ? keys_.pressed_key() : menu_.pressed_key(); }  // touche tenue
    void show(VrMenu::Page page);
    void close() { menu_.close(); keys_.close(); }
    unsigned long long reminder_until = 0;       // rappeler ou sont les menus
    int hand() const { return hand_; }           // celle qui vise le panneau
    double distance() const { return distance_; }  // 0 : le doigt touche, pas de rayon
    float buzz(int& hand) { const float b = buzz_; hand = buzz_hand_; buzz_ = 0; return b; }  // vibration a donner a cette main
    void silence(hand::Pair& commands) const;    // tant qu'un menu est ouvert, et jusqu'au relachement des boutons, le jeu n'en recoit aucun

    double width() const { return wide_; }       // de l'ecran de la tablette, en metres : elle grandit quand elle s'ouvre
    // L'ecran du jeu : ou le montrer (espace du casque), et ou une main le vise. shown faux : un menu le couvre.
    struct Screen { bool on = false, shown = false, held = false; cam::Mat4 place; double width = 0, height = 0; } screen;  // held : sur la tablette
    struct Spot { bool on = false, touched = false, pressed = false; double x = 0, y = 0, distance = 0; } spot;             // x, y de -1 a 1 ; pressed : du doigt

    void draw(const cam::Fov& fov, const cam::Mat4& eye) const;
    void draw_on_screen() const;
    void hints(const Headset::Frame& frame, const HintState (&states)[2], unsigned long long now);  // a chaque image
    void draw_hints(const cam::Fov& fov, const cam::Mat4& eye) const;
    static constexpr double CLOSED = 0.120, OPENED = 0.240, SHAPE = double(VrMenu::HEIGHT) / VrMenu::WIDTH;  // metres : au repos, ouverte ; hauteur sur largeur
private:
    struct Surface { cam::Mat4 place; double size = 1; bool shown = false; };
    void save();
    void buzz(float strength, int hand = 1) { buzz_ = strength; buzz_hand_ = hand; }
    void lay_out(const Input& in);
    void on_tablet(const cam::Mat4& place);
    void in_front_of(const Input& in, bool fresh);
    void move_panel(const hand::Hand& hand, const cam::Mat4& head, bool on_header);
    bool held() const { return !free_; }         // tout est sur la tablette

    std::wstring file_;
    std::string saved_;
    VrMenu menu_, bar_, keys_;
    Surface menu_at_, bar_at_, keys_at_;
    cam::Mat4 origin_;
    double aspect_ = 1, distance_ = 1.5, wide_ = CLOSED;
    int hand_ = 1, buzz_hand_ = 1;
    float buzz_ = 0;
    bool free_ = true, was_free_ = false, big_ = false, forced_ = false, was_on_screen_ = false;  // big_ : agrandi par le joueur, jusqu'a ce qu'il ferme ; forced_ : cette page-ci en grand, la premiere fois
    bool on_panel_ = false, near_ = false, waiting_ = false, long_done_ = false;
    bool keypad_was_ = false, was_playing_ = false, game_was_ = false, menu_was_ = false;
    bool menu_put_ = false, keys_put_ = false, game_put_ = false;  // en grand : deja poses devant soi
    bool moving_ = false, was_squeezing_ = false;  // menu en grand, tenu par son bandeau
    double held_at_ = 1;
    cam::Vec3 grabbed_;                          // du point tenu au centre du panneau
    const void* finger_on_ = nullptr;            // ce que le doigt touche, et de combien il l'enfonce
    double finger_ = -1;
    unsigned long long menu_since_ = 0, y_since_ = 0, last_ = 0, there_at_ = 0, read_at_ = 0, opened_at_ = 0;
    bool looked_ = false, calling_ = false;      // regardee depuis l'ouverture ; sinon le dire
    struct Hint { std::string text; cam::Vec3 at; int holding = 0; unsigned long long since = 0; } hints_[2];
};
