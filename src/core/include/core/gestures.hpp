// Gestes a mains nues, traduits en commandes de manette.
#pragma once
#include "core/hand.hpp"

namespace gestures {
struct Shape { bool fist = false; bool pinch[4] = {}; };  // pincement pouce + index, majeur, annulaire, auriculaire
Shape recognize(const cam::Mat4* joints, const Shape& previous);

//   poing ferme puis deplace : joystick (gauche marcher, droite tourner)
//   pouce + index : saisir / appuyer (clic dans les menus) ; pouce + majeur : gachette
//   pouce + annulaire : s'asseoir (gauche), s'accroupir ou retour (droite) ; pouce + auriculaire gauche : menu
class BareHand {
    Shape shape_;
    cam::Vec3 fist_start_;  // ou le poing s'est ferme : centre du joystick imaginaire
public:
    void use(hand::Hand& hand, bool left, const cam::Mat4& head, bool in_menu);
    void forget() { shape_ = {}; }
};

// Squelette plausible quand on ne connait que la manette.
// bends : repli de chaque doigt (pouce d'abord), de 0 a 1 ; sinon celui des gachettes.
// curls : repli de chacune de leurs trois articulations, de la paume au bout ; il l'emporte.
struct Curls { float at[5][3] = {}; };
void imagine_joints(hand::Hand& hand, bool left, const float* bends = nullptr, const Curls* curls = nullptr);
void resize(hand::Hand& hand, double size);  // taille de la main affichee et de ses points de contact
}  // namespace gestures
