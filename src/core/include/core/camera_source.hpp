// Ce que le rendu a besoin de savoir de la camera du jeu, sans connaitre le jeu lui-meme.
#pragma once
#include "core/camera_math.hpp"
#include "core/posture.hpp"

struct CameraSource {
    virtual ~CameraSource() = default;
    // Proportions de la camera de rendu quand elle suit la tete : valeur singuliere, reconnaissable.
    virtual double aspect() const = 0;
    // Camera voulue par le jeu, retrouvee d'apres celle recue dans OpenGL.
    virtual bool original(const cam::GameCamera& rendered, cam::GameCamera& base) = 0;
    // Dans cette meme image : avance de la vue (repere de la tete au repos), et place du personnage dans le monde, sans
    // le balancement de sa tete.
    struct Standing {
        cam::Vec3 lead, at;
        cam::Vec3 raw, way;  // camera du jeu telle quelle : place et direction
        cam::Vec3 body;      // centre du corps, d'apres le jeu
        double when = 0;     // secondes
        Posture posture = Posture::UNKNOWN;
    };
    virtual Standing standing(const cam::GameCamera& rendered) = 0;
    // Passage de la camera du jeu au repere de la tete au repos.
    virtual cam::Mat4 level_for(const cam::GameCamera& base) = 0;
    // La main oriente-t-elle la camera du jeu ? L'interface ne doit alors pas la suivre.
    virtual bool steady_view() = 0;
};
