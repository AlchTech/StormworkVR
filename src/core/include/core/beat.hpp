// Le rythme du jeu. Il se croit a 60 calculs par seconde, mais en fait un toutes les 16 ms : 62,5 (releve du 25/12, au centieme pres). Son
// temps va donc 4 % plus vite que le notre : un bateau qu'il dit a 14,80 m/s en parcourt 15,42 a notre montre.
#pragma once
namespace beat {
constexpr double STEP = 1 / 60.0;       // duree d'un calcul, dans le temps du jeu : une vitesse du jeu fois STEP donne le chemin fait en un calcul
constexpr double EVERY = 0.016;         // la meme, a notre montre
constexpr double FAST = STEP / EVERY;   // une vitesse mesuree a notre montre, divisee par FAST, est celle du jeu
}
