#include "core/item_hands.hpp"

namespace {
constexpr unsigned long long STEP = 40;      // ms entre deux crans : le jeu les suit tous a 30 (essai dans le jeu)
constexpr unsigned long long LATE = 160;     // sans effet apres ce delai, le cran est perdu : recommencer
constexpr unsigned long long GIVE_UP = 2500, TAKING = 1500, DROPPING = 700, STORING = 2600;
constexpr unsigned long long LONGEST = 4500;  // pour poser un objet, quoi qu'il arrive
constexpr unsigned long long OUT = 350;      // ms pour que le personnage sorte l'objet
}

void ItemHands::give(int hand, int slot, const Inventory& bag, bool gripped) {
    if (hands_[1 - hand].slot == slot) hands_[1 - hand].slot = -1;  // passe d'une main a l'autre
    hands_[hand].slot = slot;
    hands_[hand].id = bag.id[slot];
    hands_[hand].gripped = gripped;
    hands_[hand].took_at = 0;
}

void ItemHands::put_back(unsigned long long now) { choose(hands_[1].slot >= 0 ? hands_[1].slot : hands_[0].slot >= 0 ? hands_[0].slot : Inventory::NOTHING, now); }

ItemHands::Output ItemHands::update(const Input& in) {
    Output out;
    const Inventory& bag = in.bag;
    if (!bag.known) { *this = {}; return out; }
    // Choisie autrement que par nous (clavier, chargement, objet ramasse) : elle vient dans une main libre.
    if (bag.chosen != seen_) {
        const bool ours = seen_ >= 0 && want_ != seen_ && in.now - turned_at_ < 400;  // effet de notre molette
        seen_ = bag.chosen;
        chosen_at_ = in.now;
        if (!ours && dropping_ >= 0 && bag.chosen != dropping_) {
            // Pendant qu'on pose : le jeu a pris l'objet de la case voisine au lieu de recevoir le notre (partie du 29/12 : le pistolet, puis la
            // telecommande, restaient dans les mains). Le lui rendre : actionner encore, le regard n'a pas bouge. Sinon, ressortir le notre.
            if (racks_ && bag.chosen < Inventory::OUTFIT && bag.id[bag.chosen] && !had_.id[bag.chosen]) stray_ = bag.chosen, choose(stray_, in.now), out.event = Output::STRAY, out.about = stray_;
            else choose(dropping_, in.now);
        } else if (!ours) {
            const bool taking = hands_[0].took_at || hands_[1].took_at;
            choose(bag.chosen, in.now);
            if (bag.chosen < Inventory::OUTFIT && bag.id[bag.chosen] && !taking && hands_[0].slot != bag.chosen && hands_[1].slot != bag.chosen) give(hands_[1].slot < 0 || hands_[0].slot >= 0 ? 1 : 0, bag.chosen, bag, false), out.event = Output::GIVEN, out.about = bag.chosen;
        }
    }
    for (int i = 0; i < 2; ++i) {
        Hand& hand = hands_[i];
        const bool closing = in.closed[i] && !hand.was_closed;
        hand.was_closed = in.closed[i];
        // Utilise, pose ou change par le jeu : il n'est plus dans cette main.
        if (hand.slot >= 0 && bag.id[hand.slot] != hand.id) { out.event = Output::GONE, out.about = hand.slot; if (dropping_ == hand.slot) dropping_ = -1; hand.slot = -1; put_back(in.now); }
        // Pris dans le monde : c'est l'objet qui apparait dans une case.
        if (in.took[i]) { hand.took_at = in.now; }
        else if (!hand.took_at) hand.before = bag;
        if (hand.took_at) {
            for (int s = 0; s < Inventory::OUTFIT && hand.took_at; ++s) if (bag.id[s] && bag.id[s] != hand.before.id[s]) { give(i, s, bag, true); choose(s, in.now); }
            if (hand.took_at && in.now - hand.took_at > TAKING) hand.took_at = 0;
        }
        if (in.in_menu) continue;
        if (const Hand& other = hands_[1 - i]; closing && hand.slot < 0 && in.meets[i] && other.slot >= 0 && dropping_ != other.slot) { give(i, other.slot, bag, true); out.pulled[i] = true; }
        if (closing && hand.slot < 0 && !in.seated && in.pocket[i] >= 0 && bag.id[in.pocket[i]]) { give(i, in.pocket[i], bag, true); choose(in.pocket[i], in.now); out.pulled[i] = true; }
        if (hand.slot < 0) continue;
        if (in.seated && dropping_ != hand.slot) { hand.slot = -1; put_back(in.now); continue; }
        // La main s'ouvre. Un objet venu tout seul (clavier, chargement) attend qu'elle se soit d'abord refermee sur lui.
        if (in.closed[i]) hand.gripped = true;
        else if (hand.gripped && dropping_ < 0) {
            hand.gripped = false;
            if (in.at_belt[i]) { hand.slot = -1; out.stowed[i] = true; put_back(in.now); }
            else { dropping_ = hand.slot; racks_ = in.at_rack[i]; drop_at_ = 0; dropped_at_ = in.now; stray_ = -1; had_ = bag; choose(hand.slot, in.now); }
        }
    }
    const auto refuse = [&] {  // l'objet retourne a la ceinture
        out.event = Output::REFUSED, out.about = dropping_;
        for (Hand& hand : hands_) if (hand.slot == dropping_) hand.slot = -1;
        dropping_ = stray_ = -1;
        put_back(in.now);
    };
    if (dropping_ >= 0 && !in.in_menu) {
        if (!bag.id[dropping_]) dropping_ = -1;
        else if (stray_ >= 0 && in.now - dropped_at_ < LONGEST) {
            if (!bag.id[stray_]) refuse();  // rendu ; le notre n'a pas trouve sa place
            else out.store = bag.chosen == stray_ && in.now - chosen_at_ > OUT;
        }
        else if (in.now - dropped_at_ >= LONGEST) refuse();
        else if (bag.chosen == dropping_ && in.now - chosen_at_ > OUT) {
            if (!drop_at_) drop_at_ = in.now;
            const bool tries = in.now - drop_at_ < (racks_ ? STORING : DROPPING);  // tant que le jeu ne l'a pas pose
            (racks_ ? out.store : out.drop) = tries;
            if (!tries) refuse();
        }
    }
    const auto pulls = [&](int i) { return hands_[i].slot >= 0 && in.trigger[i] > 0.5f; };
    if (dropping_ < 0 && !in.in_menu) for (int i = 0; i < 2; ++i) if (pulls(i) && want_ != hands_[i].slot && !(pulls(1 - i) && want_ == hands_[1 - i].slot)) choose(hands_[i].slot, in.now);
    if (dropping_ < 0 && !in.in_menu) for (int i = 0; i < 2; ++i) if (in.wants[i] && hands_[i].slot >= 0) choose(hands_[i].slot, in.now);
    // Au plus court, dans un sens ou dans l'autre.
    if (want_ != bag.chosen && !in.in_menu && !in.seated) {
        if (in.now - wanted_at_ > GIVE_UP) choose(bag.chosen, in.now);
        else if (in.now - turned_at_ > (chosen_at_ > turned_at_ || turned_at_ < wanted_at_ ? STEP : LATE)) {
            const int ahead = (want_ - bag.chosen + Inventory::CHOICES) % Inventory::CHOICES;
            out.turn = ahead <= Inventory::CHOICES / 2 ? 1 : -1;
            turned_at_ = in.now;
        }
    }
    if (racks_ && dropping_ >= 0) out.racking = dropping_;
    for (int i = 0; i < 2; ++i) {
        out.slot[i] = hands_[i].slot;
        out.owns_trigger[i] = hands_[i].slot >= 0;
        out.use |= pulls(i) && !in.in_menu && dropping_ < 0 && bag.chosen == hands_[i].slot && in.now - chosen_at_ > OUT;
    }
    return out;
}
