// Porter un objet du jeu a la main. Le jeu, lui, le tient a deux metres des yeux, puis le laisse tomber la-bas. Ici, on donne
// directement a son corps physique la vitesse de la main, comme Half-Life: Alyx : il suit, bute contre les murs et les tables,
// et une fois lache il tombe ou on l'a laisse, avec l'elan de la main. Aucune touche du jeu.
#pragma once
#include "core/camera_math.hpp"
#include "core/log.hpp"

namespace held_objects {
bool find(const double at[3]);                         // un objet que l'on sait porter est-il dessine la (monde, a 1000 m pres) ?
bool take(int hand, const double at[3]);
bool holding(int hand);
void pass(int from, int to);                           // d'une main a l'autre, sans le lacher
// Vitesses voulues, dans le monde. Faux : l'objet a disparu.
bool push(int hand, cam::Vec3 speed, cam::Vec3 spin);
void drop(int hand);
// A chaque image. Tenu contre soi, un objet lourd pousserait le personnage : en main, il traverse son corps, et lui seul. Lache,
// il redevient solide des qu'il ne le touche plus. me : place du personnage dans le monde.
void tend(cam::Vec3 me);
}
