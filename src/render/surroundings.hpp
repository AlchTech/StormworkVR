// Vraie geometrie autour des mains. Les modeles que le jeu dessine sont relus dans la carte graphique, sans la
// faire attendre : copie dans un tampon a part, recuperee quelques images plus tard, rangee par un autre fil.
#pragma once
#include "core/rewrites.hpp"
#include "core/solid.hpp"
#include "part_tracker.hpp"
#include <windows.h>
#include <GL/gl.h>
#include <deque>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Surroundings {
public:
    bool install();
    void feel(const std::vector<cam::Vec3>& points) { points_ = points; }  // mains, dans le repere de la tete au repos
    void begin();                       // nouvelle image
    void seek(std::vector<const parts::Model*> models) { sought_ = std::move(models); }  // pieces a retrouver dans les vehicules
    // Un modele vient d'etre dessine. soft : a toucher sans bloquer la main. Rend les pieces trouvees dedans, ou nul.
    const std::vector<PartTracker::Fixture>* drawn(const PartTracker& buffers, GLenum type, unsigned first_byte, unsigned count, const float* world, const cam::Mat4& to_rest, bool soft, bool clear);
    void end();                         // apres le dessin : demander et recuperer des copies
    void rewritten(GLuint buffer);      // le jeu a change ou supprime ce tampon
    const std::vector<solid::Thing>& things() const { return things_; }  // autour des mains, derniere image complete
    std::string describe() const;
private:
    struct Layout { GLsizei stride; size_t offset; };
    struct Points { std::vector<float> xyz; std::once_flag searched; std::vector<parts::Embedded> found; };
    struct Entry { std::shared_ptr<const solid::Mesh> mesh; std::vector<PartTracker::Fixture> fixtures; PartTracker::Stamp stamp; int stage = 0; GLuint vertices = 0, indices = 0; GLenum type = 0; unsigned first = 0, count = 0; Layout layout{}; };  // stage 0 a lire, 1 en route, 2 pret, 3 ecarte
    struct Copy { GLuint buffer; void* fence; size_t size; unsigned long long key; GLuint source; bool vertices; Layout layout; };
    struct Built;                       // resultats du fil de rangement
    bool copy(unsigned long long key, Entry& entry);
    void build(unsigned long long key, Entry& entry, std::vector<unsigned char> indices);

    bool ready_ = false;
    std::vector<cam::Vec3> points_;
    std::unordered_map<unsigned long long, Entry> entries_;
    std::unordered_map<GLuint, std::shared_ptr<Points>> vertices_;
    std::unordered_map<GLuint, Layout> layouts_;   // ou sont les positions dans chaque tampon de sommets
    Rewrites rewrites_;
    std::unordered_set<GLuint> coming_;            // sommets en route
    std::deque<Copy> copies_;
    std::vector<std::pair<double, unsigned long long>> wanted_;  // distance, modele
    std::vector<solid::Thing> things_, building_;
    std::shared_ptr<Built> built_;
    std::vector<const parts::Model*> sought_;
    size_t found_ = 0;
    std::set<std::string> names_;                  // postes de pilotage reconnus, pour le journal
    size_t triangles_ = 0;
};
