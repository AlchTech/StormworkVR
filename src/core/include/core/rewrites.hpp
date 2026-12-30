// Tampons que le jeu reecrit. Une corde ou des particules changent sans cesse : les relire ne servirait a rien. Un mur,
// lui, est reecrit quelques fois pendant le chargement, ou parce que le jeu reprend le numero d'un modele disparu, puis
// ne change plus : il ne faut surtout pas l'ecarter pour toujours. Calcul pur.
#pragma once
#include <unordered_map>

class Rewrites {
public:
    static constexpr unsigned long long SETTLED = 60;  // images sans changement : ce tampon est stable
    void next_frame() { ++frame_; }
    void note(unsigned buffer) {
        Change& change = changes_[buffer];
        change.count = frame_ - change.at < SETTLED ? change.count + 1 : 1;
        change.at = frame_;
    }
    bool restless(unsigned buffer) const {
        const auto change = changes_.find(buffer);
        return change != changes_.end() && change->second.count > 2 && frame_ - change->second.at < SETTLED;
    }
private:
    struct Change { int count = 0; unsigned long long at = 0; };
    std::unordered_map<unsigned, Change> changes_;
    unsigned long long frame_ = 1000;
};
