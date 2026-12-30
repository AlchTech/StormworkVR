// Le jeu fond les pieces fixes d'un vehicule en un seul modele. Retrouver l'une d'elles dedans (une barre de bateau) :
// ses triangles y sont a la suite, dans le meme ordre, un sommet par coin, tournes et deplaces ensemble.
#pragma once
#include "core/moving_parts.hpp"
#include <vector>

namespace parts {
struct Embedded { const Model* model = nullptr; unsigned first = 0; cam::Mat4 place; };  // first : premier sommet
std::vector<Embedded> find_embedded(const std::vector<float>& xyz, const std::vector<const Model*>& wanted);
// Parmi ces triangles, ceux de cette partie mobile : premier indice et nombre, par plages.
std::vector<std::pair<unsigned, unsigned>> moving_runs(const std::vector<unsigned>& indices, const Embedded& found, size_t part = 0);
}
