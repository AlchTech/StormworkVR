// Dessine les mains et le rayon par-dessus l'image d'un oeil, dans notre contexte OpenGL.
#pragma once
#include "core/hand.hpp"
#include <vector>

namespace hand_model {
struct Ray { int hand = -1; double length = 0; bool dot_only = false; };  // hand < 0 : pas de rayon
// solids : triangles autour des mains (9 nombres chacun, espace du casque) ; ils cachent ce qui passe derriere eux.
void draw(const hand::Pair& state, const cam::Fov& fov, const cam::Mat4& eye_pose, const Ray& ray, const std::vector<float>& solids);
}
