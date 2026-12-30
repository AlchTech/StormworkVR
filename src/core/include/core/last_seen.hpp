// Une manette sort souvent du champ des cameras du casque : bras le long du corps, en nageant surtout. La main disparaissait alors, et la tablette
// avec elle (partie du 30/12). On la montre ou on l'a vue pour la derniere fois, par rapport a la tete. Montrer seulement : « visible » reste faux,
// une main devinee ne touche, ne saisit et ne nage pas. Calcul pur.
#pragma once
#include "core/hand.hpp"

class LastSeen {
public:
    static constexpr double KEEPS = 6;  // secondes ; ensuite la manette est posee, ou eteinte
    void update(hand::Hand& hand, cam::Vec3 head, double now) {
        hand.guessed = false;
        if (hand.visible) {
            seen_ = hand;
            head_ = head;
            at_ = now;
            return;
        }
        if (!seen_.has_joints || now - at_ > KEEPS) return;
        const cam::Vec3 gone = hand::minus(head, head_);  // le joueur avance dans sa piece : son bras aussi. Tourner la tete ne tourne pas le bras
        const auto carry = [&](cam::Mat4 m) { m.at(0, 3) += gone.x, m.at(1, 3) += gone.y, m.at(2, 3) += gone.z; return m; };
        hand.grip = carry(seen_.grip);
        hand.aim = carry(seen_.aim);
        for (int j = 0; j < hand::JOINT_COUNT; ++j) hand.joints[j] = carry(seen_.joints[j]);
        hand.bare = seen_.bare;
        hand.has_joints = hand.guessed = true;
    }
private:
    hand::Hand seen_;
    cam::Vec3 head_;
    double at_ = -1e9;
};
