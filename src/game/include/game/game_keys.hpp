// Touches du jeu, lues dans sa memoire : le joueur a pu choisir les siennes, et il faut envoyer celles-la.
// Stormworks sait aussi marcher a 1 m/s (« action_walk »), mais ne donne aucune touche a cette commande. On lui en donne une, en
// memoire seulement : les reglages du joueur ne changent pas, et son fichier non plus.
#pragma once
#include "core/log.hpp"

namespace game_keys {
constexpr unsigned WALK_SCAN = 0x15D;  // touche « menu », a droite de la barre d'espace : le jeu ne s'en sert pas
// Rang dans la table du jeu, le meme que dans son fichier de reglages (« keybindings »), a partir de « action_up ».
enum Action { UP, DOWN, LEFT, RIGHT, CROUCH, JUMP, SPRINT, WALK, HAND_LEFT, HAND_RIGHT, SECOND_USE = 11, SEAT = 15, THROTTLE_UP = 25, THROTTLE_DOWN, PEDAL_LEFT, PEDAL_RIGHT, TRIGGER = 36, HOTKEY_1, BENCH = 105 };  // BENCH : les treize touches de l'etabli, dans l'ordre de Workshop::Key a peu pres
bool ready(Log log);                            // a appeler sur le fil du jeu ; faux : le personnage ne sait que courir
unsigned scan(Action action, unsigned usual);   // touche choisie pour cette commande ; usual : celle d'origine
}
