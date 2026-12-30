// Calculs de camera, sans OpenGL ni OpenXR. Matrices rangees par colonnes, comme OpenGL.
// Repere camera : x a droite, y en haut, -z devant ; 1 unite = 1 metre.
// Le monde de Stormworks est "main gauche" : ses matrices de vue contiennent un miroir (hand = -1).
#pragma once
#include <algorithm>
#include <cmath>

namespace cam {
struct Vec3 { double x = 0, y = 0, z = 0; };
inline double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline double length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 scale(Vec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

struct Mat4 {
    double m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    double& at(int row, int column) { return m[column * 4 + row]; }
    double at(int row, int column) const { return m[column * 4 + row]; }
    static Mat4 from(const float* f) { Mat4 r; for (int i = 0; i < 16; ++i) r.m[i] = f[i]; return r; }
    void to(float* f) const { for (int i = 0; i < 16; ++i) f[i] = float(m[i]); }
};
inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int c = 0; c < 4; ++c)
        for (int l = 0; l < 4; ++l) {
            double sum = 0;
            for (int k = 0; k < 4; ++k) sum += a.at(l, k) * b.at(k, c);
            r.at(l, c) = sum;
        }
    return r;
}
// Inverse d'une rotation + translation.
// Axes a angle droit, mais chacun a son echelle : le jeu ecrase ainsi son personnage a 60 % de sa hauteur quand il s'accroupit.
inline Mat4 scaled_inverse(const Mat4& a) {
    Mat4 r;
    for (int l = 0; l < 3; ++l) {
        const double k = 1 / (std::max)(1e-12, a.at(0, l) * a.at(0, l) + a.at(1, l) * a.at(1, l) + a.at(2, l) * a.at(2, l));
        for (int c = 0; c < 3; ++c) r.at(l, c) = k * a.at(c, l);
        r.at(l, 3) = -k * (a.at(0, l) * a.at(0, 3) + a.at(1, l) * a.at(1, 3) + a.at(2, l) * a.at(2, 3));
    }
    return r;
}
inline Mat4 rigid_inverse(const Mat4& a) {
    Mat4 r;
    for (int l = 0; l < 3; ++l)
        for (int c = 0; c < 3; ++c) r.at(l, c) = a.at(c, l);
    for (int l = 0; l < 3; ++l) r.at(l, 3) = -(a.at(0, l) * a.at(0, 3) + a.at(1, l) * a.at(1, 3) + a.at(2, l) * a.at(2, 3));
    return r;
}
inline Mat4 pose(double qx, double qy, double qz, double qw, Vec3 p) {
    // Quaternion fourni en simple precision : le normaliser, sinon l'erreur grandit loin de l'origine.
    const double n = 1 / std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
    qx *= n; qy *= n; qz *= n; qw *= n;
    Mat4 r;
    r.at(0, 0) = 1 - 2 * (qy * qy + qz * qz); r.at(0, 1) = 2 * (qx * qy - qz * qw); r.at(0, 2) = 2 * (qx * qz + qy * qw);
    r.at(1, 0) = 2 * (qx * qy + qz * qw); r.at(1, 1) = 1 - 2 * (qx * qx + qz * qz); r.at(1, 2) = 2 * (qy * qz - qx * qw);
    r.at(2, 0) = 2 * (qx * qz - qy * qw); r.at(2, 1) = 2 * (qy * qz + qx * qw); r.at(2, 2) = 1 - 2 * (qx * qx + qy * qy);
    r.at(0, 3) = p.x; r.at(1, 3) = p.y; r.at(2, 3) = p.z;
    return r;
}

// Projection du jeu : profondeur = (a * z + b) / -z.
struct Depth { double a = -1.0000025, b = -0.05; };
// Les shaders du jeu remplacent ensuite cette profondeur par un logarithme de la distance
// (rom/graphics/shaders/depth_utils.glslh) : c'est elle que contient le tampon. Resultat en metres.
inline double metres_from_depth(double stored) { return (std::exp2(stored * std::log2(20100 * 0.01 + 1)) - 1) / 0.01; }
struct Fov { double left = -1, right = 1, down = -1, up = 1; };  // tangentes des angles

inline Mat4 projection(const Fov& f, Depth d) {
    Mat4 r;
    r.at(0, 0) = 2 / (f.right - f.left); r.at(0, 2) = (f.right + f.left) / (f.right - f.left);
    r.at(1, 1) = 2 / (f.up - f.down);    r.at(1, 2) = (f.up + f.down) / (f.up - f.down);
    r.at(2, 2) = d.a; r.at(2, 3) = d.b;
    r.at(3, 2) = -1;  r.at(3, 3) = 0;
    return r;
}
// Inverse exacte de la projection ci-dessus (l'inversion generale perdrait en precision).
inline Mat4 projection_inverse(const Fov& f, Depth d) {
    Mat4 r;
    r.at(0, 0) = (f.right - f.left) / 2; r.at(0, 3) = (f.right + f.left) / 2;
    r.at(1, 1) = (f.up - f.down) / 2;    r.at(1, 3) = (f.up + f.down) / 2;
    r.at(2, 2) = 0;       r.at(2, 3) = -1;
    r.at(3, 2) = 1 / d.b; r.at(3, 3) = d.a / d.b;
    return r;
}

struct GameCamera {
    Mat4 view;                 // monde -> camera
    double fx = 1, fy = 1;     // facteurs de zoom de la projection
    Depth depth;
    double hand = 1;           // -1 si la vue contient un miroir
    Vec3 position() const { const Mat4 i = rigid_inverse(view); return {i.at(0, 3), i.at(1, 3), i.at(2, 3)}; }
    Vec3 forward() const { return {-view.at(2, 0), -view.at(2, 1), -view.at(2, 2)}; }
};

// Retrouve vue et projection dans mat_view_proj. Faux si ce n'est pas une perspective
// aux proportions de la fenetre (ombres, eau, interface...).
inline bool decompose(const float* vp, double aspect, GameCamera& out) {
    const Mat4 m = Mat4::from(vp);
    const auto row = [&](int l) { return Vec3{m.at(l, 0), m.at(l, 1), m.at(l, 2)}; };
    const Vec3 r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
    const double fx = length(r0), fy = length(r1);
    if (std::abs(length(r3) - 1) > 1e-3 || fx < 1e-3 || fy < 1e-3) return false;
    if (std::abs(fy / fx / aspect - 1) > 0.002) return false;
    const Vec3 right = scale(r0, 1 / fx), up = scale(r1, 1 / fy), back = scale(r3, -1 / length(r3));
    if (std::abs(dot(right, up)) > 1e-3 || std::abs(dot(right, back)) > 1e-3 || std::abs(dot(up, back)) > 1e-3) return false;
    out.hand = dot(cross(right, up), back) < 0 ? -1 : 1;
    out.fx = fx;
    out.fy = fy;
    // Position exacte : solution de [right; up; back] * p = -t (regle de Cramer).
    const Vec3 t{m.at(0, 3) / fx, m.at(1, 3) / fy, -m.at(3, 3)};
    const Vec3 c0 = cross(up, back), c1 = cross(back, right), c2 = cross(right, up);
    const double k = -1 / dot(right, c0);
    const Vec3 p{k * (t.x * c0.x + t.y * c1.x + t.z * c2.x), k * (t.x * c0.y + t.y * c1.y + t.z * c2.y), k * (t.x * c0.z + t.y * c1.z + t.z * c2.z)};
    // Les axes du jeu sont legerement de travers : les redresser sans deplacer la camera.
    const double lean = dot(up, back);
    Vec3 straight{up.x - lean * back.x, up.y - lean * back.y, up.z - lean * back.z};
    straight = scale(straight, 1 / length(straight));
    const Vec3 rows[3] = {scale(cross(straight, back), out.hand), straight, back};
    for (int l = 0; l < 3; ++l) {
        out.view.at(l, 0) = rows[l].x; out.view.at(l, 1) = rows[l].y; out.view.at(l, 2) = rows[l].z;
        out.view.at(l, 3) = -dot(rows[l], p);
    }
    out.depth.a = dot(r2, back);
    out.depth.b = m.at(2, 3) - out.depth.a * t.z;
    return true;
}

// Rotation (autour de l'oeil) qui remet la camera a l'horizontale en gardant son cap.
// Repere du monde -> repere tourne vers f. up : le haut voulu, vertical ou penche avec un vehicule.
inline Mat4 facing(Vec3 f, double hand, Vec3 up = {0, 1, 0}) {
    const double lift = dot(f, up);
    const Vec3 ahead{f.x - lift * up.x, f.y - lift * up.y, f.z - lift * up.z}, back = scale(ahead, -1 / length(ahead)), right = scale(cross(up, back), hand);
    Mat4 m;
    const Vec3 rows[3] = {right, up, back};
    for (int l = 0; l < 3; ++l) { m.at(l, 0) = rows[l].x; m.at(l, 1) = rows[l].y; m.at(l, 2) = rows[l].z; }
    return m;
}
inline Mat4 leveling(const GameCamera& camera, Vec3 f, Vec3 up = {0, 1, 0}) {  // f : cap voulu
    if (std::sqrt(f.x * f.x + f.z * f.z) < 0.05) return {};
    const Mat4 level = facing(f, camera.hand, up);
    Mat4 turn = camera.view;
    turn.at(0, 3) = turn.at(1, 3) = turn.at(2, 3) = 0;
    return level * rigid_inverse(turn);
}
inline Mat4 leveling(const GameCamera& camera) { return leveling(camera, camera.forward()); }

// Les yeux du personnage tournent autour de son cou : 15 cm le long du regard, axe 3 cm derriere le corps.
// Mesure dans le jeu, main visant de -117 a +58 degres et de -43 a +34 degres : axe fixe a 1 cm pres.
// Renvoie la position des yeux par rapport a cet axe, pour une direction de regard.
inline Vec3 eyes_from_neck(Vec3 forward) {
    const double flat = std::sqrt(forward.x * forward.x + forward.z * forward.z);
    if (flat < 1e-6) return {0, 0.15 * forward.y, 0};
    const double ahead = (-0.03 + 0.15 * flat - 0.01 * forward.y) / flat;
    return {forward.x * ahead, 0.15 * forward.y + 0.01 * flat, forward.z * ahead};
}

// Un oeil : ce qu'il faut pour remplacer la camera du jeu.
struct Eye {
    Fov fov;
    Mat4 from_game;  // repere de la camera qui a servi au rendu -> repere de l'oeil
    Mat4 from_base;  // idem depuis la camera du joueur (visee, interface), avant rotation par la tete

    void set(const Fov& tangents, const Mat4& eye_pose, const Mat4& level, const Mat4& to_base = {}) {
        fov = tangents;
        from_base = rigid_inverse(eye_pose) * level;
        from_game = from_base * to_base;
    }
    Mat4 view(const GameCamera& c) const { return from_game * c.view; }
    Mat4 view_projection(const GameCamera& c) const { return projection(fov, c.depth) * view(c); }
    Mat4 view_projection_inverse(const GameCamera& c) const { return rigid_inverse(view(c)) * projection_inverse(fov, c.depth); }
    Vec3 position(const GameCamera& c) const { const Mat4 i = rigid_inverse(view(c)); return {i.at(0, 3), i.at(1, 3), i.at(2, 3)}; }
    Vec3 forward(const GameCamera& c) const { const Mat4 v = view(c); return {-v.at(2, 0), -v.at(2, 1), -v.at(2, 2)}; }

    // Interface 2D posee sur un panneau dans l'axe de la camera du jeu : le viseur reste juste.
    Mat4 panel(const Mat4& interface_matrix, double half_width, double half_height, double distance) const {
        Mat4 place;
        place.at(0, 0) = half_width * distance;
        place.at(1, 1) = half_height * distance;
        place.at(2, 2) = 0;
        place.at(2, 3) = -distance;
        Mat4 r = projection(fov, Depth{}) * from_base * place * interface_matrix;
        // Garder l'ordre d'empilement d'origine : en un meme point, w est le meme pour tous.
        for (int c = 0; c < 4; ++c) r.at(2, c) = 0.1 * distance * interface_matrix.at(2, c);
        return r;
    }
};
}  // namespace cam
