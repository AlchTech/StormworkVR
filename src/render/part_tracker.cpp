#include "part_tracker.hpp"
#include "render_gl.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace {
constexpr GLenum ARRAY_BUFFER = 0x8892, ELEMENT_ARRAY_BUFFER = 0x8893, BUFFER_SIZE = 0x8764;
constexpr double NEAR_ENOUGH = 2.5;  // metres : au-dela, la main n'atteint rien
void(APIENTRY* GetBufferParameteriv)(GLenum, GLenum, GLint*);
void(APIENTRY* GetBufferSubData)(GLenum, ptrdiff_t, ptrdiff_t, void*);
GLint(APIENTRY* GetUniformLocation)(GLuint, const char*);
void(APIENTRY* GetUniformiv)(GLuint, GLint, GLint*);
void(APIENTRY* GetUniformfv)(GLuint, GLint, GLfloat*);
// Le jeu recentre le monde par bonds de 1000 m : comparer les positions a ces bonds pres.
double apart(double a, double b) { return std::abs(std::remainder(a - b, 1000.0)); }
}

// Seulement l'en-tete : nombre de sommets, puis d'indices.
void PartTracker::note_kind(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    char head[14]{};
    unsigned short vertices = 0;
    unsigned indices = 0;
    if (!in.read(head, sizeof(head)) || std::memcmp(head, "mesh", 4)) return;
    std::memcpy(&vertices, head + 8, 2);
    in.seekg(std::streamoff(vertices) * parts::VERTEX_BYTES, std::ios::cur);
    if (!in.read(reinterpret_cast<char*>(&indices), 4)) return;
    const std::string name = path.filename().string();
    bool fixed = false;
    for (const char* start : {"component_", "door_", "modular_", "arrow_", "island_", "arctic_", "rotation_", "survivor_", "animal_"}) fixed |= name.rfind(start, 0) == 0;
    (fixed ? fixed_ : pickable_).insert({GLint(vertices * parts::VERTEX_BYTES), GLint(indices * 2)});
}

void PartTracker::note_skeleton(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<unsigned char> head(26);
    if (!in.read(reinterpret_cast<char*>(head.data()), 26)) return;
    const unsigned size = avatar::vertex_bytes(head);
    if (!size) return;
    // Rien que l'en-tete et les os : le fichier porte aussi des animations.
    in.seekg(0);
    std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(in), {}};
    Survivor read;
    if (!avatar::read(bytes, read.skeleton)) return;
    read.hands = path.filename().wstring().find(L"_hands") != std::wstring::npos;
    const auto [at, fresh] = survivors_.try_emplace(GLint(size), read);
    if (!fresh && cam::length({at->second.skeleton.at[avatar::HEAD].x - read.skeleton.at[avatar::HEAD].x, at->second.skeleton.at[avatar::HEAD].y - read.skeleton.at[avatar::HEAD].y, 0}) > 0.005) at->second.sure = false;
    if (path.filename() == L"survivor_male_hands.anim" || path.filename() == L"survivor_female_hands.anim") if (hand_rig::Rig rig; hand_rig::read(bytes, rig)) rigs_.push_back(std::move(rig));
    if (path.filename() == L"survivor_male.anim") skeleton_ = &at->second.skeleton;  // en attendant d'en reconnaitre un
}

const avatar::Skeleton* PartTracker::skeleton() {
    if (vertices_ == dressed_) return skeleton_;
    GLint bytes = 0;
    GetBufferParameteriv(ARRAY_BUFFER, BUFFER_SIZE, &bytes);
    const auto found = survivors_.find(bytes);
    hands_ = found != survivors_.end() && found->second.hands;
    if (found != survivors_.end() && found->second.sure) skeleton_ = &found->second.skeleton;
    dressed_ = vertices_;
    return skeleton_;
}

const hand_rig::Rig* PartTracker::rig() const {
    const hand_rig::Rig* best = nullptr;
    const auto off = [&](const hand_rig::Rig& rig) { return std::abs(rig.skeleton.at[avatar::HEAD].y - skeleton_->at[avatar::HEAD].y); };
    if (skeleton_) for (const hand_rig::Rig& rig : rigs_) if (!best || off(rig) < off(*best)) best = &rig;
    return best;
}

std::array<unsigned char, 4> PartTracker::hand_colour() {
    const auto [at, fresh] = colours_.try_emplace(vertices_, std::array<unsigned char, 4>{200, 160, 130, 255});
    if (fresh) hand_rig::colour_of(memory_of_vertices(), at->second.data());
    return at->second;
}

std::vector<unsigned char> PartTracker::memory_of_vertices() const {
    GLint bytes = 0;
    GetBufferParameteriv(ARRAY_BUFFER, BUFFER_SIZE, &bytes);
    std::vector<unsigned char> memory(bytes > 0 && bytes < (4 << 20) ? size_t(bytes) : 0);
    if (!memory.empty()) GetBufferSubData(ARRAY_BUFFER, 0, bytes, memory.data());
    return memory;
}

const figure::Garment& PartTracker::garment(GLuint program) {
    Dyed& dyed = garments_[vertices_];
    if (dyed.looked && frame_ - dyed.looked < 600) return dyed.piece;
    dyed.looked = frame_;
    // Le jeu garde le blanc pour la couleur que choisit le joueur (opaque_anim.glslv).
    GLint on = 0;
    float colour[4] = {1, 1, 1, 1};
    if (const GLint at = GetUniformLocation(program, "is_override_color"); at >= 0) GetUniformiv(program, at, &on);
    if (const GLint at = GetUniformLocation(program, "override_color"); at >= 0) GetUniformfv(program, at, colour);
    unsigned char white[3];
    for (int k = 0; k < 3; ++k) white[k] = (unsigned char)((std::max)(0.0f, (std::min)(1.0f, colour[k])) * 255);
    const int chosen = on == 1 ? white[0] | white[1] << 8 | white[2] << 16 : -2;
    // Relire un tampon fait attendre la carte graphique : seulement si la couleur a change ou, au cas ou, toutes les deux minutes, un vetement a la fois.
    if (dyed.white == chosen && frame_ - dyed.read < 9000 + 67ull * (vertices_ % 32)) return dyed.piece;
    dyed.white = chosen;
    dyed.read = frame_;
    return dyed.piece = figure::garment(memory_of_vertices(), on == 1 ? white : nullptr);
}

size_t PartTracker::load(const std::wstring& folder) {
    if (!load_gl(GetBufferParameteriv, "glGetBufferParameteriv") || !load_gl(GetBufferSubData, "glGetBufferSubData") || !load_gl(GetUniformLocation, "glGetUniformLocation") || !load_gl(GetUniformiv, "glGetUniformiv") || !load_gl(GetUniformfv, "glGetUniformfv")) return 0;
    std::error_code problem;
    for (std::filesystem::recursive_directory_iterator file(folder, problem), end; !problem && file != end; file.increment(problem)) {
        if (file->path().extension() == L".anim" && file->path().filename().wstring().rfind(L"survivor_", 0) == 0) note_skeleton(file->path());
        if (file->path().extension() != L".mesh") continue;
        note_kind(file->path());
        if (!parts::useful(file->path().filename().string())) continue;
        std::ifstream in(file->path(), std::ios::binary);
        const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(in), {}};
        parts::Model model;
        if (parts::read(file->path().filename().string(), bytes, model)) models_.push_back(std::move(model));
    }
    for (const auto& sizes : fixed_) pickable_.erase(sizes);  // meme taille qu'une piece fixe : dans le doute, fixe
    fixed_.clear();
    for (const parts::Model& model : models_) by_count_.emplace(model.index_count, &model);
    read_kinds(std::filesystem::path(folder).parent_path() / "data" / "definitions");
    GLint id = 0;
    glGetIntegerv(0x8894 /* ARRAY_BUFFER_BINDING */, &id);
    vertices_ = GLuint(id);
    glGetIntegerv(0x8895 /* ELEMENT_ARRAY_BUFFER_BINDING */, &id);
    indices_ = GLuint(id);
    return models_.size();
}

// Le jeu numerote les equipements ; le numero et le modele sont dans la definition de leur support.
void PartTracker::read_kinds(const std::filesystem::path& definitions) {
    const auto model = [&](const std::string& name) -> const parts::Model* { for (const parts::Model& m : models_) if (m.name == name) return &m; return nullptr; };
    std::error_code problem;
    for (std::filesystem::directory_iterator file(definitions, problem), end; !problem && file != end; file.increment(problem)) {
        if (file->path().filename().string().rfind("inventory_equipment_", 0)) continue;
        std::ifstream in(file->path(), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), {}};
        const auto after = [&](const std::string& mark) { const size_t at = text.find(mark); return at == std::string::npos ? std::string{} : text.substr(at + mark.size(), 80); };
        const int id = std::atoi(after("inventory_default_item=\"").c_str());
        std::string name = after("meshes/component_inventory_equipment_");
        name = name.substr(0, name.find(".mesh"));
        if (id <= 0 || name.empty()) continue;
        Kind kind{model("equipment_handitem_" + name + ".mesh"), model("equipment_" + name + ".mesh")};
        if (!kind.held) kind.held = kind.lying;
        if (!kind.lying) kind.lying = kind.held;
        if (kind.held) kinds_[id] = kind;
    }
}

void PartTracker::begin() {
    visible_.swap(building_);
    hosts_.clear();
    building_.clear();
    ++frame_;
    std::erase_if(tracks_, [&](const Track& t) { return frame_ - t.seen > 300; });
}

void PartTracker::bind(GLenum target, GLuint buffer) {
    if (target == ARRAY_BUFFER) { vertices_ = buffer; pointers_.clear(); }
    else if (target == ELEMENT_ARRAY_BUFFER) indices_ = buffer;
}

bool PartTracker::same_buffers(Stamp& last) const {
    if (last.at && frame_ - last.at < 200) return true;
    Stamp now;
    now.at = frame_;
    GetBufferParameteriv(ARRAY_BUFFER, BUFFER_SIZE, &now.vertices);
    GetBufferParameteriv(ELEMENT_ARRAY_BUFFER, BUFFER_SIZE, &now.indices);
    const bool same = !last.at || (now.vertices == last.vertices && now.indices == last.indices);
    last = now;
    return same;
}

const PartTracker::Found* PartTracker::recognise(GLenum type) {
    if (type != GL_UNSIGNED_SHORT || !vertices_ || !indices_) return nullptr;
    auto [entry, fresh] = known_.try_emplace(indices_);
    if (!same_buffers(entry->second.stamp)) { entry->second.found = {}; fresh = true; }
    Found& found = entry->second.found;
    if (!fresh) return found.model ? &found : nullptr;
    // Une seule fois par tampon : memes tailles que le fichier, puis memes sommets.
    GLint bytes = 0;
    GetBufferParameteriv(ELEMENT_ARRAY_BUFFER, BUFFER_SIZE, &bytes);
    const auto [from, to] = by_count_.equal_range(unsigned(bytes) / 2);
    if (from == to) return nullptr;
    GetBufferParameteriv(ARRAY_BUFFER, BUFFER_SIZE, &bytes);
    std::vector<unsigned char> memory;
    for (auto model = from; model != to; ++model) {
        const auto& wanted = model->second->vertices;
        if (size_t(bytes) != wanted.size()) continue;
        if (memory.empty()) { memory.resize(size_t(bytes)); GetBufferSubData(ARRAY_BUFFER, 0, bytes, memory.data()); }
        cam::Mat4 inside;
        if (!parts::placed(*model->second, memory.data(), inside)) continue;
        // Bien des equipements ont la meme forme en main et dans le monde, a un deplacement pres : le bon est celui qui n'en demande pas.
        double off = 0;
        for (int i = 0; i < 16; ++i) off += std::abs(inside.m[i] - (i % 5 == 0));
        if (found.model && off > 1e-3) continue;
        found = {model->second, inside, vertices_, indices_};
        if (off < 1e-3 || model->second->kind.empty()) break;
    }
    return found.model ? &found : nullptr;
}

bool PartTracker::place(const Found& found, const float* world, const cam::Mat4& to_rest, unsigned first_index, unsigned count) {
    slices_.clear();
    mine_ = false;
    const parts::Model& model = *found.model;
    const cam::Mat4 in_world = cam::Mat4::from(world), placed = in_world * found.inside, local = to_rest * placed;
    const double size = cam::length({world[0], world[1], world[2]});
    if (std::abs(size - 1) > 0.01) return false;  // agrandi : vue d'atelier, icone
    if (!model.kind.empty() && dress(found, in_world, local, to_rest, first_index, count)) return true;
    if (model.carried) return false;
    const cam::Mat4 back = cam::rigid_inverse(local);
    for (int i = 0; i < int(model.parts.size()); ++i) {
        const parts::Part& part = model.parts[i];
        const double value = shown(model, i, placed, local, back).value;
        if (std::abs(value) < 1e-4) continue;
        Slice slice{0, 0, true, {}};
        (placed * parts::motion(part, value) * cam::rigid_inverse(found.inside)).to(slice.world);
        for (const auto& range : part.ranges) { slice.first = range.first; slice.count = range.second; slices_.push_back(slice); }
    }
    return !slices_.empty() && cut(first_index, count);
}

bool PartTracker::place(const std::vector<Fixture>& fixtures, const float* world, const cam::Mat4& to_rest, unsigned first_index, unsigned count) {
    slices_.clear();
    const cam::Mat4 in_world = cam::Mat4::from(world);
    for (const Fixture& fixture : fixtures) {
        const cam::Mat4 placed = in_world * fixture.found.place, local = to_rest * placed;
        const parts::Motion moved = shown(*fixture.found.model, fixture.part, placed, local, cam::rigid_inverse(local));
        if (std::abs(moved.value) + std::abs(moved.side) < 1e-4) continue;
        Slice slice{0, 0, true, {}};
        (placed * parts::motion(fixture.found.model->parts[size_t(fixture.part)], moved.value, moved.side) * cam::rigid_inverse(fixture.found.place)).to(slice.world);
        for (const auto& range : fixture.ranges) { slice.first = range.first; slice.count = range.second; slices_.push_back(slice); }
    }
    return !slices_.empty() && cut(first_index, count);
}

std::vector<const parts::Model*> PartTracker::fused() const {
    std::vector<const parts::Model*> out;
    for (const parts::Model& model : models_) if (const parts::Kind kind = model.parts.front().kind; kind >= parts::WHEEL || kind == parts::RACK) out.push_back(&model);
    return out;
}

// Note cette piece si elle est a portee, et rend le deplacement a montrer.
parts::Motion PartTracker::shown(const parts::Model& model, int index, const cam::Mat4& placed, const cam::Mat4& local, const cam::Mat4& back) {
    const parts::Part& part = model.parts[index];
    const cam::Vec3 p = part.a;
    const cam::Vec3 here{local.at(0, 0) * p.x + local.at(0, 1) * p.y + local.at(0, 2) * p.z + local.at(0, 3),
                         local.at(1, 0) * p.x + local.at(1, 1) * p.y + local.at(1, 2) * p.z + local.at(1, 3),
                         local.at(2, 0) * p.x + local.at(2, 1) * p.y + local.at(2, 2) * p.z + local.at(2, 3)};
    if (cam::length(here) > NEAR_ENOUGH) return {};
    // Meme objet qu'a l'image precedente : meme modele, presque au meme endroit par rapport a nous. Dans le monde, une
    // piece d'un bateau rapide avance de plus de 20 cm par image.
    const cam::Mat4 rest = placed * back;
    const double at[3] = {placed.at(0, 3) - rest.at(0, 3), placed.at(1, 3) - rest.at(1, 3), placed.at(2, 3) - rest.at(2, 3)};
    Track* track = nullptr;
    double nearest = 0.12;  // deux boutons voisins sont a 25 cm
    for (Track& t : tracks_) {
        if (t.model != &model || t.part != index) continue;
        const double d = apart(t.at[0], at[0]) + apart(t.at[1], at[1]) + apart(t.at[2], at[2]);
        // Deja vu dans cette image ailleurs : c'est un voisin.
        if (t.seen == frame_ && d > 1e-3) continue;
        if (d < nearest) { nearest = d; track = &t; }
    }
    if (!track) { tracks_.push_back({&model, index, {}, next_id_++, 0}); track = &tracks_.back(); }
    for (int k = 0; k < 3; ++k) track->at[k] = at[k];
    if (track->seen != frame_) building_.push_back({track->id, &model, &part, local, back});
    track->seen = frame_;
    for (const parts::Motion& motion : motions_) if (motion.id == track->id) return motion;
    return {};
}

// Plages deplacees, puis tout le reste entre elles, limites au morceau dessine.
bool PartTracker::cut(unsigned first_index, unsigned count) {
    std::sort(slices_.begin(), slices_.end(), [](const Slice& a, const Slice& b) { return a.first < b.first; });
    std::vector<Slice> whole;
    unsigned at = 0;
    for (const Slice& slice : slices_) {
        if (slice.first < at) continue;
        if (slice.first > at) whole.push_back({at, slice.first - at, false, {}});
        whole.push_back(slice);
        at = slice.first + slice.count;
    }
    whole.push_back({at, 0xFFFFFFFFu - at, false, {}});
    // Ne garder que le morceau dessine.
    slices_.clear();
    const unsigned end = first_index + count;
    bool moved = false;
    for (Slice slice : whole) {
        const unsigned from = (std::max)(slice.first, first_index), until = (std::min)(slice.first + slice.count, end);
        if (from >= until) continue;
        slice.first = from;
        slice.count = until - from;
        slices_.push_back(slice);
        moved |= slice.moved;
    }
    return moved;
}

// Objet de notre inventaire dessine sur le personnage : le deplacer dans notre main si c'est celui qu'il tient, sinon le cacher.
bool PartTracker::dress(const Found& found, const cam::Mat4& in_world, const cam::Mat4& local, const cam::Mat4& to_rest, unsigned first_index, unsigned count) {
    const std::string& kind = found.model->kind;
    // Aiguille de boussole, culasse, bout de corde : dessines a part, avec le nom de leur objet au debut.
    const auto part_of = [&](const parts::Model* whole) { return whole && kind.rfind(whole->kind, 0) == 0 && (kind.size() == whole->kind.size() || kind.ends_with("_end") || kind.ends_with("_needle") || kind.ends_with("_slide")); };
    // Sur lui, et pas a ses pieds ni dans les mains d'un autre.
    if (std::hypot(local.at(0, 3), local.at(2, 3)) > 0.9 || local.at(1, 3) < -1.15 || local.at(1, 3) > 0.45) return false;
    if (std::none_of(outfit_.owned.begin(), outfit_.owned.end(), part_of)) return false;
    mine_ = true;
    Slice slice{first_index, count, true, {}};
    if (part_of(outfit_.active.model)) {
        const cam::Mat4 back = cam::rigid_inverse(to_rest);
        if (kind == outfit_.active.model->kind) {
            shift_ = outfit_.active.place * cam::rigid_inverse(local);
            drawn_at_ = frame_;
            (back * outfit_.active.place * cam::rigid_inverse(found.inside)).to(slice.world);
        } else (back * shift_ * to_rest * in_world).to(slice.world);
    } else slice.world[15] = 1;  // tous ses points au meme endroit : rien ne se dessine
    slices_.push_back(slice);
    return true;
}

const std::vector<PartTracker::Shown>& PartTracker::guests(GLuint program) {
    guests_.clear();
    if (pointers_.empty() || std::find(hosts_.begin(), hosts_.end(), program) != hosts_.end()) return guests_;
    for (const Pointer& p : pointers_) if (p.stride != GLsizei(parts::VERTEX_BYTES) || size_t(p.at) >= parts::VERTEX_BYTES) return guests_;
    hosts_.push_back(program);
    guests_ = outfit_.others;
    if (outfit_.active.model && frame_ - drawn_at_ > 1) guests_.push_back(outfit_.active);  // le personnage ne l'a pas encore sorti
    return guests_;
}
