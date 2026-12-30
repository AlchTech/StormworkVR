#include "core/places.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>

using cam::Mat4;
using cam::Vec3;
namespace {
constexpr double AROUND = 4;       // metres autour de la tete
constexpr double CELL = 0.10, CLOSE = 0.02;  // metres : rangement des reperes, et ecart admis
Vec3 apply(const Mat4& m, Vec3 p) {
    return {m.at(0, 0) * p.x + m.at(0, 1) * p.y + m.at(0, 2) * p.z + m.at(0, 3), m.at(1, 0) * p.x + m.at(1, 1) * p.y + m.at(1, 2) * p.z + m.at(1, 3),
            m.at(2, 0) * p.x + m.at(2, 1) * p.y + m.at(2, 2) * p.z + m.at(2, 3)};
}
Mat4 quarter_turn(int q) {
    static const double c[4] = {1, 0, -1, 0}, s[4] = {0, 1, 0, -1};
    Mat4 m;
    m.at(0, 0) = c[q]; m.at(0, 2) = s[q]; m.at(2, 0) = -s[q]; m.at(2, 2) = c[q];
    return m;
}

// Valeur d'un attribut dans le texte d'une balise.
std::string attribute(const std::string& tag, const char* name) {
    const std::string start = std::string(" ") + name + "=\"";
    const size_t at = tag.find(start);
    if (at == std::string::npos) return {};
    const size_t from = at + start.size(), to = tag.find('"', from);
    return to == std::string::npos ? std::string() : tag.substr(from, to - from);
}
double number(const std::string& tag, const char* name, double other = 0) {
    const std::string text = attribute(tag, name);
    return text.empty() ? other : std::strtod(text.c_str(), nullptr);
}
// Le jeu ecrit colonne puis ligne, et tait les valeurs par defaut.
Mat4 transform(const std::string& tag) {
    Mat4 m;
    for (int c = 0; c < 4; ++c) for (int l = 0; l < 3; ++l) { const char name[3] = {char('0' + c), char('0' + l), 0}; m.at(l, c) = number(tag, name, c == l ? 1 : 0); }
    return m;
}
// Chaque balise <name ...> du texte : sa propre balise, et ce qu'elle contient.
template <class Use> void each(const std::string& xml, const std::string& name, Use use) {
    const std::string start = "<" + name + " ", stop = "</" + name + ">";
    for (size_t at = xml.find(start); at != std::string::npos; at = xml.find(start, at + 1)) {
        const size_t close = xml.find('>', at);
        if (close == std::string::npos) return;
        if (xml[close - 1] == '/') continue;
        const size_t end = xml.find(stop, close);
        if (end == std::string::npos) return;
        use(xml.substr(at, close - at), xml.substr(close + 1, end - close - 1));
    }
}
std::string inner(const std::string& body, const char* name) {
    const size_t at = body.find(std::string("<") + name);
    return at == std::string::npos ? std::string() : body.substr(at, body.find('>', at) - at);
}
}  // namespace

bool places::Switch::has(Vec3 p, double margin) const {
    const Vec3 q = apply(back, p);
    return std::abs(q.x) < half.x + margin && std::abs(q.y) < half.y + margin && std::abs(q.z) < half.z + margin;
}
double places::Switch::meets(Vec3 from, Vec3 to) const {
    const Vec3 a = apply(back, from), b = apply(back, to);
    const double p[3] = {a.x, a.y, a.z}, d[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, h[3] = {half.x, half.y, half.z};
    double in = 0, out = 1e9;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(d[i]) < 1e-9) { if (std::abs(p[i]) > h[i]) return 1e9; continue; }
        const double one = (-h[i] - p[i]) / d[i], two = (h[i] - p[i]) / d[i];
        in = (std::max)(in, (std::min)(one, two));
        out = (std::min)(out, (std::max)(one, two));
    }
    return in <= out ? in : 1e9;
}

Vec3 places::Map::aim(size_t index, Vec3 eyes, Vec3 touched) const {
    const Switch& own = switches_[index];
    Vec3 best = touched;
    double nearest = 1e9;
    constexpr int N = 4;  // points essayes de part et d'autre du milieu ; 0,9 : pas au ras du bord
    for (int i = -1; i < (2 * N + 1) * (2 * N + 1) * (2 * N + 1); ++i) {
        const Vec3 local{0.9 * own.half.x * (i % (2 * N + 1) - N) / N, 0.9 * own.half.y * (i / (2 * N + 1) % (2 * N + 1) - N) / N, 0.9 * own.half.z * (i / (2 * N + 1) / (2 * N + 1) - N) / N};
        const Vec3 p = i < 0 ? touched : apply(own.place, local);
        const double far_off = std::sqrt((p.x - touched.x) * (p.x - touched.x) + (p.y - touched.y) * (p.y - touched.y) + (p.z - touched.z) * (p.z - touched.z)) + (i < 0 ? 0.05 : 0);
        const double mine = own.meets(eyes, p);
        if (far_off >= nearest || mine > 1) continue;
        // Une marge : le viseur tremble un peu.
        if (std::any_of(switches_.begin(), switches_.end(), [&](const Switch& s) { if (&s == &own) return false; Switch wide = s; wide.half = {s.half.x + 0.02, s.half.y + 0.02, s.half.z + 0.02}; return wide.meets(eyes, p) <= mine; })) continue;
        nearest = far_off;
        best = p;
    }
    return best;
}

bool places::Ladder::has(Vec3 p) const {
    const Vec3 q = apply(back, p);
    return std::abs(q.x) < 0.5 && std::abs(q.z) < 0.5 && q.y > -0.5 && q.y < height + 1.2;
}

Vec3 places::Ladder::middle(Vec3 p) const { return apply(place, {0, (std::max)(0.2, (std::min)(height - 0.2, apply(back, p).y)), 0}); }
Vec3 places::Ladder::into() const { return {-place.at(0, 2), 0, -place.at(2, 2)}; }
bool places::Ladder::top(Vec3 p) const { return apply(back, p).y > height - 0.35; }

places::Tile places::read(const std::string& xml) {
    Tile tile;
    each(xml, "interactable", [&](const std::string& tag, const std::string& body) {
        const std::string size = inner(body, "size");
        Switch s;
        s.label = attribute(tag, "label");
        s.kind = int(number(tag, "interact_type"));
        s.place = transform(inner(body, "transform"));
        s.half = {number(size, "x", 1) / 2, number(size, "y", 1) / 2, number(size, "z", 1) / 2};
        tile.switches.push_back(s);
    });
    each(xml, "ladder", [&](const std::string& tag, const std::string& body) { tile.ladders.push_back({transform(inner(body, "transform")), {}, number(tag, "height", 2)}); });
    if (tile.switches.empty() && tile.ladders.empty()) return tile;
    each(xml, "mesh", [&](const std::string&, const std::string& body) {
        const Mat4 m = transform(inner(body, "transform"));
        if (std::abs(m.at(0, 3)) + std::abs(m.at(2, 3)) > 1) tile.marks.push_back(m);  // a l'origine : rien ne le distingue
    });
    return tile;
}

const char* places::hint(const Switch& s, bool bare) {
    std::string name = s.label;
    for (char& c : name) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    if (s.kind == 2) return bare ? "Index tendu : établi" : "Gâchette : établi";
    if (s.kind == 3) return bare ? "Index tendu : acheter" : "Gâchette : acheter";
    if (s.kind == 4) return bare ? "Index tendu : penderie" : "Gâchette : penderie";
    if (name.rfind("li", 0) == 0 || name == "lamp") return "Toucher : lumière";
    if (name == "floodlight") return "Toucher : projecteur";
    if (name == "shutter" || name == "hangar door") return "Toucher : porte du hangar";
    if (name.rfind("door", 0) == 0) return "Toucher : porte";
    if (name == "bridge") return "Toucher : pont";
    if (name == "gate") return "Toucher : portail";
    if (name == "hatch") return "Toucher : trappe";
    return "Toucher : actionner";
}

long long places::Map::cell(double x, double y, double z) {
    const auto n = [](double v) { return static_cast<long long>(std::floor(v / CELL)) & 0x1FFFFF; };
    return n(x) | n(y) << 21 | n(z) << 42;
}

void places::Map::add(Tile tile) {
    if (tile.marks.empty()) return;
    const int index = int(tiles_.size());
    for (int i = 0; i < int(tile.marks.size()); ++i) {
        const Vec3 p{tile.marks[i].at(0, 3), tile.marks[i].at(1, 3), tile.marks[i].at(2, 3)};
        for (int q = 0; q < 4; ++q) { const Vec3 r = apply(quarter_turn(q), p); marks_.insert({cell(std::remainder(r.x, 1000), r.y, std::remainder(r.z, 1000)), {index, i, q}}); }
    }
    tiles_.push_back(std::move(tile));
}

size_t places::Map::switches() const {
    size_t n = 0;
    for (const Tile& t : tiles_) n += t.switches.size();
    return n;
}

void places::Map::drawn(const float* world, const Mat4& to_rest) {
    const double x = std::remainder(double(world[12]), 1000), y = world[13], z = std::remainder(double(world[14]), 1000);
    // Au bord d'une case, le repere peut etre range dans la voisine.
    long long cells[8];
    int count = 0;
    for (int i = 0; i < 8; ++i) {
        const long long c = cell(x + (i & 1 ? CLOSE : -CLOSE), y + (i & 2 ? CLOSE : -CLOSE), z + (i & 4 ? CLOSE : -CLOSE));
        if (std::find(cells, cells + count, c) == cells + count) cells[count++] = c;
    }
    for (int i = 0; i < count; ++i) {
        const auto [first, last] = marks_.equal_range(cells[i]);
        for (auto m = first; m != last; ++m) {
            const auto& [index, mark, quarter] = m->second;
            const Mat4 tile = Mat4::from(world) * cam::rigid_inverse(tiles_[index].marks[mark]), turn = quarter_turn(quarter);
            bool same = std::abs(std::remainder(tile.at(0, 3), 1000)) < 0.1 && std::abs(tile.at(1, 3)) < 0.1 && std::abs(std::remainder(tile.at(2, 3), 1000)) < 0.1;
            for (int l = 0; l < 3; ++l) for (int c = 0; c < 3; ++c) same = same && std::abs(tile.at(l, c) - turn.at(l, c)) < 0.01;
            if (!same) continue;
            const long long tx = std::llround(tile.at(0, 3) / 1000), tz = std::llround(tile.at(2, 3) / 1000);
            const auto known = std::find_if(seen_.begin(), seen_.end(), [&](const Seen& s) { return s.tile == index && s.x == tx && s.z == tz; });
            if (known != seen_.end()) ++known->votes;
            else seen_.push_back({index, 1, tx, tz, to_rest * tile});
        }
    }
}

bool places::Map::built(const double at[3]) const {
    const double x = std::remainder(at[0], 1000), y = at[1], z = std::remainder(at[2], 1000);
    if (std::abs(x) < CLOSE && std::abs(y) < CLOSE && std::abs(z) < CLOSE) return true;  // dessine d'un bloc avec sa case
    for (int i = 0; i < 8; ++i) if (marks_.count(cell(x + (i & 1 ? CLOSE : -CLOSE), y + (i & 2 ? CLOSE : -CLOSE), z + (i & 4 ? CLOSE : -CLOSE)))) return true;
    return false;
}

void places::Map::begin() {
    switches_.clear();
    ladders_.clear();
    for (const Seen& s : seen_) {
        // Deux cases se ressemblent parfois : celle dont on a reconnu le plus d'objets a raison.
        if (std::any_of(seen_.begin(), seen_.end(), [&](const Seen& o) { return o.x == s.x && o.z == s.z && (o.votes > s.votes || (o.votes == s.votes && o.tile < s.tile)); })) continue;
        const auto close = [&](const Mat4& at, double more) { return std::hypot(at.at(0, 3), at.at(2, 3)) < AROUND + more; };
        for (Switch w : tiles_[s.tile].switches) if (w.place = s.place * w.place; close(w.place, cam::length(w.half)) && std::abs(w.place.at(1, 3)) < AROUND) { w.back = cam::rigid_inverse(w.place); switches_.push_back(w); }
        for (Ladder l : tiles_[s.tile].ladders) if (l.place = s.place * l.place; close(l.place, 0)) { l.back = cam::rigid_inverse(l.place); ladders_.push_back(l); }
    }
    seen_.clear();
}
