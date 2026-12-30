// Ou passe le temps d'une image : parts successives, moyennees puis notees au journal.
#pragma once
#include <chrono>
#include <cstdio>
#include <string>

class Stopwatch {
public:
    enum Part { WAIT, MOD, GAME, SEND, PARTS };  // attente du casque, notre travail, le jeu, copie et envoi
    // Fin de cette part : tout le temps ecoule depuis la precedente lui revient.
    void lap(Part part) {
        const auto now = std::chrono::steady_clock::now();
        if (started_) spent_[part] += std::chrono::duration<double, std::milli>(now - last_).count();
        last_ = now;
        started_ = true;
        if (part == SEND) ++frames_;
    }
    void pause() { started_ = false; }           // casque pose : ne pas compter l'attente
    std::string report() {
        if (!frames_) return {};
        char line[160];
        std::snprintf(line, sizeof(line), "temps par image : casque attendu %.1f ms, mod %.1f, jeu %.1f, envoi %.1f", spent_[WAIT] / frames_, spent_[MOD] / frames_, spent_[GAME] / frames_, spent_[SEND] / frames_);
        for (double& s : spent_) s = 0;
        frames_ = 0;
        return line;
    }
private:
    std::chrono::steady_clock::time_point last_;
    double spent_[PARTS] = {};
    unsigned frames_ = 0;
    bool started_ = false;
};
