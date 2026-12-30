// Une touche du clavier est tout ou rien. Tenue une partie du temps seulement, elle donne une commande de cette force : le jeu en fait la
// moyenne sur une seconde et demie. Les gaz et le palonnier suivent ainsi la course du stick. Calcul pur, a chaque image.
#pragma once
#include <algorithm>

class Dose {
public:
    static constexpr float REST = 0.20f, FULL = 0.90f;  // course morte au milieu ; course qui vaut tout
    // want : 0 a 1, dans ce sens. Vrai : tenir la touche pendant cette image.
    bool give(float want) {
        const float part = (std::min)(1.0f, (want - REST) / (FULL - REST));
        if (part <= 0) { owed_ = 0; return false; }
        owed_ += part;
        if (owed_ < 0.5f) return false;
        owed_ -= 1;
        return true;
    }
private:
    float owed_ = 0;
};
