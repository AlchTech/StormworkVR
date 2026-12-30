// La carte ouverte, le jeu ne dessine plus le monde. Garder la derniere vue de chaque oeil, floue et assombrie, et poser la carte devant :
// sur la tablette, ou en grand. A appeler dans notre contexte OpenGL, par-dessus l'image copiee (Headset::Overlay).
#pragma once
#include "player_panel.hpp"
#include "headset/headset.hpp"

class MapView {
public:
    void remember(int eye, const Headset::Eye& seen);  // le monde, avant nos mains
    void take();                                      // la carte, que le jeu vient de dessiner
    void draw(const Headset::Eye& eye, int which, const PlayerPanel& panel, const cam::Mat4* tablet) const;
private:
    struct Picture { unsigned texture = 0; int width = 0, height = 0; bool known = false; Headset::Eye eye; } seen_[2], map_;
    static void copy(Picture& to, bool soft);
};
