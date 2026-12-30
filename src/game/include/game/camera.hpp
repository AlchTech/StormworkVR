// Camera de Stormworks : la retrouver, l'orienter comme la tete, et savoir ce que le jeu voulait.
// Le jeu ecarte les objets que sa camera ne voit pas : sans cela, il en manque au casque.
#pragma once
#include "core/camera_source.hpp"
#include "core/lean.hpp"
#include "core/log.hpp"
#include "core/steady_eyes.hpp"
#include "core/stride.hpp"
#include "core/view_lead.hpp"

namespace game_camera {
// Cherche la fonction par la forme de son code ; ne touche a rien si elle n'est pas reconnue.
bool install(Log log);
// A chaque image : tete et champ a couvrir. window_aspect : proportions que le jeu demande.
// menu : menu, carte ou editeur ; l'interface se place alors la ou le personnage regarde. keep_view : sans tourner la vue.
void set_head(const cam::Mat4& head, double tangent, double window_aspect, bool menu, bool keep_view);
void disable();
void leave_alone();  // un ecran du jeu vu a travers une vitre : sa camera reste la sienne, et ce que la souris vise aussi
// Note au journal les cameras du jeu jamais vues, et alerte si aucune n'est reconnue pendant une scene 3D.
void describe(bool scene_shown, Log log);
// Derniere camera du personnage, telle que le jeu l'a voulue.
bool player(cam::GameCamera& base);
// Ou sont les yeux du personnage par rapport a notre point de vue, dans le repere de la tete au repos :
// c'est de la que part le viseur du jeu.
cam::Vec3 player_eyes();
cam::Vec3 from_rest(cam::Vec3 rest, bool turning = false);  // l'inverse ; turning : un axe de rotation (le monde du jeu est un reflet)
cam::Vec3 to_rest(cam::Vec3 world);  // direction ou deplacement du monde, dans le repere de la tete au repos
bool steep();  // elle penche fortement (avion, chavirage)
// Garder la vue sur un cap du monde (radians, 0 = +z) quand la main oriente le personnage. lead : vue en avance sur le
// personnage, dans le repere de la tete au repos (echelle).
void set_anchor(bool on, double yaw, const ViewLead& lead = {});
void lean_with_seat(bool on);  // assis, pencher avec le vehicule ; sinon garder l'horizon droit
// Il marche : la vue avance d'un pas regulier (voir Footfall). walk_ahead : de combien elle le devance, dans le monde.
// Essais : noter dans ce fichier chaque demande du jeu, telle que SteadyEyes la recoit (18 nombres), pour la rejouer hors du jeu ; rien : arreter.
void record(const wchar_t* file);
void walk(bool on, cam::Vec3 speed, cam::Vec3 ground, bool tied);  // tied : il nage ou se tient, la vue ne le devance pas
cam::Vec3 walk_ahead();
void lend(cam::Vec3 world);  // voir Footfall::lend
CameraSource& source();
}
