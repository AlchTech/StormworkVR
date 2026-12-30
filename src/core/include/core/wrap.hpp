// Main refermee sur ce qu'elle tient. Comme dans les kits VR courants (voir docs/architecture.md) : la paume vient sur
// la barre et s'aligne avec elle, puis chaque doigt se replie jusqu'au contact. Calcul pur.
#pragma once
#include "core/gestures.hpp"
#include "core/hand.hpp"
#include "core/solid.hpp"
#include <vector>

namespace enfold {
struct Bar { bool found = false; cam::Vec3 center, axis; double thickness = 0; };
// La surface touchee en point est-elle celle d'une barre ? from : la main. Triangles et resultat : meme repere.
Bar bar_at(const std::vector<solid::Triangle>& near, cam::Vec3 point, cam::Vec3 from);
// La barre fixe la plus proche de la paume : barreau, rambarde, bord mince. Elle attire la main, meme si un mur est plus pres.
// fixed : petits objets que le jeu a refuse de laisser prendre (barre d'un petit vehicule) ; on s'y accroche.
solid::Touch nearest_bar(const std::vector<solid::Thing>& things, cam::Vec3 palm, double reach, const std::vector<unsigned>& fixed = {});
// Reperes de la tete au repos : le joueur est a l'origine. Cette prise est-elle sur une echelle ? Une echelle a un autre barreau horizontal 15 a 45 cm plus haut ou plus bas.
struct Ladder { bool found = false, top = false; cam::Vec3 into; int steps = 0; };  // steps : barreaux a pas egal ; top : aucun barreau au-dessus ; into : droit devant elle, a plat
Ladder ladder_at(const std::vector<solid::Thing>& things, cam::Vec3 point);
// Prise en main (repere grip d'OpenXR : -z sort du poing cote pouce) amenee sur la barre, tournee le moins possible.
cam::Mat4 onto(const Bar& bar, const cam::Mat4& grip);
// Repli de chaque doigt, de 0 a 1 : pouce, index, majeur, annulaire, auriculaire. Tout au repli maximal si rien ne l'arrete.
struct Bends { gestures::Curls curls; void all(float bend) { for (auto& finger : curls.at) for (float& joint : finger) joint = bend; } };  // chaque phalange s'arrete a son tour
// bar : une barre au creux de la paume ; sinon les doigts peuvent rester droits, a plat sur un livre.
Bends close_on(const std::vector<solid::Triangle>& near, const cam::Mat4& grip, bool left, bool bar = true);
// Main ouverte posee sur une surface : chaque doigt s'etend ou se plie pour la toucher du bout. Faux : aucune a portee.
bool rest_on(const std::vector<solid::Triangle>& near, const cam::Mat4& grip, bool left, Bends& bends);
// Triangles d'un objet a moins de radius d'un point, dans le repere commun.
std::vector<solid::Triangle> around(const solid::Thing& thing, cam::Vec3 point, double radius, size_t most = 600);
cam::Mat4 blend(const cam::Mat4& a, const cam::Mat4& b, double t);
}
