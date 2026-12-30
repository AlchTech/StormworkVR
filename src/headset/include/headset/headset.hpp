// Un casque, reel ou simule. Le reste du programme ne sait pas lequel il utilise.
// Toutes les methodes s'appellent sur le thread de rendu du jeu ; elles levent std::runtime_error en cas d'echec.
#pragma once
#include "core/image_size.hpp"
#include "core/hand.hpp"
#include "core/log.hpp"
#include <windows.h>
#include <functional>
#include <memory>
#include <string>

class Headset {
public:
    struct Eye { cam::Fov fov; cam::Mat4 pose; };             // dans l'espace de reference du casque
    struct Frame { Eye eyes[2]; hand::Pair hands; bool floor_known = false; double floor = 0; bool recentred = false; };  // floor : hauteur du vrai sol ; recentred : le joueur vient de recentrer par le menu du casque
    enum Layer { SCREEN, WINDOW, SCENE };                     // ecran virtuel ; le meme avec une image par oeil ; ou deux vues en relief
    struct Board { cam::Mat4 place; double shape = 1.78; };   // l'ecran virtuel : son centre, face a l'utilisateur, et largeur sur hauteur
    using Overlay = std::function<void()>;                    // dessine par-dessus l'image copiee
    static constexpr double SCREEN_WIDTH = 3, SCREEN_DISTANCE = 2;  // ecran virtuel, en metres

    bool tracked_fingers = false;                             // avec les manettes : doigts vus par le casque plutot que main posee dessus
    std::wstring photo;                                       // debut du nom des deux images a enregistrer ; vide : aucune

    virtual ~Headset() = default;
    virtual void prepare(HDC dc, int width, int height) = 0;  // une fois, contexte du jeu actif
    virtual void connect(HDC dc, int sharp, Log log) = 0;       // sharp : finesse de l'image, voir core/image_size
    virtual ImageSize image() const { return {}; }             // la taille que le jeu doit dessiner ; nulle : la sienne
    virtual bool available() { return true; }                 // le logiciel du casque tourne-t-il ?
    virtual void disconnect(HDC dc) = 0;
    virtual bool connected() const = 0;
    // Nouvelle image. Faux : rien a dessiner pour le casque (pose, en veille, pas encore pret).
    virtual bool begin(HDC dc, bool in_menu, Frame& frame, Log log) = 0;
    virtual void over_window(HDC dc, const Overlay& overlay) = 0;  // par-dessus l'image du jeu a l'ecran, sans casque
    // Copie l'image que le jeu vient de dessiner.
    virtual void take(HDC dc, int eye, Layer layer, const Overlay& overlay) = 0;
    virtual void finish(HDC dc, Layer layer, const Board& board) = 0;
    // Le jeu ne suit pas la frequence du casque : passer a la suivante, plus basse.
    virtual void slow_down(double measured, Log log) = 0;
    virtual double refresh_rate() = 0;                        // 0 : inconnue
    virtual void vibrate(int, float, float = 0, float = 0.02f) {}  // main, force de 0 a 1, hertz (0 : au choix de la manette), secondes ; rien a mains nues
};

std::unique_ptr<Headset> make_openxr_headset();
// Sans casque : tetes fictives ou pilotees, images ecrites dans <prefix>-*.bmp.
struct SimulatedPose {
    struct Hand { double yaw, pitch; cam::Vec3 at; double wrist = 0; float squeeze = 0, trigger = 0, stick_x = 0, stick_y = 0; bool menu = false, high = false, low = false, stick_click = false, lost = false; };  // radians, metres depuis les yeux ; lost : le casque ne la voit plus
    double yaw = 0, pitch = 0;            // tete, en radians
    cam::Vec3 place;                      // le joueur s'est deplace dans sa piece : tete et mains avec
    bool driven = false;                  // poses demandees plutot que la ronde habituelle
    int fits = 0;                         // la fenetre du jeu prend la forme d'un oeil, comme au casque ; le reglage « finesse », plus un ; 0 : non
    std::wstring photo;                   // nom de l'image a prendre
    Hand hands[2] = {{-0.05, 0.08, {-0.18, -0.2, -0.47}}, {0.05, 0.08, {0.18, -0.2, -0.47}}};
    int side = 1;                         // main a laquelle les ordres s'adressent
};
std::unique_ptr<Headset> make_simulated_headset(const std::wstring& prefix, SimulatedPose& pose);
