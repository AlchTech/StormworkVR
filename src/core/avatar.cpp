#include "core/avatar.hpp"
#include "core/footwork.hpp"
#include "core/limb.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

using cam::Mat4;
using cam::Vec3;
using namespace limb;
namespace {
constexpr double SOLE = 0.018;       // metres : l'articulation du pied du jeu, au-dessus de sa semelle
constexpr double LEAN = 0.35;        // au-dela, ce n'est plus se pencher, c'est se deplacer
constexpr double HIPS_FOLLOW = 0.30; // part du deplacement de la tete que prend le bassin
constexpr double BOW = 0.72, BOW_BY = 0.50;  // radians dont le dos se penche en se baissant ; pour cette descente
constexpr double HEELS = 0.17;       // le bassin au-dessus du sol, au plus bas
constexpr double FLEXES = 0.60;      // radians : au-dela, la cheville ne plie plus, le talon se leve
constexpr double UPRIGHT = 0.565;    // des hanches aux chevilles du jeu : 61 cm debout, 38 a 52 sur ses sieges
constexpr double TWIST = 0.70;       // assis, de combien le buste tourne sur le bassin
constexpr double SHRUG = 0.045;      // metres dont l'epaule avance vers la main
constexpr double FOLLOWS = 0.6;      // part de la main dans la place du coude ; sous 1, il ne bascule jamais
constexpr double TURNS = 2.1;        // radians : jusqu'ou une main tourne autour de l'avant-bras
constexpr double TWISTS = 0.80;      // part de la main dans la rotation de l'avant-bras

double smooth(double t) { t = (std::max)(0.0, (std::min)(1.0, t)); return t * t * (3 - 2 * t); }
double held(double v, double lo, double hi) { return (std::max)(lo, (std::min)(hi, v)); }
Vec3 mix(Vec3 a, Vec3 b, double k) { return add(cam::scale(a, 1 - k), cam::scale(b, k)); }
Mat4 spin_x(double a) { return columns({1, 0, 0}, {0, std::cos(a), std::sin(a)}, {0, -std::sin(a), std::cos(a)}); }

// La plus petite rotation qui amene le haut sur ce sens.
Mat4 tilt(Vec3 up) {
    const Vec3 u = unit(up), axis = cam::cross({0, 1, 0}, u);
    const double s = cam::length(axis);
    if (s < 1e-6) return {};
    const double half = std::atan2(s, u.y) / 2, k = std::sin(half) / s;
    return cam::pose(axis.x * k, axis.y * k, axis.z * k, std::cos(half), {});
}
// Articulation du milieu, pliee vers pole.
Vec3 middle(Vec3 from, Vec3 to, double a, double b, Vec3 pole) {
    const Vec3 way = sub(to, from);
    const double d = (std::max)(1e-4, cam::length(way));
    const Vec3 x = cam::scale(way, 1 / d);
    if (d >= a + b) return add(from, cam::scale(x, d * a / (a + b)));
    const double near_enough = (std::max)(d, std::abs(a - b) + 1e-4), along = held((a * a - b * b + near_enough * near_enough) / (2 * near_enough), -a, a);
    Vec3 out = sub(pole, cam::scale(x, cam::dot(pole, x)));
    if (cam::length(out) < 1e-4) out = cam::cross(x, {1, 0, 0});
    return add(from, add(cam::scale(x, along), cam::scale(unit(out), std::sqrt((std::max)(0.0, a * a - along * along)))));
}
// Accroupi, le jeu ecrase son personnage a 60 % de sa hauteur : la matrice du modele n'est pas rigide (releve du 29/12).
Mat4 upright(Mat4 m) {
    for (int c = 0; c < 3; ++c) { const double size = (std::max)(1e-6, cam::length({m.at(0, c), m.at(1, c), m.at(2, c)})); for (int l = 0; l < 3; ++l) m.at(l, c) /= size; }
    return m;
}
// Ce vecteur, tourne comme la plus petite rotation qui amene « devant » (-z) sur ce sens.
Vec3 swung(Vec3 way, Vec3 v) {
    const Vec3 axis = cam::cross({0, 0, -1}, way);
    const double c = -way.z, k = 1 / (std::max)(0.02, 1 + c), along = cam::dot(axis, v);  // tout droit derriere : borne, sans division par zero
    return add(add(cam::scale(v, c), cam::cross(axis, v)), cam::scale(axis, along * k));
}
Vec3 across(Vec3 v, Vec3 way) { return sub(v, cam::scale(way, cam::dot(v, way))); }  // sa part en travers de ce sens
double yaw_of(const Mat4& m) { return std::atan2(m.at(0, 2), m.at(2, 2)); }  // cap d'un repere z vers l'arriere

// Ou va le coude ? Main devant soi, en bas et un peu dehors ; ailleurs, le meme sens tourne avec le bras : pendant, il est derriere.
// La main l'attire du cote oppose aux doigts, car un poignet plie peu, mais toujours moins fort : a egalite, il sautait de 39 cm pour
// deux degres du poignet (partie du 29/12). L'avant-bras tourne avec la main, aux quatre cinquiemes, comme une montre : le reste est au coude, une charniere.
avatar::Arm folded_arm(Vec3 from, Vec3 to, const Mat4& torso, const Mat4* wrist, double out, double a, double b) {
    const Vec3 way = unit(sub(to, from)), side = turn(torso, {out, 0, 0});
    Vec3 pole = turn(torso, swung(turn(cam::rigid_inverse(torso), way), unit({out * 0.55, -1, 0})));
    if (wrist) pole = add(pole, cam::scale(across(turn(rotation(*wrist), {0, 0, 1}), way), FOLLOWS));
    if (const double beside = cam::dot(pole, side); beside < 0.15) pole = add(pole, cam::scale(side, 0.15 - beside));  // jamais dans le ventre
    pole = unit(across(pole, way));
    const Vec3 elbow = middle(from, to, a, b, pole), fore = unit(sub(to, elbow)), hinge = cam::scale(cam::cross(pole, way), out);
    Vec3 dorsal = hinge;  // au repos, le dos de la main et la charniere sont vers le haut
    if (wrist) {
        // L'angle de la main autour de l'avant-bras ; au-dela de ce que peut un bras, il revient doucement a zero au lieu de basculer.
        const Vec3 back = across(turn(rotation(*wrist), {0, 1, 0}), fore);
        const double angle = std::atan2(cam::dot(cam::cross(hinge, back), fore), cam::dot(hinge, back)), size = std::abs(angle), sure = (std::min)(1.0, cam::length(back) / 0.6);
        const double turned = TWISTS * (size < TURNS ? size : TURNS * (3.14159265 - size) / (3.14159265 - TURNS)) * sure * sure * (3 - 2 * sure);
        dorsal = add(cam::scale(hinge, std::cos(turned)), cam::scale(cam::cross(fore, hinge), angle < 0 ? -std::sin(turned) : std::sin(turned)));
    }
    return {from, elbow, to, pole, unit(across(dorsal, fore))};
}

// Une jambe de cette hanche a ce pied, ou a cette cheville. Hors d'atteinte, le pied pend au bout ; pose, il monte d'abord sur la pointe. Si le
// tibia penche trop, le talon se leve aussi.
avatar::Leg folded_leg(Vec3 hip, Vec3 ankle, const Mat4& flat, Vec3 pole, double size, const avatar::Foot* foot = nullptr) {
    constexpr double BALL = 0.115, HEEL = 0.050;  // de la cheville a la base des orteils ; au bout du talon
    const double a = avatar::THIGH * size, b = avatar::SHIN * size, most = (a + b) * 0.998;
    avatar::Leg leg{hip, {}, ankle, unit(pole), flat, 0};
    // Le pied pivote de cet angle sur un point du sol, a cette distance derriere la cheville.
    const auto pivot = [&](double over, double behind) {
        const double c = std::cos(over), s = std::sin(over);
        const Vec3 up = turn(flat, {0, 1, 0}), back = turn(flat, {0, 0, 1});
        leg.ankle = add(ankle, add(cam::scale(up, size * (avatar::ANKLES * (c - 1) + behind * s)), cam::scale(back, size * (avatar::ANKLES * s + behind * (1 - c)))));
        leg.foot = flat * spin_x(over);
    };
    const double tiptoe = std::asin(held((cam::length(sub(ankle, hip)) - most) / (BALL * size), 0, 0.65));
    for (int k = 0; k < 3; ++k) {
        if (foot && foot->toes > 0.001) pivot(foot->toes, HEEL);
        if (const Vec3 way = sub(leg.ankle, hip); cam::length(way) > most) leg.ankle = add(hip, cam::scale(unit(way), most));
        leg.knee = middle(hip, leg.ankle, a, b, pole);
        if (!foot || foot->toes > 0.001 || k == 2) break;
        const Vec3 shin = turn(cam::rigid_inverse(rotation(flat)), sub(leg.knee, leg.ankle));  // dans le repere du pied : -z vers la pointe
        const double over = foot->down ? (std::max)({foot->heel, tiptoe, held(std::atan2(-shin.z, shin.y) - FLEXES, 0, 0.9)}) : foot->heel;
        leg.toes = foot->down ? over : 0.3 * over;
        pivot(-over, -BALL);
    }
    return leg;
}
}  // namespace

// Os du cou : la tete pivote sous les oreilles, puis la nuque plie de la moitie. Sans elle, baisser les yeux faisait descendre tout le corps.
Vec3 avatar::nape(const Mat4& head, double turned) {
    const Vec3 right = unit({head.at(0, 0), 0, head.at(2, 0)}), back = cam::cross(right, {0, 1, 0}), skull = apply(head, {0, -0.035, 0.085});
    const double pitch = 0.5 * std::atan2(-head.at(1, 2), head.at(1, 1)), c = std::cos(pitch), s = std::sin(pitch);
    constexpr double DOWN = -0.120, SPINE = 0.020;
    const Vec3 real{skull.x + back.x * (DOWN * s + SPINE * c), skull.y + DOWN * c - SPINE * s, skull.z + back.z * (DOWN * s + SPINE * c)};
    // Le recul qui ecarte les epaules des yeux tient au buste : tourner ou baisser la tete ne le deplace pas.
    return add(real, turn(heading(turned), {0, -(NAPE - 0.155), BEHIND - 0.105}));
}

avatar::Arm avatar::reach(const Mat4& chest, const Mat4* wrist, double out, double size) {
    const Mat4 torso = rotation(chest);
    double a = UPPER_ARM * size, b = FOREARM * size;
    Vec3 from = apply(chest, {out * SHOULDER_OUT * size, -SHOULDER_DOWN * size, 0});
    if (!wrist) return folded_arm(from, add(from, turn(torso, {out * 0.07, -(a + b) * 0.97, -0.06})), torso, nullptr, out, a, b);
    const Vec3 to = place(*wrist);
    from = add(from, cam::scale(unit(sub(to, from)), SHRUG * size * smooth((cam::length(sub(to, from)) / (a + b) - 0.70) / 0.40)));
    if (const double far_off = cam::length(sub(to, from)) / (0.97 * (a + b)); far_off > 1) a *= far_off, b *= far_off;
    return folded_arm(from, to, torso, wrist, out, a, b);
}

avatar::Arm avatar::guess(const Mat4& head, double turned, const Mat4& wrist, double out) { return reach(moved(nape(head, turned)) * heading(turned), &wrist, out); }

unsigned avatar::vertex_bytes(const std::vector<unsigned char>& head) {
    unsigned size = 0;
    if (head.size() < 26 || std::memcmp(head.data(), "anim", 4)) return 0;
    std::memcpy(&size, &head[22], 4);
    return size % VERTEX_BYTES ? 0 : size;
}

bool avatar::read(const std::vector<unsigned char>& file, Skeleton& out) {
    size_t at = 26 + size_t(vertex_bytes(file));
    const auto number = [&](unsigned& value) { if (at + 4 > file.size()) return false; std::memcpy(&value, &file[at], 4); at += 4; return true; };
    unsigned indices = 0, count = 0;
    if (at == 26 || !number(indices)) return false;
    at += indices;
    if (!number(count) || count != BONES) return false;
    for (unsigned i = 0; i < count; ++i) {  // nom, rotation, place par rapport au parent, parent, enfants
        unsigned short letters = 0;
        if (at + 2 > file.size()) return false;
        std::memcpy(&letters, &file[at], 2);
        at += 2 + size_t(letters) + 36;
        float p[3];
        if (at + 12 > file.size()) return false;
        std::memcpy(p, &file[at], 12);
        at += 12;
        unsigned parent = 0, children = 0;
        if (!number(parent) || !number(children) || children > BONES || (i && parent >= i)) return false;
        at += size_t(children) * 4;
        out.at[i] = add({p[0], p[1], p[2]}, i ? out.at[parent] : Vec3{});
    }
    return true;
}

avatar::Theirs avatar::theirs(const Skeleton& skeleton, const Mat4 (&game)[BONES], const Mat4& placed) {
    Theirs out;
    const Mat4 whole = upright(placed);
    const auto joint = [&](int i) { return apply(placed * game[i], skeleton.at[i]); };
    const auto way = [&](int i) { return rotation(whole * game[i]) * mirror(); };
    out.ankle[0] = joint(L_FOOT), out.ankle[1] = joint(R_FOOT);
    out.foot[0] = way(L_FOOT), out.foot[1] = way(R_FOOT);
    out.hips = mix(joint(L_HIP), joint(R_HIP), 0.5);
    out.pelvis = way(ROOT);
    out.ground = apply(placed, {0, (std::min)(skeleton.at[L_FOOT].y, skeleton.at[R_FOOT].y) - SOLE, 0}).y;  // d'apres le modele, pas ses pieds : ils bougent
    return out;
}

double avatar::standing_size(Posture posture, double ground) { return posture == Posture::SEATED ? held((-ground - NAPE) / (EYES - NAPE), 0.90, 1.05) : 1; }
double avatar::lowered(double neck_height, double ground, double size) { return (std::max)(0.0, (EYES - NAPE) * size - (neck_height - ground)); }
// Certains postes se tiennent debout, comme la barre d'un bateau : jambes droites sous le bassin (releve du 29/12).
bool avatar::on_feet(const Theirs& theirs, Posture posture) {
    return posture == Posture::SEATED ? theirs.hips.y - (theirs.ankle[0].y + theirs.ankle[1].y) / 2 > UPRIGHT : posture == Posture::FREE || posture == Posture::UNKNOWN;
}

avatar::Body avatar::pose(const Theirs& theirs, const Wish& wish) {
    Body body;
    body.head = wish.head;
    const Vec3 neck = nape(wish.head, wish.turned);
    const Mat4 ahead = heading(wish.turned);
    const Vec3 back = turn(ahead, {0, 0, 1}), right = turn(ahead, {1, 0, 0});
    const double faces = yaw_of(theirs.pelvis);
    const Mat4 onto = heading(wish.turned - faces);  // de l'axe du personnage a celui du buste
    double chest_turn = wish.turned;
    Vec3 pelvis, ankle[2];
    Mat4 hips = ahead, foot[2] = {ahead, ahead};
    Stand stand;

    const Posture posture = on_feet(theirs, wish.posture) ? Posture::FREE : wish.posture;
    if (posture == Posture::SEATED) {
        // Le bassin est sur le siege. De la aux yeux, il y a plus loin que chez un adulte de cette taille : c'est tout le corps qui est plus grand.
        chest_turn = faces + held(std::remainder(wish.turned - faces, 6.283185307179586), -TWIST, TWIST);
        hips = heading(faces);
        const Vec3 up = sub(neck, theirs.hips);
        const double high = cam::length(up);
        body.size = held(high / TRUNK, 0.95, 1.25);
        pelvis = sub(neck, cam::scale(unit(up), TRUNK * body.size));
        hips = tilt(mix({0, 1, 0}, unit(up), 0.5)) * hips;
        for (int i = 0; i < 2; ++i) ankle[i] = add(theirs.ankle[i], {0, ANKLES * body.size - SOLE, 0}), foot[i] = theirs.foot[i];
    } else if (posture == Posture::SWIMMING) {
        // Debout dans l'eau quand il flotte ; il s'allonge derriere sa tete a mesure qu'il avance. Les jambes battent.
        const double ahead_by = -cam::dot(wish.swims, back), aside_by = cam::dot(wish.swims, right);
        // Droit vers le fond, il garde du biais : la tete exactement en bas, le corps ne saurait plus de quel cote tourner.
        const Vec3 goes = add(add(cam::scale(back, -ahead_by * (ahead_by > 0 ? 1 : 0.35) + (std::min)(0.0, 0.5 * wish.swims.y)), cam::scale(right, aside_by * 0.35)), {0, wish.swims.y * 0.8, 0});
        const double fast = smooth(cam::length(goes) / 1.9);
        const Vec3 up = unit(add(mix({0, 1, 0}, unit(goes), 0.86 * fast), {0, 0.02, 0}));
        const Mat4 trunk = tilt(up) * ahead;
        pelvis = sub(neck, cam::scale(up, TRUNK));
        hips = trunk;
        const double beat = 6.283185307 * (0.55 + 0.9 * fast) * wish.now, wide = 0.15 - 0.03 * fast;
        for (int i = 0; i < 2; ++i) {
            const double side = i ? 1 : -1, phase = beat + (i ? 3.14159265 : 0);
            const Vec3 loose{side * (0.12 + 0.03 * std::cos(phase) * (1 - fast)), -(THIGH + SHIN) * (0.90 + 0.06 * fast), wide * std::sin(phase) + 0.10 * (1 - fast)};
            ankle[i] = add(pelvis, turn(trunk, loose));
            foot[i] = trunk * spin_x(-0.5 - 0.6 * fast);  // pointes tendues
        }
    } else {
        const bool stands = on_feet(theirs, wish.posture);
        const double k = body.size = standing_size(wish.posture, theirs.ground), down = lowered(neck.y, theirs.ground, k), high = neck.y - theirs.ground;
        if (stands) stand = wish.stand.known ? wish.stand : Footwork::settled(neck, wish.turned, down, k);
        const Vec3 off_feet{neck.x - stand.under.x, 0, neck.z - stand.under.z};  // il se penche : le bassin suit un peu, les pieds non
        const Vec3 lean = stands ? cam::scale(off_feet, (std::min)(1.0, LEAN / (std::max)(1e-6, cam::length(off_feet)))) : Vec3{};
        const double trunk = k * TRUNK * (0.95 + 0.05 * std::exp(-down / (0.05 * TRUNK)));  // les premiers centimetres : le dos s'arrondit, les genoux restent
        const double least = (std::min)(HEELS, 0.75 * high);
        double bow = BOW * smooth(down / BOW_BY);
        if (high - trunk * std::cos(bow) < least) bow = std::acos(held((high - least) / trunk, -0.2, 1));
        const Vec3 off = add(cam::scale(lean, HIPS_FOLLOW - 1), cam::scale(back, trunk * std::sin(bow)));  // du cou au bassin, a plat
        const double flat = (std::min)(cam::length(off), 0.96 * trunk);
        pelvis = add(neck, cam::scale(unit(off), flat));
        pelvis.y = neck.y - std::sqrt(trunk * trunk - flat * flat) - stand.sinks;
        hips = tilt(mix({0, 1, 0}, unit(sub(neck, pelvis)), 0.55)) * (stands ? heading(stand.hips) : ahead);
        for (int i = 0; i < 2; ++i) {
            const Vec3 step = turn(onto, sub(theirs.ankle[i], theirs.hips));
            const double side = i ? 1 : -1;
            if (stands) {
                const Foot& f = stand.foot[i];
                ankle[i] = {f.at.x, theirs.ground + ANKLES * k + f.lift, f.at.z};
                foot[i] = heading(f.turned);
            } else {
                ankle[i] = posture == Posture::LADDER ? add(theirs.ankle[i], {0, ANKLES - SOLE, 0}) : add(pelvis, add(cam::scale(right, side * 0.10), add(cam::scale(back, 0.8 * cam::dot(step, back) + 0.05), {0, -0.94 * (THIGH + SHIN), 0})));
                foot[i] = posture == Posture::LADDER ? ahead : ahead * spin_x(-0.35);
            }
        }
    }

    body.pelvis = moved(pelvis) * hips;
    // Le haut du buste : dans l'axe du dos, redresse vers la tete.
    const Vec3 spine = unit(sub(neck, pelvis));
    body.chest = moved(neck) * tilt(posture == Posture::SWIMMING ? spine : mix(spine, {0, 1, 0}, 0.35)) * heading(chest_turn);
    for (int i = 0; i < 2; ++i) {
        const double out = i ? 1 : -1;
        body.arm[i] = reach(body.chest, wish.hand[i] ? &wish.wrist[i] : nullptr, out, body.size);
        const Vec3 hip = apply(body.pelvis, {out * HIP_OUT * body.size, 0, 0});
        // Genoux devant, un peu ecartes ; plies assis ou accroupi, un peu vers le haut.
        body.leg[i] = folded_leg(hip, ankle[i], foot[i], turn(hips, {out * 0.22, 0.10, -1}), body.size, stand.known ? &stand.foot[i] : nullptr);
    }
    return body;
}
