// La taille de l'image d'un oeil. Le jeu dessinait dans sa fenetre large : 1920 sur 991 pour un champ presque carre, soit 20 points par degre de
// large et 10 de haut ; l'oeil juge sur le pire des deux. Au meme nombre de points, une image a la forme du casque en a 14 partout. Calcul pur.
#pragma once
#include <algorithm>
#include <cmath>

struct ImageSize {
    int width = 0, height = 0;
    static constexpr int LEVELS = 4;
    // level : le reglage « finesse » ; shape : largeur sur hauteur que demande le casque.
    static ImageSize of(int level, double shape) {
        static constexpr double POINTS[LEVELS] = {1.35e6, 1.90e6, 2.70e6, 3.80e6};
        const double points = POINTS[(std::max)(0, (std::min)(LEVELS - 1, level))], s = shape > 0.4 && shape < 2.5 ? shape : 0.93;
        const auto even = [](double v) { return int(v / 8 + 0.5) * 8; };
        return {even(std::sqrt(points * s)), even(std::sqrt(points / s))};
    }
    // Les menus du jeu, sa carte et son etabli sont faits pour un ecran large : le leur rendre le temps qu'ils sont ouverts.
    ImageSize screen() const { const double points = double(width) * height, s = 1920.0 / 1080; return width ? ImageSize{int(std::sqrt(points * s) / 8 + 0.5) * 8, int(std::sqrt(points / s) / 8 + 0.5) * 8} : ImageSize{}; }
};
