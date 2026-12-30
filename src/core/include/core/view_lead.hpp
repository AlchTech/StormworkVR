// Vue en avance sur le personnage (echelle). Elle est calculee sur une geometrie dessinee deux images plus tot : si l'on
// ajoutait simplement l'avance a la place actuelle du personnage, chaque depart et chaque arret secouerait la vue. On la
// rattache donc a l'endroit ou il etait dans cette image-la. Calcul pur.
#pragma once
#include "core/camera_math.hpp"

struct ViewLead {
    cam::Vec3 lead;        // avance, dans le repere de la tete au repos
    double steady = 0;     // 1 : rattachee a from ; 0 : au personnage
    cam::Vec3 from;        // yeux du personnage quand la geometrie a ete dessinee, dans le monde, deplacement du bateau compris
    // De combien deplacer la vue par rapport au personnage tel qu'il est maintenant. turn : monde -> tete au repos.
    cam::Vec3 now(cam::Vec3 eyes, const cam::Mat4& turn) const {
        const cam::Vec3 w{from.x - eyes.x, from.y - eyes.y, from.z - eyes.z};
        const double apart = cam::length(w);
        if (steady <= 0 || apart > 1.2) return lead;  // reapparition, chargement
        return {lead.x + steady * (turn.at(0, 0) * w.x + turn.at(0, 1) * w.y + turn.at(0, 2) * w.z), lead.y + steady * (turn.at(1, 0) * w.x + turn.at(1, 1) * w.y + turn.at(1, 2) * w.z),
                lead.z + steady * (turn.at(2, 0) * w.x + turn.at(2, 1) * w.y + turn.at(2, 2) * w.z)};
    }
};
