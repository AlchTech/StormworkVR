// Relief : le jeu dessine l'oeil gauche avec notre camera, puis ses commandes OpenGL
// enregistrees sont rejouees pour l'oeil droit. Meme instant, meme scene, deux points de vue.
#pragma once
#include "core/avatar.hpp"
#include "core/camera_math.hpp"
#include "core/camera_source.hpp"
#include "core/figure.hpp"
#include "core/log.hpp"
#include "core/moving_parts.hpp"
#include "core/object_carrier.hpp"
#include "core/places.hpp"
#include "core/solid.hpp"
#include <string>
#include <vector>

namespace stereo {
constexpr double GLASS = 3;  // largeur de l'ecran virtuel, en metres : celle de Headset::SCREEN_WIDTH
struct View { cam::Fov fov; cam::Mat4 pose; };  // pose de l'oeil par rapport a la tete au repos

// Sur le thread de rendu, contexte du jeu actif. source doit rester valide.
bool install(CameraSource& source, Log log);
// Debut d'une image du jeu. La camera du jeu est remplacee jusqu'a end().
// apart : 0, deux yeux dans le monde ; sinon le jeu garde sa camera, vue comme a travers la vitre d'un ecran, et les yeux s'en ecartent de tant de metres.
void begin(const View views[2], int window_width, int window_height, double apart = 0);
bool has_scene();     // la camera principale a-t-elle ete vue dans cette image ?
bool replay_right();  // redessine l'image pour l'oeil droit ; faux si impossible
void end(Log log);

// Points (repere de la tete au repos) dont on veut connaitre la distance au decor. A donner apres begin().
void probe(const std::vector<cam::Vec3>& points);
void read_depth();    // apres l'oeil gauche, avant replay_right()
// Reponse, quelques images plus tard : distance oeil-decor moins distance oeil-point. Faux si rien de neuf.
bool probed(std::vector<cam::Vec3>& points, std::vector<double>& clearance);

// Poignees et boutons du jeu. load_parts : dossier rom/meshes, apres install().
size_t load_parts(const std::wstring& models);
const std::vector<parts::Visible>& visible_parts();         // a portee de main, dans l'image precedente
void move_parts(const std::vector<parts::Motion>& motions); // deplacements a montrer
// Equipement du personnage, d'apres son inventaire : cache la ou le jeu le dessine, montre ou on le demande.
const parts::Model* equipment(int id, bool lying = false);  // modele de ce numero : en main, ou pose dans le monde ; nul : inconnu
struct Shown { const parts::Model* model = nullptr; cam::Mat4 place; };  // repere de la tete au repos
// owned : tout ce qu'il porte, tel qu'en main ; active : ce qu'il tient, et ou le montrer (model nul : nulle part) ; others : le reste.
void wear(const std::vector<const parts::Model*>& owned, const Shown& active, const std::vector<Shown>& others);
// Corps du joueur : ou sont sa tete et ses mains. shown faux : le cacher.
void dress(const avatar::Wish& body);
// Le corps visible tel que dress vient de le poser, et ses anneaux. Nul : pas de corps a l'image.
const avatar::Body* dressed();
const figure::Bones* dressed_bones();
// Essais : la pose du jeu et la demande du joueur, au format que lit tests/avatar_tests.cpp.
std::string body_record();
const avatar::Stand& stand();  // ses pieds, dans cette meme image
// L'affichage du jeu sur une tablette au poignet : voir SceneCamera::Wrist. notices : combien d'elements elle a a montrer.
void wrist(bool on, bool read, bool tags, const cam::Mat4& place);
int notices();
// Un ecran du jeu (pause, fenetre d'un pave) ouvert en pleine partie : ou le poser, dans le repere de la tete au repos ; half : sa demi-largeur.
struct Screen { bool on = false, hidden = false; cam::Mat4 place; double half = 1; };
void show_interface(const Screen& screen);
// Une vitre, et ou la main la vise (de -1 a 1) : combien d'elements de l'interface du jeu entouraient ce point a l'image d'avant. Une liste en a
// seize et plus ; la vue de l'etabli, six au plus, des aides invisibles.
int crowd(double x, double y);
// Essais : ce que le jeu a mis dans son interface a l'image d'avant, un element par ligne : place et taille, de -1 a 1.
std::string list_interface();
bool shows_hand(int hand);   // cette main du personnage est-elle dans l'image ? Sinon, dessiner la notre
// Objet du decor pris par cette main : dessine dans la main aussitot. carrying : le jeu le porte vraiment ;
// missed : il ne l'a pas pris, l'objet est revenu a sa place.
void hold_object(int hand, const ObjectCarrier::Hold& hold);
void pass_object(int from, int to, const cam::Mat4& grip);
bool carrying(int hand);
bool missed(int hand);
const ObjectCarrier& carried();

// Vraie geometrie a moins de 35 cm de ces points (repere de la tete au repos), dans l'image precedente.
void feel(const std::vector<cam::Vec3>& points);
const std::vector<solid::Thing>& surroundings();
// Interrupteurs et echelles du monde pres de nous, lus en arriere-plan dans ce dossier (rom/data/tiles). Nul tant que ce n'est pas pret.
void load_places(const std::wstring& tiles, Log log);
const places::Map* world_places();
const CameraSource::Standing& shown_standing();  // place du personnage et avance de la vue quand cette geometrie a ete dessinee

// Ou un rayon (origine et direction dans le repere de la tete au repos) touche le panneau d'interface.
// x, y de -1 a 1. Faux s'il le manque ou s'il n'y a pas de scene.
bool panel_hit(cam::Vec3 origin, cam::Vec3 direction, double& x, double& y, double& distance);
}  // namespace stereo
