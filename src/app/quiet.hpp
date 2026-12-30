// Essais discrets, pendant que le joueur se sert de son PC : jeu bride, petite fenetre, son coupe.
#pragma once
#include <windows.h>
#include <string>

namespace quiet {
// Windows retient le son coupe d'un programme. On laisse donc un fichier temoin, et on le retablit en quittant ; s'il est
// reste la (essai interrompu), le vrai mod le retablit a son demarrage.
void mute(const std::wstring& witness);
void restore_sound(const std::wstring& witness);  // sans effet si le son n'a pas ete coupe par nous
void pace(int frames_per_second);                 // 0 : pas de limite
void wait_turn();                                 // a chaque image
void resize(HWND window, int width, int height);
[[noreturn]] void quit(const std::wstring& witness);  // sans enregistrer la partie
}
