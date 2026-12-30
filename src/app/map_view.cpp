#include "map_view.hpp"
#include "headset/panel.hpp"
#include <windows.h>
#include <GL/gl.h>

void MapView::copy(Picture& to, bool soft) {
    GLint view[4];
    glGetIntegerv(GL_VIEWPORT, view);
    RECT area{};
    if (const HWND window = WindowFromDC(wglGetCurrentDC())) GetClientRect(window, &area);
    const int width = area.right > 0 ? area.right : view[2], height = area.bottom > 0 ? area.bottom : view[3];
    if (!to.texture) glGenTextures(1, &to.texture);
    glBindTexture(GL_TEXTURE_2D, to.texture);
    if (to.width != width || to.height != height) {
        to.width = width, to.height = height;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, 0x8191 /* GENERATE_MIPMAP */, GL_TRUE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /* CLAMP_TO_EDGE */);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
        if (soft) glTexParameterf(GL_TEXTURE_2D, 0x8501 /* LOD_BIAS */, 4.0f);  // floue : nos bras d'alors y sont aussi
        glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, width, height, 0);
    } else glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
    glBindTexture(GL_TEXTURE_2D, 0);
    to.known = true;
}

void MapView::remember(int eye, const Headset::Eye& seen) { copy(seen_[eye], true); seen_[eye].eye = seen; }
void MapView::take() { copy(map_, false); }

void MapView::draw(const Headset::Eye& eye, int which, const PlayerPanel& panel, const cam::Mat4* tablet) const {
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (const Picture& then = seen_[which]; then.known) {  // au loin, dans le sens ou il a ete vu
        constexpr double FAR_AWAY = 20;
        const cam::Fov& f = then.eye.fov;
        cam::Mat4 place = then.eye.pose;
        for (int l = 0; l < 3; ++l) place.at(l, 3) = eye.pose.at(l, 3);
        panel::picture(then.texture, eye.fov, eye.pose, place * cam::pose(0, 0, 0, 1, {(f.left + f.right) / 2 * FAR_AWAY, (f.down + f.up) / 2 * FAR_AWAY, -FAR_AWAY}), (f.right - f.left) * FAR_AWAY, (f.up - f.down) * FAR_AWAY, 0.45);
    }
    if (tablet) panel::slab(eye.fov, eye.pose, *tablet, panel.width(), panel.width() * PlayerPanel::SHAPE);
    if (panel.screen.shown && map_.known) panel::picture(map_.texture, eye.fov, eye.pose, panel.screen.place, panel.screen.width, panel.screen.height);
}
