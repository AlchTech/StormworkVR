// Trouver comment une main tient un objet quelconque : livre, lampe, tasse, bord d'une table. Chercher, autour de la pose reelle,
// celle ou la paume, les doigts et le pouce touchent le mieux sa surface, de part et d'autre (« GraspIt! », Miller et Allen, 2004 :
// essayer beaucoup de poses, fermer les doigts jusqu'au contact, garder la meilleure). Calcul pur.
#pragma once
#include "core/wrap.hpp"

namespace enfold {
constexpr double FIT_AROUND = 0.24;  // metres de surface a donner autour du point touche : la main entiere, dans tous les sens
struct Fitted { bool found = false, clasped = false; cam::Mat4 grip; Bends bends; double score = 0; };  // clasped : pouce et doigts de part et d'autre
// near : triangles autour du point touche ; grip : la main reelle. Meme repere, main non refletee.
Fitted fit(const std::vector<solid::Triangle>& near, cam::Vec3 touched, const cam::Mat4& grip, bool left);
}
