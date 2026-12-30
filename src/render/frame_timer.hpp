// Mesure le temps passe par le jeu, par la relecture et par la carte graphique.
#pragma once
#include "core/log.hpp"
#include <windows.h>
#include <GL/gl.h>
#include <string>

class FrameTimer {
public:
    void install();
    void begin();       // debut de l'image
    void left_done();   // oeil gauche dessine
    void right_done();  // oeil droit dessine
    bool due() const { return GetTickCount64() >= report_at_; }
    void report(const std::string& details, Log log);
private:
    static double since(LARGE_INTEGER from);
    void stamp(int step);
    void collect();
    // Horloge de la carte graphique : debut, fin de l'oeil gauche, fin de l'oeil droit. Lue 4 images plus tard.
    GLuint clocks_[4][3]{};
    bool used_[4] = {}, ready_ = false;
    unsigned index_ = 0, frames_ = 0, gpu_frames_ = 0;
    LARGE_INTEGER began_{}, replay_{};
    double game_ms_ = 0, replay_ms_ = 0, gpu_ms_[2] = {};
    ULONGLONG report_at_ = 0;
};
