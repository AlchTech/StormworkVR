// Retrouve les fonctions OpenGL que le jeu garde en memoire et les remplace par les notres.
#pragma once
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace gl_table {
struct Found { unsigned pointers = 0, names = 0, imports = 0; };
// Appelle resolver(nom, fonction reelle) une fois par fonction ; il renvoie le remplacant.
Found replace(const std::function<void*(const std::string&, void*)>& resolver);
// Relais transparent qui compte les appels ; counter recoit l'adresse du compteur.
void* counted(const std::string& name, void* real, const unsigned long long** counter = nullptr);
std::vector<std::pair<std::string, unsigned long long>> calls();
void* address(const char* name);
// Remplace une adresse partout dans les donnees modifiables du jeu ; renvoie le nombre de remplacements.
unsigned replace_pointer(void* from, void* to);
// Remplace une fonction importee par le jeu ; renvoie l'originale, ou nullptr si elle n'est pas importee.
void* replace_import(const char* dll, const char* name, void* to);
}
