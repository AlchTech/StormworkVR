#include "core/helm.hpp"
#include <algorithm>
#include <cmath>

Helm::Output Helm::update(const Input& in) {
    const double dt = last_ && in.now - last_ < 100 ? double(in.now - last_) / 1000 : 0.011;
    last_ = in.now;
    // La barre suit la main ; a deux mains, la moyenne des deux. Pas pendant la prise du poste : le jeu deplace le corps.
    double turn = 0;
    int hands = 0;
    for (int i = 0; i < 2; ++i) {
        if (in.holding[i] && was_[i]) { turn += std::remainder(in.hand[i] - before_[i], 6.283185307179586); ++hands; }
        was_[i] = in.holding[i];
        before_[i] = in.hand[i];
    }
    Output out;
    out.held = in.holding[0] || in.holding[1];
    if (out.held) { sign_ = in.sign; full_ = in.full; }
    if (hands && stage_ == DONE && in.settled) angle_ = (std::max)(-in.most, (std::min)(in.most, angle_ + turn / hands));
    else if (!out.held) angle_ -= std::copysign((std::min)(std::abs(angle_), 3.5 * dt), angle_);

    // Prendre le poste, une seule fois par prise : si le joueur le quitte lui-meme, ne pas l'y remettre.
    const unsigned long long spent = in.now - since_;
    const auto enter = [&](Stage stage) { stage_ = stage; since_ = in.now; };
    if (!out.held && stage_ != TAP) { stage_ = FREE; taps_ = 0; }
    switch (stage_) {
    case FREE: if (out.held) enter(in.seated ? DONE : REACH); break;
    case REACH: if ((in.aimed && spent > 80) || spent > 1200) enter(TAP); break;
    case TAP: out.seat_key = true; if (spent > 120) { ++taps_; enter(WAIT); } break;
    case WAIT: if (in.unsure) since_ = in.now; else if (in.seated && spent > 350) enter(DONE); else if (spent > 700) enter(taps_ < 3 ? REACH : DONE); break;
    case DONE: break;
    }
    seated_ = in.seated && (stage_ == DONE || stage_ == FREE);
    if (in.seated) out.steer = (std::max)(-1.0, (std::min)(1.0, sign_ * angle_ / full_));
    return out;
}
