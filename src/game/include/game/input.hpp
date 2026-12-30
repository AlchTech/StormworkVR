// Commandes de Stormworks : manette Xbox virtuelle en partie, souris et clavier virtuels.
#pragma once
#include <string>
#include "core/aiming.hpp"
#include "core/log.hpp"
#include "core/workshop.hpp"
#include <windows.h>

namespace game_input {
constexpr unsigned LONG_PRESS = 500;  // ms, bouton menu
// Branche la manette virtuelle : le jeu la voit comme une manette Xbox ordinaire.
void install(Log log);
// Le jeu laisse-t-il la souris libre (menu, carte, inventaire) ?
bool menu_open(HWND window, Log log);
// pointer_valid : la main droite vise l'interface en (x, y), de -1 a 1.
// aim : visee par la main (sticks corriges, saisie).
void update(HWND window, const hand::Pair& state, bool menu, bool pointer_valid, double x, double y, const Aiming::Output& aim, Log log);
void build(HWND window, const Workshop::Output* wanted);  // l'etabli du jeu, avant update ; nul : il est ferme
// Depuis la tablette : ouvrir la carte, le menu du jeu ; refermer ce qui est ouvert. ours : ouvert par nous, tablette ou manette.
void ask_map();
void ask_pause();
void ask_shut();
bool ours();
bool pedals_grab();  // le joueur a donne au palonnier les touches qui prennent les objets
std::string held();  // commandes du jeu tenues en ce moment, pour le journal
void release();  // tout relacher (casque pose, VR arretee)

// Souris et clavier virtuels : ils n'agissent que sur le jeu, meme s'il n'est pas au premier plan.
void wheel(HWND window, int notches);
// Passer a l'equipement suivant (1) ou precedent (-1) et utiliser celui qui est tenu (clic gauche).
// drop : le lacher.
void use_item(HWND window, int turn, bool use, bool drop);
void look(HWND window, int dx, int dy);           // tourner la tete du personnage
void point(HWND window, int x, int y);            // placer le curseur dans un menu
void button(HWND window, bool down);
void key(HWND window, unsigned scan, bool down);  // touche reperee par sa place sur le clavier
std::string sent();                                // essais : touches envoyees depuis le dernier appel, + enfoncee, - relachee
void type(HWND window, char letter);               // ecrire dans un champ du jeu
void hold_key(HWND window, unsigned scan);         // tenir cette touche ; 0 : la relacher
void keep_awake(HWND window, bool on);             // VR en cours : le jeu se croit au premier plan
// Donner a la fenetre du jeu cette taille d'image, meme plus haute que l'ecran ; lui rendre la sienne. Faux : plein ecran, on n'y touche pas.
bool fit(HWND window, int width, int height);
void unfit(HWND window);
void try_pad(bool on);                            // essais : manette virtuelle plutot que clavier
void isolate();                                   // essais sans joueur : ne jamais toucher a la vraie souris
}
