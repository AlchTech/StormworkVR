// Ou est le corps du personnage, d'apres le jeu lui-meme. La camera, elle, est portee par sa tete, que l'animation tourne et
// penche avec retard des que le regard change : s'y fier secoue la vue de 10 cm a chaque mouvement de tete.
#pragma once
#include "core/camera_math.hpp"
#include "core/item_hands.hpp"
#include "core/posture.hpp"
#include "core/log.hpp"

namespace game_body {
// Centre du corps dans le monde, au dernier calcul du jeu ; son axe vertical ; hauteur des yeux au-dessus de lui, a pied (0 sinon).
struct Body { cam::Vec3 at, up, speed; Posture posture = Posture::UNKNOWN; double eyes = 0; };
// eyes : camera du jeu, pour reconnaitre celui du joueur parmi les autres personnages.
// Faux : inconnu, garder le calcul d'apres la tete. Toujours sur le fil qui calcule la camera.
bool read(cam::Vec3 eyes, Body& body);
// Donner une vitesse au personnage, dans le monde ; a chaque image tant qu'il faut. flat : laisser la hauteur au jeu, qui calcule sur un
// autre fil ; la relire puis la reecrire effacait parfois un saut.
// lean : sur quoi il s'appuie pour cela ; le bateau recoit alors la poussee opposee (core/recoil). Nul : rien, dans l'eau ou en l'air.
struct Lean { bool feet = true; cam::Vec3 from, speed; };  // par les pieds, ou en ce point depuis le centre du corps ; vitesse de l'appui
bool push(cam::Vec3 speed, bool flat = false, const Lean* lean = nullptr);
// Vitesse exacte de ce qui porte ce point, donne depuis le centre du corps ; about : a peu pres. Faux : terre ferme, ou rien de sur.
bool carried(cam::Vec3 from, cam::Vec3 about, cam::Vec3& exact);
// Ou il est et a quelle vitesse, a l'instant meme ; Standing, elle, date de l'image dessinee.
struct Now { cam::Vec3 at, speed; Posture posture = Posture::UNKNOWN; };
bool now(Now& now);
void menu(bool open);                                // un menu du jeu est ouvert : la camera n'est peut-etre plus dans ses yeux
void headroom(double eyes);                          // accroupi : hauteur des yeux que permet ce qui est au-dessus, depuis le centre du corps
bool obeys(unsigned& keys, bool& crouched);           // commandes que le jeu croit tenues (0x10 sauter, 0x20 s'accroupir, 0x40 Alt) ; accroupi, meme de lui-meme faute de place
Inventory inventory();                               // ce qu'il porte ; known faux : pas trouve
void tell(Log log);                                  // ce qui a ete trouve, une fois
}
