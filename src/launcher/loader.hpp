// Lance Stormworks si besoin, puis y charge un module. Partage par le lanceur a fenetre et la ligne de commande.
#pragma once
#include <functional>
#include <string>

namespace loader {
enum Result { LOADED = 0, FAILED = 1, NOT_RUNNING = 2 };
using Say = std::function<void(const wchar_t*)>;  // etape en cours, pour le joueur
Result load(const wchar_t* target, const wchar_t* module, bool may_start, const Say& say);
bool english();                                    // la langue choisie sur la tablette, sinon celle de Windows
std::wstring folder();                             // celui de ce programme
}
