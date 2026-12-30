// L'etabli du jeu, ou l'on construit : ce que font les deux manettes tant qu'il est ouvert. La main droite y tient deja la souris, et sa gachette le
// clic. Le reste demande une trentaine de touches au clavier ; voici les quinze qui servent tout le temps. Calcul pur, a chaque image.
#pragma once
#include <algorithm>
#include <cmath>

class Workshop {
public:
    enum Key { FORWARD, BACK, LEFT, RIGHT, UP, DOWN, NEARER, FURTHER, TURN_X, TURN_Y, TURN_Z, FOCUS, ERASER, UNDO, REDO, KEYS };
    struct Hand { float x = 0, y = 0; bool grip = false, low = false, click = false, trigger = false; };
    struct Input { Hand left, right; bool list = false; double seconds = 0; };                // list : la main vise une liste de pieces, qui se fait defiler
    struct Output { bool held[KEYS] = {}; bool pick = false, dragging = false; double drag_x = 0, drag_y = 0; int wheel = 0; };  // pick : la pipette, prendre la piece visee ; drag : points a parcourir, bouton droit enfonce

    static constexpr float WAY = 0.40f, FLICK = 0.70f, SPEED = 620, NOTCHES = 9;               // points par seconde ; crans par seconde

    Output update(const Input& in) {
        Output out;
        const auto way = [&](Key key, float v, float limit) { return out.held[key] = v > (last_[key] ? limit * 0.6f : limit); };
        const Hand &l = in.left, &r = in.right;
        // Main gauche : se deplacer ; poignee serree, monter et descendre.
        if (l.grip) { way(UP, l.y, WAY); way(DOWN, -l.y, WAY); }
        else { way(FORWARD, l.y, WAY); way(BACK, -l.y, WAY); way(LEFT, -l.x, WAY); way(RIGHT, l.x, WAY); }
        out.held[l.grip ? REDO : UNDO] = l.low;
        out.held[FOCUS] = l.click;
        out.pick = l.trigger;
        // Main droite : tourner autour ; poignee serree, c'est la piece tenue qui tourne, d'un quart de tour par coup de stick.
        out.held[ERASER] = r.click;
        out.held[r.grip ? TURN_Z : TURN_Y] = r.low;
        if (r.grip) {
            const bool flat = std::abs(r.x) >= std::abs(r.y);
            out.held[TURN_Y] = std::abs(r.x) > (last_[TURN_Y] ? 0.4f : FLICK) && (flat || last_[TURN_Y]);
            out.held[TURN_X] = std::abs(r.y) > (last_[TURN_X] ? 0.4f : FLICK) && (!flat || last_[TURN_X]) && !out.held[TURN_Y];
        } else if (l.grip) { way(NEARER, r.y, WAY); way(FURTHER, -r.y, WAY); }
        const bool turns = !r.grip && !l.grip;
        const double seconds = (std::min)(0.05, in.seconds);
        if (turns && in.list && !dragging_) {
            owed_ += eased(r.y) * NOTCHES * seconds;
            out.wheel = int(owed_);
            owed_ -= out.wheel;
        } else owed_ = 0;
        const float far_ = std::hypot(r.x, r.y);
        dragging_ = turns && (!in.list || dragging_) && far_ > (dragging_ ? 0.12f : 0.25f);
        out.dragging = dragging_;
        if (dragging_) { out.drag_x = eased(r.x) * SPEED * seconds; out.drag_y = -eased(r.y) * SPEED * seconds; }
        std::copy(std::begin(out.held), std::end(out.held), std::begin(last_));
        return out;
    }

private:
    // Fin pres du centre, vif au bout.
    static double eased(float v) { const double a = (std::max)(0.0, (std::abs(double(v)) - 0.10) / 0.90); return (v < 0 ? -1 : 1) * a * (0.35 + 0.65 * a); }
    bool last_[KEYS] = {};
    bool dragging_ = false;
    double owed_ = 0;
};
