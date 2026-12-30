// Tout ce que le mod ecrit au joueur est en francais dans le code ; ici, sa version anglaise, cherchee au moment de l'afficher. Un texte absent
// reste en francais, et menu_tests le signale. Ce fichier est en UTF-8.
#pragma once
#include <string>

namespace words {
void speak_english(bool on);
bool english();
std::string said(const std::string& french);       // dans la langue choisie ; « Jumelles : fermer la main » se traduit morceau par morceau
bool known(const std::string& french);             // tout ce texte a-t-il sa traduction ?
}
