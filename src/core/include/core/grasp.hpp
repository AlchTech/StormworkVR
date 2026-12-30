// Une main qui touche : saisir une poignee puis la baisser, enfoncer un bouton du doigt.
// Le jeu n'a qu'une touche « actionner » : elle part quand le geste est accompli, jamais a distance.
//  - poignee reconnue : fermer la main dessus, elle suit le geste et s'actionne en fin de course ;
//  - levier de commande : il suit la main, le module appuie sur la bonne moitie jusqu'a ce qu'il y soit ;
//  - equipement : fermer la main dessus le prend ;
//  - bouton reconnu : il s'enfonce sous le bout du doigt ;
//  - petit objet du decor : fermer la main dessus suffit ;
//  - decor fixe (echelle, rambarde, mur) : la main s'y accroche et le corps suit le bras ;
//  - interrupteur mural : le toucher ; ailleurs sur un mur, appuyer l'index tendu, poing ferme.
#pragma once
#include "core/hand.hpp"
#include "core/moving_parts.hpp"
#include "core/places.hpp"
#include "core/solid.hpp"
#include "core/fit_hand.hpp"
#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

class Grasp {
public:
    explicit Grasp(bool left = false) : left_(left) {}
    // Vraie geometrie autour de la main. A donner avant update().
    // pushed : de combien la vraie main depasse la surface qui arrete celle affichee.
    void feel(const hand::Hand& hand, const std::vector<solid::Thing>& things, double pushed = 0);
    // Interrupteurs et echelles du monde, nul : inconnus ; d'ou part le viseur du jeu ; est-on deja sur une echelle, dans l'eau.
    void know(const places::Map* world, cam::Vec3 eyes, bool high = false, bool wet = false) { world_ = world; eyes_ = eyes; high_ = high; wet_ = wet; }
    // Un objet dessine a cette place du monde peut-il etre porte par son corps physique ? Vide : jamais.
    using Movable = std::function<bool(const double at[3])>;
    void ask(const Movable* movable) { movable_ = movable; }
    // D'une main a l'autre : l'objet que tient l'autre main se saisit comme un autre, sous cette cle ; celle-la le laisse alors, sans le lacher.
    static constexpr unsigned PASSED = 0xFFFFFFFEu;
    void let_go() { held_ = touching_ = fixed_ = bodily_ = wrapped_ = has_item_ = false; acted_at_ = closed_at_ = 0; part_ = 0; mesh_ = nullptr; fitting_ = nullptr; }
    bool bodily() const { return loose() && bodily_; }  // porte ainsi : ni touche, ni visee
    void arm(bool item) { armed_ = item; }  // un equipement dans cette main : sa gachette est a lui
    // carrying : le jeu porte l'objet pris par cette main (vu dans l'image), a carried_at.
    void update(const hand::Hand& hand, const std::vector<parts::Visible>& around, bool allowed, unsigned long long now, bool carrying = false, bool missed = false, const cam::Vec3* carried_at = nullptr);

    bool touching() const { return touching_; }
    bool took_item() const { return took_item_; }  // a cette image
    bool loose() const { return held_ && !part_ && !fixed_; }  // tient un objet du decor, peut-etre a porter
    bool hanging() const { return held_ && fixed_; }  // accrochee au decor
    cam::Vec3 pull() const { return pull_; }          // de combien la vraie main s'est eloignee de sa prise
    cam::Vec3 anchor() const { return anchor_; }      // ou est cette prise
    bool settled() const { return !fresh_; }          // l'effort est compte (une image apres la prise)
    bool on_rungs() const { return hanging() && rungs_; }  // c'est une echelle
    bool surely() const { return hanging() && rungs_ && sure_; }  // et sans aucun doute
    cam::Vec3 into() const { return into_; }               // droit devant cette echelle ; nul : inconnu
    bool on_edge() const { return hanging() && edge_; }    // dernier barreau d'une echelle
    // Barre de bateau tenue : angle de la main autour de l'axe, sens, milieu.
    struct Wheel { bool on = false; int id = 0; double hand = 0, sign = 1; cam::Vec3 center; };
    const Wheel& wheel() const { return wheel_; }
    void set_wheel(double angle) { wheel_angle_ = angle; }  // angle montre, commun aux deux mains
    // Manche tenu : de combien la main le pousse, de -1 a 1, vers la droite et vers l'avant du pilote.
    struct Stick { bool on = false; int id = 0; bool second = false; double x = 0, y = 0; };
    const Stick& stick() const { return stick_; }
    void sit(bool seated) { seated_ = seated; }     // le personnage est a son poste : ses commandes repondent
    const solid::Touch& taken() const { return taken_; }
    // Main refermee sur ce qu'elle tient : replis des doigts, et prise a montrer (sur le barreau si elle s'y accroche).
    bool wrapped() const { return held_ && wrapped_; }
    const enfold::Bends& bends() const { return bends_; }
    cam::Mat4 shown_grip(const cam::Mat4& real) const { return fixed_ || part_ ? hung_ * wrap_ : real; }
    solid::Thing held_thing(const cam::Mat4& real) const { solid::Thing t; t.mesh = mesh_; t.place = shown_grip(real) * in_hand_; t.back = cam::rigid_inverse(t.place); return t; }
    const cam::Mat4& settle() const { return settle_; }  // comment un petit objet vient se placer dans la main, repere de la main
    void finish() { while (fitting_ && !fitting_->ready) std::this_thread::yield(); take_fit(); }  // essais : ne pas attendre l'image suivante
    // Ou regarder pour que le jeu designe ce support vide, et pas l'objet de la case voisine.
    static cam::Vec3 into_rack(const parts::Visible& rack, const std::vector<parts::Visible>& around, cam::Vec3 eyes);
    bool guides() const { return !roams_ && (touching_ || (held_ && !has_item_)); }  // c'est le point touche qu'il faut viser
    bool held() const { return held_; }           // fermee sur un objet, jusqu'a l'ouverture de la main
    int part() const { return held_ ? part_ : 0; }  // piece tenue, 0 : aucune
    bool closed() const { return closed_; }
    bool acting() const { return acted_at_ != 0; }  // geste accompli : actionner l'objet
    unsigned long long acted_at() const { return acted_at_; }
    bool turning_key() const { return starting_ != 0; }
    bool placing() const { return placing_since_ != 0; }  // main ouverte : l'objet rejoint ce qui est dessous
    bool dropping() const { return dropping_until_ != 0; }
    bool brief() const { return brief_; }         // un appui bref, une fois bien vise ; tapped() le termine
    bool takes() const { return held_ && has_item_; }  // il prend un equipement : viser le sien, pas celui d'a cote
    bool precise() const { return held_ && direction_ != 0; }  // manette des gaz : ses deux moities se touchent presque, vues d'en haut
    const places::Switch* near_switch() const { return near_switch_ >= 0 ? &world_->near_switches()[size_t(near_switch_)] : nullptr; }
    void tapped() { acted_at_ = 0; }              // appui bref termine : garder la touche lancerait l'objet
    cam::Vec3 target() const { return target_; }  // point a viser : fixe pendant le geste
    float pulse() const { return pulse_; }        // vibration a donner a cette image, 0 a 1
    parts::Motion motion() const { return motion_; }  // piece a montrer deplacee ; id 0 : aucune
private:
    void act(unsigned long long now) { if (!acted_at_) { acted_at_ = now; pulse_ = 0.9f; } }
    void hold_part(const parts::Visible& part, const hand::Hand& hand, unsigned long long now, const std::vector<parts::Visible>& around);
    void push_slider(const parts::Visible& part, cam::Vec3 at, unsigned long long now, const std::vector<parts::Visible>& around);

    void wrap_part(const parts::Visible& part, const hand::Hand& hand);
    const places::Map* world_ = nullptr;
    const Movable* movable_ = nullptr;
    bool bodily_ = false;
    bool armed_ = false, trigger_was_ = false;
    int near_switch_ = -1;                        // interrupteur a portee ; on_switch_ : la main touche sa surface
    bool on_switch_ = false, switch_was_ = false, brief_ = false;
    cam::Vec3 switch_point_, eyes_;
    bool wet_ = false;                            // a la nage : la coque bouge, elle se saisit de plus loin
    bool high_ = false;                           // deja sur une echelle : tout ce qu'on y saisit en fait partie
    bool tip_on_control_ = false, control_was_ = false;                 // le doigt pousse un interrupteur, un clapet, un ecran
    bool tip_on_surface_ = false, tip_was_ = false;
    cam::Vec3 tip_point_;
    bool touching_ = false, closed_ = false, held_ = false, pressing_ = false;
    int part_ = 0;                                // piece tenue ou enfoncee
    const parts::Part* kept_ = nullptr;           // la derniere saisie, ou qu'elle soit
    unsigned long long closed_at_ = 0, acted_at_ = 0, last_ = 0, seen_at_ = 0;
    cam::Vec3 target_, start_, start_target_;
    bool took_item_ = false, has_item_ = false, carrying_ = false;
    unsigned long long dropping_until_ = 0, stalled_since_ = 0, placing_since_ = 0;
    cam::Vec3 beneath(cam::Vec3 palm) const;
    double best_gap_ = 0;
    unsigned long long turned_at_ = 0;            // dernier changement de ce sens
    int direction_ = 0;                           // levier de commande : sens demande
    cam::Mat4 start_grip_;
    parts::Motion motion_;
    float pulse_ = 0;
    void wrap_around(const hand::Hand& hand, const std::vector<solid::Thing>& things);
    bool left_ = false, wrapped_ = false;
    cam::Vec3 aside_;                             // echelle d'un batiment : de la prise a son milieu, ou viser
    enfold::Bends bends_;
    cam::Mat4 wrap_, hung_;                       // prise dans le repere de l'objet, et place de cet objet
    cam::Mat4 settle_;
    // La prise exacte se cherche sur un autre fil : dix millisecondes, une image de trop pour le casque.
    struct Fitting { std::atomic<bool> ready{false}; enfold::Fitted found; cam::Mat4 real, back; bool fixed = false; };
    std::shared_ptr<Fitting> fitting_;
    void take_fit();
    std::shared_ptr<const solid::Mesh> mesh_;     // petit objet tenu, et sa place dans la main
    cam::Mat4 in_hand_;
    const std::vector<solid::Thing>* things_ = nullptr;
    std::vector<unsigned> refused_;               // petits objets que le jeu ne laisse pas prendre
    bool fixed_ = false, rungs_ = false, sure_ = false, edge_ = false, fresh_ = false;
    void note_wheel(const parts::Visible& part, cam::Vec3 at);
    Wheel wheel_;
    void push_stick(const parts::Visible& part, cam::Vec3 at);
    Stick stick_;
    bool seated_ = false, arrives_ = false, roams_ = false;  // roams_ : a son poste, son regard est libre
    int starting_ = 0;                            // cle tournee : le jeu compte, meme si la main l'a deja lachee
    unsigned long long started_at_ = 0;
    bool key_turned_ = false, wheel_was_ = false;
    cam::Vec3 turned_from_;                       // manivelle : ou etait la main, et jusqu'a quand elle tourne
    unsigned long long turning_until_ = 0;
    double pushed_ = 0;                           // vraie main au-dela de la surface qui arrete celle affichee
    double wheel_angle_ = 0;
    solid::Touch touch_, taken_;
    cam::Vec3 anchor_, anchor_local_, pull_, into_;
};
