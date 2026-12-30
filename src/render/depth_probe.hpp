// Mesure la distance du decor en quelques points de l'image, sans jamais faire attendre le jeu :
// les pixels demandes a une image sont recuperes trois lectures plus tard.
#pragma once
#include "render/stereo.hpp"
#include <windows.h>
#include <GL/gl.h>

class DepthProbe {
public:
    bool install();
    void want(const std::vector<cam::Vec3>& points) { wanted_ = points; }
    void forget() { wanted_.clear(); }
    // framebuffer : copie de la profondeur ; restore : framebuffer de lecture du jeu, remis ensuite.
    void read(GLuint framebuffer, GLuint restore, const stereo::View& view, int width, int height);
    bool result(std::vector<cam::Vec3>& points, std::vector<double>& clearance);
private:
    static constexpr int MOST = 64;
    struct Read { GLuint buffer = 0; std::vector<cam::Vec3> points; std::vector<double> range; std::vector<bool> valid; bool waiting = false; } reads_[4];
    unsigned index_ = 0;
    bool ready_ = false, turn_ = false;
    std::vector<cam::Vec3> wanted_;
};
