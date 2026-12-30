// Ce que disent les pages d'aide de la tablette : les boutons des manettes, et les gestes. Ce fichier est en UTF-8.
#pragma once

namespace help {
struct Line { const char* what; const char* how; };
inline constexpr Line LEFT[8] = {{"Gâchette", "utiliser l'objet"}, {"Poignée", "saisir, lâcher"}, {"Stick", "marcher"}, {"Clic stick", "courir"}, {"X", "siège ; ou fermer"}, {"Y", "carte"}, {"Y tenu", "ce menu"}, {"Menu", "pause"}};
inline constexpr Line RIGHT[8] = {{"Gâchette", "utiliser l'objet"}, {"Poignée", "saisir, lâcher"}, {"Stick", "tourner ; en vol : gaz"}, {"Clic stick", "2e fonction"}, {"A", "sauter, remonter"}, {"B", "se baisser, plonger"},
                                  {"2 clics", "1 s : quitter la VR"}, {"Ctrl+Tab", "clavier : VR, écran"}};
// Les memes manettes devant l'etabli : voir core/workshop.hpp.
inline constexpr Line BENCH_LEFT[8] = {{"Gâchette", "copier la pièce visée"}, {"Poignée", "+ stick : monter"}, {"Stick", "se déplacer"}, {"Clic stick", "centrer sur la pièce"}, {"X", "annuler"}, {"Serrée, X", "refaire"}, {"Tenir Y", "cette tablette"}, {"Menu", "menu du jeu"}};
inline constexpr Line BENCH_RIGHT[8] = {{"Gâchette", "poser, cliquer"}, {"Poignée", "+ stick : la pivoter"}, {"Stick", "la vue, ou une liste"}, {"Clic stick", "gomme"}, {"A", "tourner la pièce"}, {"Serrée, A", "la tourner sur le côté"}, {"B", "fermer"}, {"Zoom", "main gauche serrée"}};
inline constexpr Line GESTURES[] = {{"Porte", "prendre la poignée, la baisser"}, {"Échelle", "tirer un barreau vers le bas, main après main"}, {"Bord de bateau", "le saisir et tirer vers le bas : monter à bord"},
                                    {"Objet", "fermer la main dessus ; ouvrir : poser"}, {"Équipement", "un par main ; ce qu'il fait s'affiche à côté"}, {"Hanches", "fermer la main : prendre ; ouvrir : ranger"},
                                    {"Sac à dos", "le prendre derrière l'épaule, et le garder en main"}, {"Nager", "stick ; ou les bras, paumes à plat"}, {"Bouton", "l'enfoncer du bout du doigt"}, {"Clé, bouton rond", "prendre et tourner le poignet"},
                                    {"Barre de bateau", "prendre la jante et tourner ; X : la quitter"}, {"Manche", "prendre et faire glisser"}, {"Ce menu", "tenir Y, ou toucher son poignet gauche"}, {"Sans manettes", "pouce + index : saisir ; + majeur : gâchette"},
                                    {"", "poing gauche : marcher ; poing droit : tourner"}, {"", "pouce + auriculaire gauche, tenu : ce menu"}};
}
