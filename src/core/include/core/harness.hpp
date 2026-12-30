// Ce qui se tient en main ou s'attache au bras, dans le format des modeles du jeu : le sac ouvert et la tablette.
// Ceinture, etuis et sac sur le dos sont cousus sur le corps (figure.hpp).
#pragma once
#include "core/moving_parts.hpp"

namespace harness {
const parts::Model& bag();                          // le sac tenu, ouvert sur ses huit compartiments, dans son repere (Pack::bag_place)
const parts::Model& tablet();                       // la tablette du poignet : ecran de 1 m sur 2/3 face a z, haut vers y ; a mettre a sa taille
const parts::Model& straps();                       // ses deux sangles, autour de l'avant-bras le long de x
}
