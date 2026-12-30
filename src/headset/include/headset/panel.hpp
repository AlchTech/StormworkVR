// Textes et panneaux en relief, dessines par Windows dans une texture. A appeler dans notre contexte OpenGL.
#pragma once
#include "core/camera_math.hpp"
#include "core/vr_menu.hpp"

namespace panel {
constexpr double WIDTH = 1.15;  // metres : largeur habituelle
// place : centre du panneau, +z vers le joueur ; size : sa largeur. x, y : 0..1 depuis le coin haut gauche ; faux si le rayon passe a cote.
bool hit(const cam::Mat4& place, double size, cam::Vec3 from, cam::Vec3 way, double& x, double& y, double& distance);
// Doigt contre le panneau : ou, et de combien il l'enfonce (negatif : encore devant).
bool touch(const cam::Mat4& place, double size, cam::Vec3 tip, double& x, double& y, double& depth);
void draw(const VrMenu& menu, const Settings& settings, const cam::Fov& fov, const cam::Mat4& eye, const cam::Mat4& place, double size, bool free = true);  // free : on peut le deplacer ; sinon il tient a la tablette du poignet
// Une image a plat (celle de la texture, entiere), et la tablette vue de face quand le jeu ne la dessine pas. opaque : sans transparence.
void picture(unsigned texture, const cam::Fov& fov, const cam::Mat4& eye, const cam::Mat4& place, double width, double height, double light = 1);
void slab(const cam::Fov& fov, const cam::Mat4& eye, const cam::Mat4& place, double width, double height);
// Un rond qui marque une place, a plat dans ce repere : toujours lumineux, meme a l'ombre et derriere un objet. hot : la main y est ; shown : de 0 a 1.
// Un point lumineux qui fait face a l'oeil : visee d'une arme.
void glow(const cam::Fov& fov, const cam::Mat4& eye, const cam::Vec3& at, double radius, bool red, double shown);
// L'oculaire des jumelles : tout noir autour d'un rond ; iris : tangente de son demi-angle.
void eyepiece(const cam::Fov& fov, double iris);
void ring(const cam::Fov& fov, const cam::Mat4& eye, const cam::Mat4& place, double radius, bool hot, double shown);
// Petite etiquette flottante, tournee vers l'oeil.
void label(const char* text, const cam::Fov& fov, const cam::Mat4& eye, cam::Vec3 at);
}
