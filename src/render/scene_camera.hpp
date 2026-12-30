// Reconnait la camera du jeu dans les valeurs envoyees aux shaders, et la remplace par celle d'un oeil.
#pragma once
#include "core/avatar.hpp"
#include "core/camera_source.hpp"
#include "render/stereo.hpp"
#include <windows.h>
#include <GL/gl.h>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

class SceneCamera {
public:
    enum Kind : BYTE { OTHER, VIEW_PROJ, VIEW_PROJ_INVERSE, VIEW, PROJ, PROJ_INVERSE, PROJ_TO_PIXEL, CAMERA_POSITION, CAMERA_DIRECTION, WORLD, CLIPPED_BONE };
    enum Action : BYTE { KEEP, SCENE, INTERFACE, INTERFACE_AIM, WRIST_TOP, WRIST_LOW, HIDDEN, GLASS };  // AIM : viseur et textes proches, dans l'axe vise ; WRIST : sur la tablette du poignet ; GLASS : deja a sa place, sur la vitre
    struct Role { Kind kind; bool main; };  // main : mat_view_proj, la camera du programme
    struct Matrix { GLint location; Kind kind; Action action; float m[16]; };

    bool install(CameraSource& source);
    void begin(const stereo::View views[2], double aspect, double apart);
    bool seen() const { return seen_; }
    const stereo::View& view(int eye) const { return views_[eye]; }

    void use_program(GLuint id) { program_ = &learn(id); }
    void forget_program(GLuint id) { programs_.erase(id); program_ = interface_ = nullptr; }
    // Le programme courant dessine-t-il pour une ombre, l'eau... : identique pour les deux yeux ?
    bool shared_pass() const { return program_ && program_->shared; }
    // Montre-t-il de la matiere, qui arrete et cache une main ? Pas l'eau, l'ecume, les bulles, la fumee ni un faisceau de lumiere.
    bool matter() const { return program_ && program_->matter; }
    bool opaque() const { return program_ && program_->opaque; }  // la matiere ordinaire du jeu, ni verre ni eau
    const Role* role(GLint location) const;
    bool glass() const { return program_ && program_->glass; }    // arrete la main sans la cacher
    // Corps du joueur : le seul dont le jeu cache la tete (bone_clip_index). Ses mains et vetements sont des
    // pieces animees a part, placees au meme endroit. Nos mains les remplacent.
    void read_integer(GLint location, GLint value);
    void read_world(GLint location, const float* world);
    // Derniere mat_world du programme courant, et ou la renvoyer ; nul si le dessin ne montre pas la scene.
    const float* world(GLint& location) const;
    // Monde -> repere de la tete au repos.
    cam::Mat4 to_rest() const { return views_[0].pose * eyes_[0].view(camera_); }
    bool own_body();
    bool own_shadow() const;      // le meme, vu d'une lampe ou du soleil
    // Os du personnage que ce programme dessine, tels que le jeu les envoie : au dernier calcul de sa physique, au precedent, et entre les deux.
    struct Skin { GLint now = -1, before = -1, share = -1; float bones[2][avatar::BONES * 16] = {}; bool known[2] = {false, false}; float ratio = 1; };
    const Skin* skin() const { return program_ ? program_->skin.get() : nullptr; }
    const float* placed() const { return program_->world; }
    void read_bones(GLint location, GLsizei count, const float* m);
    void read_number(GLint location, float value) { if (program_ && program_->skin && location == program_->skin->share) program_->skin->ratio = value; }
    const CameraSource::Standing& last_standing() const { return last_standing_; }  // dans la derniere image complete

    // Decide, a la premiere vue d'une matrice, ce qu'elle represente.
    Matrix read(GLint location, const Role& role, const float* m, bool to_window);
    // Matrice a envoyer pour cet oeil ; faux : garder celle du jeu.
    bool transform(int eye, const Matrix& matrix, float* out) const;
    // Element d'interface sur le point d'etre dessine : matrice a renvoyer s'il change de panneau.
    std::optional<Matrix> place_interface(const float* world);
    // La tablette au poignet : elle porte la bande droite de l'interface du jeu (date, missions, etat), le reste du temps cachee.
    // Jamais montrees : la barre d'outils, car les objets sont a la ceinture et dans le sac, et l'aide clavier d'un poste (« [w]/[s] Throttle »). on : ce
    // reglage est choisi ; read : le joueur la regarde ; tags : garder les etiquettes orange du jeu. place : x a droite de l'ecran, y en haut, z vers l'oeil.
    struct Wrist { bool on = false, read = false, tags = false; cam::Mat4 place; } wrist;
    stereo::Screen screen;  // ou poser l'interface quand un ecran du jeu est ouvert
    struct Spot { float x = 9, y = 9; } spot;  // ou la main vise la vitre
    int crowd() const { return crowd_; }       // elements d'interface autour de ce point, a l'image d'avant
    int notices() const { return notices_; }  // ce qu'elle affiche, a l'image d'avant
    // Essais : les elements d'interface de l'image (place et taille a l'ecran, de -1 a 1), pour savoir ce que le jeu affiche.
    struct Element { float x, y, wide, high; };
    std::vector<Element>* watched = nullptr;

    Kind read_vector(GLint location, const float* v) const;
    cam::Vec3 transform_vector(int eye, Kind kind, const float* v) const;

    void remember_panel() { panel_shown_ = seen_; }
    bool panel_hit(cam::Vec3 origin, cam::Vec3 direction, double& x, double& y, double& distance) const;

private:
    struct Program { std::unordered_map<GLint, Role> uniforms; bool shared = false, animated = false, headless = false, matter = false, opaque = false, glass = false; float place[3] = {}; float world[16] = {}; GLint world_at = -1; std::unique_ptr<Skin> skin; };
    static constexpr double PANEL_WIDTH = 0.9, PANEL_DISTANCE = 2, MEASURED = 1920.0 / 991;  // MEASURED : la forme de fenetre ou tout ceci a ete regle
    // De l'ecran du jeu (de -1 a 1) a la tablette : metres par unite, milieu de la bande, et milieu des deux morceaux gardes, en haut et en bas.
    struct Band { double scale, x, y, at; };
    static constexpr Band TOP{0.235, 0.775, 0.80, 0.009}, LOW{0.235, 0.775, -0.93, -0.028};
    Program& learn(GLuint id);
    bool at_body() const;         // ce programme dessine-t-il a la place du joueur ?
    static Kind kind_of(const std::string& name);
    bool is_camera(const float* m, cam::GameCamera& out) const { return cam::decompose(m, source_->aspect(), out) || cam::decompose(m, aspect_, out); }
    bool camera_aspect(double value) const { return std::abs(value / source_->aspect() - 1) < 0.002 || std::abs(value / aspect_ - 1) < 0.002; }
    void found(const cam::GameCamera& camera, const float* m);
    CameraSource::Standing standing_, last_standing_;
    Action classify(Kind kind, bool main, const float* m, bool to_window);

    CameraSource* source_ = nullptr;
    std::unordered_map<GLuint, Program> programs_;
    Program* program_ = nullptr;
    Program* interface_ = nullptr;  // programme dont la matrice d'interface est en place
    Matrix interface_matrix_{};
    stereo::View views_[2];
    cam::Eye eyes_[2];
    double aspect_ = 1, apart_ = 0;
    cam::GameCamera camera_;
    cam::Mat4 view_projection_, level_;
    bool seen_ = false, steady_ = false, panel_shown_ = false;
    int notices_ = 0, counted_ = 0, crowd_ = 0, crowding_ = 0;
    float body_place_[3] = {1e30f, 0, 0};  // dernier emplacement connu du corps du joueur
};
