#include "core/hand_rig.hpp"
#include "core/limb.hpp"
#include <cstring>
#include <map>
#include <numeric>
#include <tuple>

using namespace limb;
namespace {
constexpr size_t STRIDE = avatar::VERTEX_BYTES, COLOUR = 12, WEIGHTS = 36;  // position, couleur, coordonnees, normale, puis deux os et leurs poids
constexpr double PHALANX = 0.60, TIP = 0.82;   // part de la longueur de la main ou commencent les doigts separes, puis leur bout
constexpr int KNUCKLE[5] = {hand::THUMB_METACARPAL, hand::INDEX_PROXIMAL, hand::MIDDLE_PROXIMAL, hand::RING_PROXIMAL, hand::LITTLE_PROXIMAL};

Vec3 between(Vec3 a, Vec3 b, double k) { return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k}; }
struct Middle { Vec3 sum; int n = 0; void add(Vec3 p) { sum = limb::add(sum, p); ++n; } Vec3 get() const { return cam::scale(sum, 1.0 / (std::max)(1, n)); } };
}  // namespace

bool hand_rig::read(const std::vector<unsigned char>& file, Rig& out) {
    const size_t bytes = avatar::vertex_bytes(file), count = bytes / STRIDE;
    unsigned size = 0;
    if (!count || !avatar::read(file, out.skeleton) || file.size() < 30 + bytes) return false;
    out.vertices.assign(file.begin() + 26, file.begin() + 26 + ptrdiff_t(bytes));
    std::memcpy(&size, &file[26 + bytes], 4);
    if (file.size() < 30 + bytes + size) return false;
    out.indices.resize(size / 4);
    std::memcpy(out.indices.data(), &file[30 + bytes], out.indices.size() * 4);
    for (const unsigned i : out.indices) if (i >= count) return false;
    std::vector<Vec3> v(count);
    for (size_t i = 0; i < count; ++i) { float p[3]; std::memcpy(p, &out.vertices[i * STRIDE], 12); v[i] = {p[0], p[1], p[2]}; }

    std::vector<int> first(count, avatar::ROOT), second(count, avatar::ROOT);
    std::vector<double> share(count, 1);  // part du premier os
    std::vector<bool> used(count);
    for (const unsigned i : out.indices) used[i] = true;
    for (int right = 0; right < 2; ++right) {
        const double out_way = right ? -1 : 1;
        const int palm = avatar::BONES + right * PER_HAND;
        const auto mine = [&](size_t i) { return used[i] && v[i].x * out_way > 0.3; };
        double from = 9, until = 0;
        for (size_t i = 0; i < count; ++i) if (mine(i)) { from = (std::min)(from, v[i].x * out_way); until = (std::max)(until, v[i].x * out_way); }
        if (until - from < 0.08) return false;
        const auto along = [&](size_t i) { return (v[i].x * out_way - from) / (until - from); };

        // Quatre morceaux separes au-dela de la paume : les doigts, de l'index a l'auriculaire. Les sommets d'un meme point comptent pour un.
        std::vector<unsigned> root(count);
        std::iota(root.begin(), root.end(), 0u);
        const auto find = [&](unsigned a) { while (root[a] != a) a = root[a] = root[root[a]]; return a; };
        std::map<std::tuple<int, int, int>, unsigned> same;
        for (unsigned i = 0; i < count; ++i) if (mine(i)) { const auto [at, fresh] = same.try_emplace(std::make_tuple(int(std::lround(v[i].x * 1e4)), int(std::lround(v[i].y * 1e4)), int(std::lround(v[i].z * 1e4))), i); if (!fresh) root[find(i)] = find(at->second); }
        const std::vector<unsigned> point = [&] { std::vector<unsigned> p(count); for (unsigned i = 0; i < count; ++i) p[i] = find(i); return p; }();
        const auto far_out = [&](unsigned i) { return mine(i) && along(i) > PHALANX; };
        for (size_t t = 0; t + 2 < out.indices.size(); t += 3) {
            const unsigned a = out.indices[t], b = out.indices[t + 1], c = out.indices[t + 2];
            if (far_out(a) && far_out(b)) root[find(a)] = find(b);
            if (far_out(b) && far_out(c)) root[find(b)] = find(c);
            if (far_out(a) && far_out(c)) root[find(a)] = find(c);
        }
        std::map<unsigned, Middle> pieces;
        for (unsigned i = 0; i < count; ++i) if (far_out(i)) pieces[find(i)].add(v[i]);
        if (pieces.size() != 4) return false;
        std::vector<std::pair<double, unsigned>> order;
        for (const auto& [piece, middle] : pieces) order.push_back({middle.get().z, piece});
        std::sort(order.begin(), order.end());
        std::map<unsigned, int> finger;  // morceau -> doigt, 1 a 4
        for (int f = 0; f < 4; ++f) finger[order[size_t(f)].second] = f + 1;

        Middle ring[5][3];
        double index_edge = 9;
        const auto bone = [&](int f, int phalanx) { return palm + 1 + 2 * f + phalanx; };
        for (unsigned i = 0; i < count; ++i) if (far_out(i)) {
            const int f = finger[find(i)];
            const bool end = along(i) > TIP;
            ring[f][end ? 2 : 1].add(v[i]);
            first[i] = bone(f, end);
            second[i] = bone(f, 0);
            share[i] = end ? 1 : 0.5;
            if (!end && f == 1) index_edge = (std::min)(index_edge, v[i].z);
        }
        // Base des doigts : les points de la paume que touchent leurs triangles.
        std::map<unsigned, std::map<int, int>> touches;
        for (size_t t = 0; t + 2 < out.indices.size(); t += 3) for (int k = 0; k < 3; ++k) {
            const unsigned a = out.indices[t + size_t(k)], b = out.indices[t + size_t((k + 1) % 3)];
            if (!mine(a) || !mine(b) || far_out(a) == far_out(b)) continue;
            const unsigned inner = far_out(a) ? b : a, outer = far_out(a) ? a : b;
            if (along(inner) > 0.40) ++touches[point[inner]][finger[find(outer)]];
        }
        for (const auto& [at, fingers] : touches) for (const auto& [f, _] : fingers) ring[f][0].add(v[at]);
        for (unsigned i = 0; i < count; ++i) if (mine(i) && !far_out(i)) {
            first[i] = palm;
            // Le bord du poignet touche celui du bras : il suit l'avant-bras, et la main plie juste apres.
            if (along(i) < 0.10) {
                second[i] = right ? avatar::R_ELBOW : avatar::L_ELBOW;
                share[i] = along(i) < 0.035 ? 0 : 0.5;
                continue;
            }
            if (const auto found = touches.find(point[i]); found != touches.end()) {
                int best = 0;
                for (const auto& [f, times] : found->second) if (!best || std::abs(ring[f][0].get().z - v[i].z) < std::abs(ring[best][0].get().z - v[i].z)) best = f;
                second[i] = bone(best, 0);
                share[i] = 0.5;
                continue;
            }
            // Pouce : ce qui deborde du bord de l'index.
            const double a = along(i);
            if (a > 0.36 && v[i].z < index_edge - 0.010) { first[i] = bone(0, 1); ring[0][2].add(v[i]); }
            else if (a > 0.20 && a <= 0.36 && v[i].z < index_edge + 0.006) { first[i] = bone(0, 0); second[i] = bone(0, 1); share[i] = 0.5; ring[0][1].add(v[i]); }
            else if (a > 0.09 && a <= 0.20 && v[i].z < index_edge + 0.023) { second[i] = bone(0, 0); share[i] = 0.65; ring[0][0].add(v[i]); }
        }
        for (int f = 0; f < 5; ++f) for (int r = 0; r < 3; ++r) {
            if (!ring[f][r].n) return false;
            out.ring[right][f][r] = ring[f][r].get();
        }
    }
    for (size_t i = 0; i < count; ++i) {
        const float weights[4] = {float(first[i]), float(second[i]), float(share[i]), float(1 - share[i])};
        std::memcpy(&out.vertices[i * STRIDE + WEIGHTS], weights, sizeof(weights));
    }
    return true;
}

void hand_rig::paint(Rig& rig, const unsigned char colour[4]) {
    for (size_t at = 0; at + STRIDE <= rig.vertices.size(); at += STRIDE) std::memcpy(&rig.vertices[at + COLOUR], colour, 4);
}

bool hand_rig::colour_of(const std::vector<unsigned char>& vertices, unsigned char out[4]) {
    std::map<unsigned, int> seen;
    for (size_t at = 0; at + STRIDE <= vertices.size(); at += STRIDE) {
        float bones[4];
        unsigned colour = 0;
        std::memcpy(bones, &vertices[at + WEIGHTS], sizeof(bones));
        std::memcpy(&colour, &vertices[at + COLOUR], 4);
        const int bone = int(bones[bones[2] >= bones[3] ? 0 : 1] + 0.1f);
        if ((bone >= avatar::R_HAND && bone <= avatar::R_FINGERS_2) || bone == avatar::L_HAND || bone == avatar::L_FINGERS) ++seen[colour];
    }
    if (seen.empty()) return false;
    const auto most = std::max_element(seen.begin(), seen.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    std::memcpy(out, &most->first, 4);
    return true;
}

std::vector<Mat4> hand_rig::pose(const Rig& rig, const avatar::Body& body, const Mat4& placed, const avatar::Wish& wish) {
    std::vector<Mat4> bones(BONES);
    const Mat4 back = cam::scaled_inverse(placed);
    for (int right = 0; right < 2; ++right) {
        // Le bord du poignet suit l'avant-bras, dans la manche ; la main plie juste apres.
        const avatar::Arm& arm = body.arm[right];
        const int elbow = right ? avatar::R_ELBOW : avatar::L_ELBOW;
        const Vec3 *const skeleton = rig.skeleton.at, shift = sub(arm.wrist, cam::scale(unit(sub(arm.wrist, arm.elbow)), cam::length(sub(skeleton[elbow + 1], skeleton[elbow]))));
        const Mat4 forearm = back * stretched(shift, arm.wrist, arm.dorsal, skeleton[elbow], skeleton[elbow + 1], {0, 1, 0});
        bones[size_t(elbow)] = forearm;
        Mat4* const own = &bones[size_t(avatar::BONES + right * PER_HAND)];
        const Vec3 (&rest)[5][3] = rig.ring[right];
        if (!wish.hand[right]) {  // manette perdue de vue : la main pend au bout du bras, ouverte
            for (int i = 0; i < PER_HAND; ++i) own[i] = forearm;
            continue;
        }
        const Mat4 (&joint)[hand::JOINT_COUNT] = wish.joints[right];
        if (wish.gloved[right]) {
            Mat4 nothing;
            nothing.at(0, 0) = nothing.at(1, 1) = nothing.at(2, 2) = 0;
            for (int i = 0; i < PER_HAND; ++i) own[i] = back * moved(place(joint[hand::WRIST])) * nothing;
            continue;
        }
        const auto at = [&](int j) { return place(joint[j]); };
        const auto dorsal = [&](int j) { return turn(joint[j], {0, 1, 0}); };
        // Paume : du poignet a la base du majeur, et de l'auriculaire a l'index. Son epaisseur suit sa taille.
        const auto frame = [](Vec3 length, Vec3 across, double thick) { return columns(length, cam::scale(unit(cam::cross(length, across)), thick), across); };
        const Vec3 wrist = rig.skeleton.at[right ? avatar::R_HAND : avatar::L_HAND];
        const Vec3 then = seen(sub(rest[2][0], wrist)), wide = seen(sub(rest[1][0], rest[4][0])), now = sub(at(hand::MIDDLE_PROXIMAL), at(hand::WRIST)), spread = sub(at(hand::INDEX_PROXIMAL), at(hand::LITTLE_PROXIMAL));
        const double scale = std::sqrt(cam::length(now) * cam::length(spread) / (std::max)(1e-9, cam::length(then) * cam::length(wide)));
        own[0] = moved(at(hand::WRIST)) * frame(now, spread, scale) * inverse(frame(then, wide, 1)) * mirror() * moved(cam::scale(wrist, -1));
        for (int f = 0; f < 5; ++f) {
            const int k = KNUCKLE[f];
            const bool thumb = f == 0;
            const Vec3 base = thumb ? between(at(k), at(k + 1), 0.4) : at(k), middle = thumb ? between(at(k + 1), at(k + 2), 0.5) : at(k + 1), tip = at(thumb ? int(hand::THUMB_TIP) : k + 3);
            // Au repos, la paume regarde le sol, et le pouce est un peu tourne vers l'avant.
            const Vec3 above = thumb ? Vec3{0, 0.8, -0.6} : Vec3{0, 1, 0};
            own[1 + 2 * f] = stretched(base, middle, dorsal(k + (thumb ? 1 : 0)), rest[f][0], rest[f][1], above);
            own[2 + 2 * f] = stretched(middle, tip, dorsal(k + (thumb ? 2 : 1)), rest[f][1], rest[f][2], above);
        }
        for (int i = 0; i < PER_HAND; ++i) own[i] = back * own[i];
    }
    return bones;
}
