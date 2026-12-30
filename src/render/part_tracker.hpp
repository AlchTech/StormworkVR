// Repere, parmi les dessins du jeu, les modeles qui ont une piece mobile, et decoupe leur dessin
// pour montrer cette piece deplacee. Aucun fichier du jeu n'est modifie.
#pragma once
#include "core/avatar.hpp"
#include "core/embedded.hpp"
#include "core/figure.hpp"
#include "core/hand_rig.hpp"
#include "core/moving_parts.hpp"
#include <windows.h>
#include <GL/gl.h>
#include <array>
#include <filesystem>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

class PartTracker {
public:
    // models : dossier rom/meshes du jeu. Renvoie le nombre de modeles utiles.
    size_t load(const std::wstring& models);
    struct Stamp { GLint vertices = -1, indices = -1; unsigned long long at = 0; };  // tailles des tampons, et quand
    // Un objet du jeu qu'on peut ramasser (tasse, caisse, outil) ? Reconnu a la taille de ses tampons, celles du dossier
    // rom/meshes. Le reste, pieces de vehicules, batiments ou modeles inconnus, est fixe.
    bool pickable(const Stamp& sizes) const { return pickable_.count({sizes.vertices, sizes.indices}) != 0; }
    struct Found { const parts::Model* model = nullptr; cam::Mat4 inside; GLuint vertices = 0, indices = 0; };  // inside : place dans son vehicule
    void begin();                                        // nouvelle image
    void bind(GLenum target, GLuint buffer);             // suivi des tampons, pour ne rien demander au pilote
    void forget(GLuint buffer) { known_.erase(buffer); colours_.erase(buffer); garments_.erase(buffer); if (buffer == dressed_) dressed_ = 0; }
    void rewritten(GLenum target) { if (target == 0x8893 /* ELEMENT_ARRAY_BUFFER */) forget(indices_); }
    void move(const std::vector<parts::Motion>& motions) { motions_ = motions; }
    // Equipement du personnage, d'apres son inventaire. Le jeu le dessine a sa main et a ses hanches, qu'on ne voit pas : cache, et
    // montre dans nos mains et a la ceinture. L'objet sorti garde son dessin du jeu, deplace : ecran, aiguille et lueur compris.
    const parts::Model* equipment(int id) const { const auto found = kinds_.find(id); return found == kinds_.end() ? nullptr : found->second.held; }
    const parts::Model* lying(int id) const { const auto found = kinds_.find(id); return found == kinds_.end() ? nullptr : found->second.lying; }
    struct Shown { const parts::Model* model = nullptr; cam::Mat4 place; };  // repere de la tete au repos
    struct Outfit {
        std::vector<const parts::Model*> owned;  // tels qu'en main
        Shown active;                            // celui que tient le personnage, et ou le montrer ; model nul : le cacher
        std::vector<Shown> others;               // a dessiner nous-memes
    };
    void wear(Outfit outfit) { outfit_ = std::move(outfit); }
    // Squelette du personnage en cours de dessin, d'apres la taille de ses sommets : celle d'un des fichiers survivor_*.anim du jeu.
    const avatar::Skeleton* skeleton();
    bool only_hands() const { return hands_; }   // et cette piece n'est-elle que ses mains ?
    const figure::Garment& garment(GLuint program);  // ce que cette piece couvre, et de quelles couleurs
    // Ses mains articulees, homme ou femme comme ce squelette, et leur couleur dans la piece en cours : peau ou gants. Nul : inconnues.
    const hand_rig::Rig* rig() const;
    std::array<unsigned char, 4> hand_colour();
    bool mine() const { return mine_; }          // le dernier dessin reconnu etait-il a nous ?
    // A dessiner en plus, une fois par image et par programme : le reste de l'equipement. Vide si ce dessin ne peut pas l'accueillir.
    const std::vector<Shown>& guests(GLuint program);
    GLuint vertices() const { return vertices_; }
    GLuint indices() const { return indices_; }
    struct Pointer { GLuint index; GLint size; GLenum type; GLboolean normalized; GLsizei stride; const void* at; };
    void pointer(const Pointer& p) { if (pointers_.size() < 16) pointers_.push_back(p); }
    const std::vector<Pointer>& pointers() const { return pointers_; }  // depuis le dernier tampon de sommets

    // Le dessin en cours est-il un modele connu ? world : mat_world ; to_rest : monde -> tete au repos.
    const Found* recognise(GLenum type);
    // Le jeu charge ses mondes sur un autre fil et reutilise les numeros de tampons : verifier de temps en temps que ceux
    // du dessin en cours sont toujours les memes. Faux : ils ont change depuis last.
    bool same_buffers(Stamp& last) const;
    // Note ses pieces a portee de main. Vrai si l'une d'elles est deplacee. first, count : indices dessines ;
    // le jeu dessine souvent un modele en plusieurs morceaux (un par matiere).
    bool place(const Found& found, const float* world, const cam::Mat4& to_rest, unsigned first, unsigned count);
    // Barres et claviers que le jeu a fondus dans un vehicule. ranges : indices de la partie mobile, comptes dans le tampon.
    struct Fixture { parts::Embedded found; int part = 0; std::vector<std::pair<unsigned, unsigned>> ranges; };
    bool place(const std::vector<Fixture>& fixtures, const float* world, const cam::Mat4& to_rest, unsigned first, unsigned count);
    std::vector<const parts::Model*> fused() const;     // modeles a chercher ainsi
    // Decoupe : appelle draw(premier indice, nombre, matrice) ; matrice nulle : celle du jeu.
    template <class Draw> void split(const Draw& draw) const {
        for (const Slice& s : slices_) draw(s.first, s.count, s.moved ? s.world : nullptr);
    }
    const std::vector<parts::Visible>& visible() const { return visible_; }  // de la derniere image complete

private:
    struct Track { const parts::Model* model; int part; double at[3]; int id; unsigned long long seen; };
    struct Slice { unsigned first, count; bool moved; float world[16]; };
    parts::Motion shown(const parts::Model& model, int part, const cam::Mat4& placed, const cam::Mat4& local, const cam::Mat4& back);
    bool cut(unsigned first_index, unsigned count);
    std::vector<parts::Model> models_;
    std::set<std::pair<GLint, GLint>> pickable_, fixed_;
    void note_kind(const std::filesystem::path& path);
    void note_skeleton(const std::filesystem::path& path);
    struct Survivor { avatar::Skeleton skeleton; bool sure = true, hands = false; };
    std::unordered_map<GLint, Survivor> survivors_;      // taille des sommets -> squelette ; pas sur : deux fichiers de meme taille
    const avatar::Skeleton* skeleton_ = nullptr;         // le dernier reconnu
    bool hands_ = false;
    std::vector<hand_rig::Rig> rigs_;
    std::vector<unsigned char> memory_of_vertices() const;               // le tampon de sommets en cours, relu
    std::unordered_map<GLuint, std::array<unsigned char, 4>> colours_;  // tampon de sommets -> couleur des mains
    struct Dyed { figure::Garment piece; unsigned long long looked = 0, read = 0; int white = -1; };
    std::unordered_map<GLuint, Dyed> garments_;                          // et ce que cette piece habille
    GLuint dressed_ = 0;                                 // et son tampon de sommets
    std::unordered_multimap<unsigned, const parts::Model*> by_count_;
    struct Known { Found found; Stamp stamp; };
    std::unordered_map<GLuint, Known> known_;  // tampon d'indices -> modele, ou nul
    GLuint vertices_ = 0, indices_ = 0;
    std::vector<Track> tracks_;
    std::vector<parts::Visible> visible_, building_;
    std::vector<parts::Motion> motions_;
    std::vector<Slice> slices_;
    unsigned long long frame_ = 0;
    int next_id_ = 1;
    struct Kind { const parts::Model* held = nullptr; const parts::Model* lying = nullptr; };
    std::unordered_map<int, Kind> kinds_;               // numero du jeu -> modeles
    void read_kinds(const std::filesystem::path& definitions);
    bool dress(const Found& found, const cam::Mat4& in_world, const cam::Mat4& local, const cam::Mat4& to_rest, unsigned first_index, unsigned count);
    Outfit outfit_;
    std::vector<Shown> guests_;
    bool mine_ = false;
    cam::Mat4 shift_;                                   // de la main du personnage a la notre
    unsigned long long drawn_at_ = 0;                   // derniere image ou le jeu a dessine l'objet sorti
    std::vector<Pointer> pointers_;
    std::vector<GLuint> hosts_;                         // programmes deja servis dans cette image
};
