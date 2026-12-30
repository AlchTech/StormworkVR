// Les objets du jeu en memoire, retrouves par leur type. Le compilateur a laisse dans le programme le nom de chaque type ; un
// objet commence par l'adresse de la table de son type : du nom a la table, puis de la table aux objets. Une adresse perimee
// ne plante pas : tout passe par ReadProcessMemory et WriteProcessMemory.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace scene {
enum Kind { CHARACTER, MOVABLE, KINDS };          // personnages ; objets qu'on peut deplacer
bool read(const uint8_t* from, void* to, size_t size);
bool write(uint8_t* to, const void* from, size_t size);
template <class T> T value(const uint8_t* from) { T v{}; read(from, &v, sizeof(v)); return v; }
const uint8_t* table(Kind kind);                  // nul : type absent de cette version du jeu
const uint8_t* rigid_body();                      // celle des corps physiques (« btRigidBody », moteur Bullet)
std::vector<uint8_t*> all(Kind kind);             // au dernier inventaire
void look_again();                                // refaire l'inventaire, sur un autre fil ; au plus toutes les 1,5 s
bool looking();
}
