#include "headset/panel.hpp"
#include "core/help_pages.hpp"
#include "core/words.hpp"
#include <windows.h>
#include <GL/gl.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace {
constexpr COLORREF INK = RGB(236, 240, 245), SOFT = RGB(158, 170, 184), PAPER = RGB(24, 28, 34), LINE = RGB(48, 56, 67), BLUE = RGB(64, 148, 230), DARK = RGB(40, 48, 59), HEAD = RGB(14, 22, 34), ORANGE = RGB(255, 154, 46), RED = RGB(214, 82, 74);

std::wstring wide(const std::string& text) {
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring out(size_t(size), L' ');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), out.data(), size);
    return out;
}

// Feuille de dessin Windows, copiee ensuite dans une texture.
class Sheet {
    HDC dc_ = CreateCompatibleDC(nullptr);
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ old_ = nullptr;
    int width_, height_;
    BYTE* pixels_ = nullptr;
public:
    Sheet(int width, int height) : width_(width), height_(height) {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, height, 1, 32, BI_RGB};
        bitmap_ = CreateDIBSection(dc_, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels_), nullptr, 0);
        old_ = SelectObject(dc_, bitmap_);
        SetBkMode(dc_, TRANSPARENT);
    }
    ~Sheet() { SelectObject(dc_, old_); DeleteObject(bitmap_); DeleteDC(dc_); }
    Sheet(const Sheet&) = delete;
    Sheet& operator=(const Sheet&) = delete;
    void box(int left, int top, int right, int bottom, COLORREF fill, int round = 0) {
        const HBRUSH brush = CreateSolidBrush(fill);
        const HPEN pen = CreatePen(PS_SOLID, 1, fill);
        const HGDIOBJ b = SelectObject(dc_, brush), p = SelectObject(dc_, pen);
        RoundRect(dc_, left, top, right, bottom, round, round);
        SelectObject(dc_, b); SelectObject(dc_, p);
        DeleteObject(brush); DeleteObject(pen);
    }
    void line(int x0, int y0, int x1, int y1, COLORREF color, int thick = 2) {
        const HPEN pen = CreatePen(PS_SOLID, thick, color);
        const HGDIOBJ old = SelectObject(dc_, pen);
        MoveToEx(dc_, x0, y0, nullptr);
        LineTo(dc_, x1, y1);
        SelectObject(dc_, old);
        DeleteObject(pen);
    }
    void circle(int x, int y, int radius, COLORREF fill) { box(x - radius, y - radius, x + radius, y + radius, fill, radius * 2); }
    void write(const std::string& text, int left, int top, int right, int bottom, int size, COLORREF color, UINT align = DT_LEFT, bool bold = false) {
        const HFONT font = CreateFontW(-size, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
        const HGDIOBJ old = SelectObject(dc_, font);
        SetTextColor(dc_, color);
        RECT area{left, top, right, bottom};
        const std::wstring w = wide(words::said(text));
        DrawTextW(dc_, w.c_str(), int(w.size()), &area, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc_, old);
        DeleteObject(font);
    }
    void icon(wchar_t glyph, int left, int top, int right, int bottom, int size, COLORREF color) {
        // Windows 11, sinon Windows 10 : memes numeros.
        HFONT font = CreateFontW(-size, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe Fluent Icons");
        HGDIOBJ old = SelectObject(dc_, font);
        wchar_t face[64]{};
        GetTextFaceW(dc_, 64, face);
        if (wcscmp(face, L"Segoe Fluent Icons")) {
            SelectObject(dc_, old);
            DeleteObject(font);
            font = CreateFontW(-size, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe MDL2 Assets");
            old = SelectObject(dc_, font);
        }
        SetTextColor(dc_, color);
        RECT area{left, top, right, bottom};
        DrawTextW(dc_, &glyph, 1, &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc_, old);
        DeleteObject(font);
    }
    void logo(int left, int top, int size) {
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&wide), &self);
        const HICON image = static_cast<HICON>(LoadImageW(self, MAKEINTRESOURCEW(2), IMAGE_ICON, size, size, 0));
        if (!image) return;
        DrawIconEx(dc_, left, top, image, size, size, 0, nullptr, DI_NORMAL);
        DestroyIcon(image);
    }
    int length(const std::string& text, int size, bool bold = false) {
        const HFONT font = CreateFontW(-size, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
        const HGDIOBJ old = SelectObject(dc_, font);
        SIZE s{};
        const std::wstring w = wide(words::said(text));
        GetTextExtentPoint32W(dc_, w.c_str(), int(w.size()), &s);
        SelectObject(dc_, old);
        DeleteObject(font);
        return s.cx;
    }
    void store(GLuint texture, BYTE alpha) {
        GdiFlush();
        for (int i = 0; i < width_ * height_; ++i) pixels_[i * 4 + 3] = alpha;
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, 0x8191 /* GENERATE_MIPMAP */, GL_TRUE);  // texte lisible de loin
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /* CLAMP_TO_EDGE */);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width_, height_, 0, 0x80E1 /* BGRA */, GL_UNSIGNED_BYTE, pixels_);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
};

constexpr int LEFT = VrMenu::SIDE + 18, TOP = VrMenu::HEADER + 18;

// Manettes Quest dessinees, puis la fonction de chaque commande.
void draw_controllers(Sheet& s, bool bench) {
    for (int side = 0; side < 2; ++side) {
        const int c = LEFT + (side ? 690 : 230), m = side ? 1 : -1, t = TOP - 10;
        s.box(c + m * 24 - 28, t, c + m * 24 + 28, t + 40, LINE, 24);           // gachette
        s.box(c + m * 66 - 14, t + 58, c + m * 66 + 14, t + 112, LINE, 20);     // poignee
        s.box(c - 66, t + 22, c + 66, t + 186, DARK, 110);                      // tete
        s.box(c + m * 4 - 36, t + 150, c + m * 4 + 36, t + 236, DARK, 50);      // manche
        s.circle(c + m * 14, t + 90, 28, LINE);
        s.circle(c + m * 14, t + 90, 17, SOFT);
        s.circle(c - m * 38, t + 66, 18, side ? BLUE : ORANGE);                 // Y ouvre ce menu : le faire ressortir
        s.circle(c - m * 26, t + 112, 18, BLUE);
        s.write(side ? "B" : "Y", c - m * 38 - 18, t + 48, c - m * 38 + 18, t + 84, 24, INK, DT_CENTER, true);
        s.write(side ? "A" : "X", c - m * 26 - 18, t + 94, c - m * 26 + 18, t + 130, 24, INK, DT_CENTER, true);
        if (!side) s.circle(c + 26, t + 154, 9, SOFT);
        s.write(side ? "Droite" : "Gauche", side ? c + 90 : LEFT, t, side ? c + 220 : c - 90, t + 40, 30, SOFT, side ? DT_RIGHT : DT_LEFT, true);
        const help::Line* notes = bench ? (side ? help::BENCH_RIGHT : help::BENCH_LEFT) : side ? help::RIGHT : help::LEFT;
        for (int i = 0; i < 8; ++i) {
            const int x = LEFT + (side ? 474 : 4), y = t + 246 + i * 46;
            s.write(notes[i].what, x, y, x + 160, y + 44, 30, !side && i == 6 ? ORANGE : BLUE, DT_LEFT, true);
            s.write(notes[i].how, x + 160, y, x + 450, y + 44, 30, INK);
        }
    }
}

void draw_gestures(Sheet& s) {
    int y = TOP - 8;
    for (const help::Line& line : help::GESTURES) {
        s.write(line.what, LEFT + 4, y, LEFT + 270, y + 40, 30, BLUE, DT_LEFT, true);
        s.write(line.how, LEFT + 270, y, VrMenu::WIDTH - 16, y + 40, 30, INK);
        y += 38;
    }
}

// Une touche : enfoncee, elle s'eclaire.
void draw_key(Sheet& s, const VrMenu::Element& e, bool here) {
    const VrMenu::Box& b = e.box;
    s.box(b.x, b.y, b.x + b.w, b.y + b.h, here ? BLUE : DARK, 18);
    if (e.icon) s.icon(e.icon, b.x, b.y, b.x + b.w, b.y + b.h, 34, INK);
    else s.write(e.label, b.x, b.y, b.x + b.w, b.y + b.h, b.h > 150 && e.label.size() == 1 ? 90 : 38, INK, DT_CENTER, true);
}

void draw_menu(Sheet& s, const VrMenu& menu, const Settings& settings, bool free) {
    using M = VrMenu;
    using E = M::Element;
    s.box(0, 0, M::WIDTH, menu.bottom(), PAPER);
    s.box(0, 0, M::WIDTH, M::HEADER, HEAD);
    if (!menu.light()) s.box(0, M::HEADER, M::SIDE, M::HEIGHT, HEAD);
    if (!menu.bar()) {
    s.logo(18, 10, 68);
    s.write("Stormwork", 100, 0, 400, M::HEADER, 40, INK, DT_LEFT, true);
    s.write("VR", 100 + s.length("Stormwork", 40, true), 0, 500, M::HEADER, 40, ORANGE, DT_LEFT, true);
    s.write(free ? "Poign\xC3\xA9" "e sur ce bandeau : d\xC3\xA9placer" : "Baisser le bras : fermer", 500, 0, M::WIDTH - (menu.light() ? 100 : 172), M::HEADER, 25, SOFT, DT_RIGHT);
    }
    const auto all = menu.elements();
    for (int i = 0; i < int(all.size()); ++i) {
        const E& e = all[size_t(i)];
        const M::Box& b = e.box;
        const bool here = menu.hovered() == i;
        const int right = b.x + b.w, bottom = b.y + b.h;
        switch (e.kind) {
        case E::TAB: {
            const bool current = e.page == menu.page();
            if (current || here) s.box(b.x, b.y, right, bottom, current ? BLUE : DARK, 20);
            s.icon(e.icon, b.x + 6, b.y, b.x + 74, bottom, 36, current || here ? INK : SOFT);
            s.write(e.label, b.x + 78, b.y, right, bottom, 31, current || here ? INK : SOFT, DT_LEFT, current);
            break;
        }
        case E::CLOSE:
            s.box(b.x, b.y, right, bottom, here ? RED : DARK, 20);
            s.icon(e.action == M::BIG && free ? wchar_t(0xE73F) : e.icon, b.x, b.y, right, bottom, 28, INK);
            break;
        case E::ICON: {
            const bool large = b.h > 200;
            s.box(b.x, b.y, right, bottom, here ? BLUE : DARK, 30);
            s.icon(e.action == M::BIG && free ? wchar_t(0xE73F) : e.icon, b.x, b.y + (large ? 14 : 8), right, b.y + (large ? 140 : 88), large ? 104 : 60, here ? INK : e.action == M::SHUT ? RED : ORANGE);
            s.write(e.action == M::BIG && free ? "Au bras" : e.label, b.x, b.y + (large ? 142 : 88), right, bottom - 8, large ? 66 : 40, INK, DT_CENTER, true);
            break;
        }
        case E::TILE:
            s.box(b.x, b.y, right, bottom, here ? BLUE : DARK, 34);
            s.icon(e.action == M::BIG && free ? wchar_t(0xE73F) : e.icon, b.x, b.y + 30, right, b.y + 180, 84, here ? INK : e.action == M::LEAVE_VR ? RED : ORANGE);
            s.write(e.action == M::BIG && free ? "Au bras" : e.label, b.x, b.y + 186, right, bottom - 24, 27, INK, DT_CENTER, true);
            break;
        case E::BUTTON:
            s.box(b.x, b.y, right, bottom, here ? BLUE : DARK, 20);
            s.icon(e.icon, b.x + 10, b.y, b.x + 84, bottom, 34, here ? INK : ORANGE);
            s.write(e.label, b.x + 92, b.y, right, bottom, 34, INK);
            break;
        case E::KEY: draw_key(s, e, here); break;
        case E::SWITCH: {
            if (here) s.box(b.x, b.y, right, bottom, DARK, 18);
            s.write(e.label, b.x + 16, b.y, b.x + 700, bottom, 35, INK);
            const bool on = settings.*e.entry->value != 0;
            const int middle = b.y + b.h / 2, x = right - 118;
            s.write(on ? "oui" : "non", x - 110, b.y, x - 16, bottom, 32, on ? INK : SOFT, DT_RIGHT);
            s.box(x, middle - 22, x + 92, middle + 22, on ? BLUE : LINE, 44);
            s.circle(on ? x + 69 : x + 23, middle, 17, INK);
            break;
        }
        case E::SLIDER: {
            if (here) s.box(b.x, b.y, right, bottom, DARK, 18);
            s.write(e.label, b.x + 16, b.y, b.x + 366, bottom, 35, INK);
            const auto button = [&](const M::Box& r, const char* sign, bool lit) {
                s.box(r.x, r.y, r.x + r.w, r.y + r.h, lit ? BLUE : LINE, 18);
                s.write(sign, r.x, r.y - 4, r.x + r.w, r.y + r.h - 4, 40, INK, DT_CENTER, true);
            };
            button(e.minus(), "\xE2\x88\x92", here && menu.part() == -1);
            button(e.plus(), "+", here && menu.part() == 1);
            const M::Box t = e.track();
            const Settings::Entry& entry = *e.entry;
            const auto spot = [&](int value) { return t.x + 14 + (t.w - 28) * (value - entry.lowest) / (entry.highest - entry.lowest); };
            const int middle = t.y + t.h / 2, at = spot(settings.*entry.value), usual = spot(Settings{}.*entry.value);
            s.box(t.x, middle - 6, t.x + t.w, middle + 6, LINE, 12);
            s.box((std::min)(at, usual), middle - 6, (std::max)(at, usual) + 1, middle + 6, BLUE);  // ecart avec le reglage d'origine
            s.box(usual - 2, middle - 13, usual + 2, middle + 13, SOFT);
            s.circle(at, middle, here && menu.part() == 2 ? 19 : 15, here && menu.part() == 2 ? ORANGE : INK);
            s.write(settings.shown(entry), t.x + t.w, b.y, e.plus().x, bottom, 32, INK, DT_CENTER);
            break;
        }
        }
    }
    if (menu.light()) return;
    s.write("\xC2\xA9 2026", 14, 652, M::SIDE - 14, 682, 21, SOFT, DT_CENTER);
    s.write("J\xC3\xA9r\xC3\xA9my", 14, 682, M::SIDE - 14, 712, 21, SOFT, DT_CENTER);
    s.write("Salettes-Wozniak", 14, 712, M::SIDE - 14, 742, 21, SOFT, DT_CENTER);
    if (menu.page() == M::CONTROLS) draw_controllers(s, menu.at_bench);
    if (menu.page() == M::GESTURES) draw_gestures(s);
    const std::string about = menu.about();
    s.box(M::SIDE, M::FOOTER, M::WIDTH, M::FOOTER + 2, LINE);
    s.write(about.empty() ? "Viser et presser la g\xC3\xA2" "chette, ou toucher du doigt" : about, LEFT + 4, M::FOOTER, M::WIDTH - 10, M::HEIGHT, 29, about.empty() ? SOFT : INK);
}

void quad(GLuint texture, const cam::Fov& fov, const cam::Mat4& model_to_eye, double width, double height, double used = 1, double from = 0, double light = 1) {  // du haut : de quelle part a quelle part montrer
    float m[16];
    glMatrixMode(GL_PROJECTION);
    cam::projection(fov, {-1.0002, -0.02}).to(m);
    glLoadMatrixf(m);
    glMatrixMode(GL_MODELVIEW);
    model_to_eye.to(m);
    glLoadMatrixf(m);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
    glColor4d(light, light, light, 1);
    glBegin(GL_QUADS);  // l'image de Windows est rangee de bas en haut, comme OpenGL
    const double low = height / 2 - height * used, high = height / 2 - height * from;
    glTexCoord2d(0, 1 - used); glVertex3d(-width / 2, low, 0);
    glTexCoord2d(1, 1 - used); glVertex3d(width / 2, low, 0);
    glTexCoord2d(1, 1 - from); glVertex3d(width / 2, high, 0);
    glTexCoord2d(0, 1 - from); glVertex3d(-width / 2, high, 0);
    glEnd();
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
}
}  // namespace

bool panel::touch(const cam::Mat4& place, double size, cam::Vec3 tip, double& x, double& y, double& depth) {
    const cam::Mat4 b = cam::rigid_inverse(place);
    const auto line = [&](int l) { return b.at(l, 0) * tip.x + b.at(l, 1) * tip.y + b.at(l, 2) * tip.z + b.at(l, 3); };
    x = line(0) / size + 0.5;
    y = 0.5 - line(1) / (size * VrMenu::HEIGHT / VrMenu::WIDTH);
    depth = -line(2);
    return x >= 0 && x <= 1 && y >= 0 && y <= 1 && depth > -0.05 && depth < 0.06;
}

bool panel::hit(const cam::Mat4& place, double size, cam::Vec3 from, cam::Vec3 way, double& x, double& y, double& distance) {
    const cam::Mat4 back = cam::rigid_inverse(place);
    const auto turn = [&](cam::Vec3 v, double w) { return cam::Vec3{back.at(0, 0) * v.x + back.at(0, 1) * v.y + back.at(0, 2) * v.z + w * back.at(0, 3), back.at(1, 0) * v.x + back.at(1, 1) * v.y + back.at(1, 2) * v.z + w * back.at(1, 3), back.at(2, 0) * v.x + back.at(2, 1) * v.y + back.at(2, 2) * v.z + w * back.at(2, 3)}; };
    const cam::Vec3 o = turn(from, 1), d = turn(way, 0);
    if (d.z > -0.05 || o.z < 0) return false;
    distance = -o.z / d.z;
    x = (o.x + d.x * distance) / size + 0.5;
    y = 0.5 - (o.y + d.y * distance) / (size * VrMenu::HEIGHT / VrMenu::WIDTH);
    return x >= 0 && x <= 1 && y >= 0 && y <= 1;
}

void panel::draw(const VrMenu& menu, const Settings& settings, const cam::Fov& fov, const cam::Mat4& eye, const cam::Mat4& place, double size, bool free) {
    struct Drawn { GLuint texture = 0; int version = -1; bool free = true, at_seat = false, at_bench = false, english = false; };
    static std::map<const VrMenu*, Drawn> all;  // plusieurs a la fois : un menu, une barre, le clavier
    Drawn& drawn = all[&menu];
    if (!drawn.texture) glGenTextures(1, &drawn.texture);
    if (drawn.version != menu.version() || drawn.free != free || drawn.at_seat != menu.at_seat || drawn.at_bench != menu.at_bench || drawn.english != words::english()) {
        drawn = {drawn.texture, menu.version(), free, menu.at_seat, menu.at_bench, words::english()};
        Sheet sheet(VrMenu::WIDTH, VrMenu::HEIGHT);
        draw_menu(sheet, menu, settings, free);
        sheet.store(drawn.texture, free ? 242 : 255);
    }
    quad(drawn.texture, fov, cam::rigid_inverse(eye) * place, size, size * VrMenu::HEIGHT / VrMenu::WIDTH, double(menu.bottom()) / VrMenu::HEIGHT, double(menu.top()) / VrMenu::HEIGHT);
}

void panel::picture(unsigned texture, const cam::Fov& fov, const cam::Mat4& eye, const cam::Mat4& place, double width, double height, double light) {
    quad(texture, fov, cam::rigid_inverse(eye) * place, width, height, 1, 0, light);
}

void panel::slab(const cam::Fov& fov, const cam::Mat4& eye, const cam::Mat4& place, double width, double height) {
    static GLuint plain = 0;
    if (!plain) {
        const unsigned char grey[4] = {255, 255, 255, 255};
        glGenTextures(1, &plain);
        glBindTexture(GL_TEXTURE_2D, plain);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, grey);
    }
    const cam::Mat4 back = cam::rigid_inverse(eye) * place;
    quad(plain, fov, back * cam::pose(0, 0, 0, 1, {0, 0, -0.012}), width + 0.016, height + 0.016, 1, 0, 0.16);
    quad(plain, fov, back * cam::pose(0, 0, 0, 1, {0, 0, -0.004}), width + 0.010, height + 0.010, 1, 0, 0.27);
    quad(plain, fov, back, width, height, 1, 0, 0.05);
}

void panel::glow(const cam::Fov& fov, const cam::Mat4& eye, const cam::Vec3& at, double radius, bool red, double shown) {
    float m[16];
    glMatrixMode(GL_PROJECTION);
    cam::projection(fov, {-1.0002, -0.02}).to(m);
    glLoadMatrixf(m);
    cam::Mat4 seen = cam::rigid_inverse(eye) * cam::pose(0, 0, 0, 1, at);
    for (int c = 0; c < 3; ++c) for (int l = 0; l < 3; ++l) seen.at(l, c) = c == l;
    seen.to(m);
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(m);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const double tint[2][3] = {{0.35, 1.0, 0.45}, {1.0, 0.16, 0.10}};
    for (const auto& [size, alpha, white] : {std::tuple{2.2, 0.22, 0.0}, {1.0, 1.0, 0.0}, {0.45, 0.8, 0.75}}) {  // un halo, le point, son coeur plus clair
        glBegin(GL_TRIANGLE_FAN);
        glColor4d(tint[red][0] + (1 - tint[red][0]) * white, tint[red][1] + (1 - tint[red][1]) * white, tint[red][2] + (1 - tint[red][2]) * white, alpha * shown);
        glVertex3d(0, 0, 0);
        if (size > 2) glColor4d(tint[red][0], tint[red][1], tint[red][2], 0);
        for (int i = 0; i <= 20; ++i) { const double a = 6.283185307 * i / 20; glVertex3d(size * radius * std::cos(a), size * radius * std::sin(a), 0); }
        glEnd();
    }
    glDisable(GL_BLEND);
    glColor4d(1, 1, 1, 1);
}

void panel::eyepiece(const cam::Fov& fov, double iris) {
    float m[16];
    glMatrixMode(GL_PROJECTION);
    cam::projection(fov, {-1.0002, -0.02}).to(m);
    glLoadMatrixf(m);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const double soft = (std::min)(iris, 0.03), rims[4] = {iris - soft, iris, iris + 0.001, 9}, dark[4] = {0, 1, 1, 1};
    for (int band = 0; band < 3; ++band) {
        glBegin(GL_TRIANGLE_STRIP);
        for (int i = 0; i <= 64; ++i) for (int k = band; k < band + 2; ++k) { const double a = 6.283185307 * i / 64; glColor4d(0, 0, 0, dark[k]); glVertex3d(rims[k] * std::cos(a), rims[k] * std::sin(a), -1); }
        glEnd();
    }
    glDisable(GL_BLEND);
    glColor4d(1, 1, 1, 1);
}

void panel::ring(const cam::Fov& fov, const cam::Mat4& eye, const cam::Mat4& place, double radius, bool hot, double shown) {
    float m[16];
    glMatrixMode(GL_PROJECTION);
    cam::projection(fov, {-1.0002, -0.02}).to(m);
    glLoadMatrixf(m);
    glMatrixMode(GL_MODELVIEW);
    (cam::rigid_inverse(eye) * place).to(m);
    glLoadMatrixf(m);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const auto band = [&](double from, double to, double red, double green, double blue, double alpha) {
        glColor4d(red, green, blue, alpha * shown);
        glBegin(GL_TRIANGLE_STRIP);
        for (int i = 0; i <= 48; ++i) { const double a = 6.283185307 * i / 48; glVertex3d(from * std::cos(a), from * std::sin(a), 0); glVertex3d(to * std::cos(a), to * std::sin(a), 0); }
        glEnd();
    };
    const double r = radius * (0.6 + 0.4 * shown);
    band(r - 0.0075, r + 0.0035, 0, 0, 0, 0.45);  // un lisere sombre : lisible aussi sur du blanc
    if (hot) { band(0, r - 0.006, 1, 0.55, 0.08, 0.22); band(r - 0.006, r + 0.002, 1, 0.55, 0.08, 1); }
    else band(r - 0.0055, r + 0.0015, 1, 1, 1, 0.95);
    glDisable(GL_BLEND);
    glColor4d(1, 1, 1, 1);
}

void panel::label(const char* text, const cam::Fov& fov, const cam::Mat4& eye, cam::Vec3 at) {
    struct Tag { GLuint texture = 0; int width = 0, lines = 1; };
    static std::map<std::string, Tag> tags;
    constexpr int HIGH = 64;
    const std::string said = words::said(text);
    Tag& tag = tags[said];
    if (!tag.texture) {
        std::vector<std::string> lines(1);
        for (const char* c = said.c_str(); *c; ++c) if (*c == '\n') lines.emplace_back(); else lines.back() += *c;
        tag.lines = int(lines.size());
        { Sheet ruler(8, 8); for (const std::string& line : lines) tag.width = (std::max)(tag.width, ruler.length(line.c_str(), 34) + 44); }
        Sheet sheet(tag.width, HIGH * tag.lines);
        sheet.box(0, 0, tag.width, HIGH * tag.lines, PAPER);
        sheet.box(0, HIGH * tag.lines - 5, tag.width, HIGH * tag.lines, BLUE);
        for (int i = 0; i < tag.lines; ++i) sheet.write(lines[size_t(i)].c_str(), 0, i * HIGH, tag.width, (i + 1) * HIGH - 5, 34, INK, DT_CENTER);
        glGenTextures(1, &tag.texture);
        sheet.store(tag.texture, 225);
    }
    // Face a l'oeil ; a la taille, elle se couche assez pour etre lue d'en haut.
    const double x = eye.at(0, 3) - at.x, y = eye.at(1, 3) - at.y, z = eye.at(2, 3) - at.z, yaw = std::atan2(x, z), tilt = -0.85 * std::atan2(y, std::hypot(x, z)), high = 0.026;
    quad(tag.texture, fov, cam::rigid_inverse(eye) * cam::pose(0, std::sin(yaw / 2), 0, std::cos(yaw / 2), at) * cam::pose(std::sin(tilt / 2), 0, 0, std::cos(tilt / 2), {}), high * tag.width / HIGH, high * tag.lines);
}
