// A quelles places de manette repondre, et le jeu nous lit-il vraiment ?
// Steam peut brancher sa propre manette : le jeu ecoute alors une autre place que la premiere. Nos commandes
// s'ajoutent donc a toutes les places que le jeu consulte, et une place qu'il a connue ne disparait plus.
#pragma once
#include <atomic>

class PadPresence {
public:
    static constexpr unsigned PLACES = 4;
    // real : une vraie manette est a cette place. Vrai : repondre « branchee ».
    bool present(unsigned place, bool real) {
        if (place >= PLACES) return real;
        if (real) known_[place] = true;
        return place == 0 || known_[place];
    }
    // GLFW ne lit que les places qu'il croit branchees : une place lue est donc connue du jeu.
    void polled(unsigned place) { if (place < PLACES) { ++polls_[place]; known_[place] = true; } }
    long polls(unsigned place) const { return polls_[place]; }
    // A appeler a chaque image : le jeu a-t-il lu une manette depuis une demi-seconde ?
    bool read(unsigned long long now) {
        long sum = 0;
        for (const auto& p : polls_) sum += p;
        if (sum != last_sum_) { last_sum_ = sum; last_at_ = now; }
        return last_at_ && now - last_at_ < 500;
    }
private:
    std::atomic<bool> known_[PLACES]{};
    std::atomic<long> polls_[PLACES]{};
    long last_sum_ = 0;
    unsigned long long last_at_ = 0;
};
