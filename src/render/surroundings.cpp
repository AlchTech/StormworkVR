#include "surroundings.hpp"
#include "render_gl.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>

namespace {
constexpr GLenum COPY_READ = 0x8F36, COPY_WRITE = 0x8F37, STREAM_READ = 0x88E1, BUFFER_SIZE = 0x8764;
constexpr double AROUND = 0.35;              // metres autour de la main
constexpr size_t MOST_WAITING = 6, MOST_BYTES = 6u << 20, MOST_TRIANGLES = 400000;
void(APIENTRY* GenBuffers)(GLsizei, GLuint*);
void(APIENTRY* DeleteBuffers)(GLsizei, const GLuint*);
void(APIENTRY* BindBuffer)(GLenum, GLuint);
void(APIENTRY* BufferData)(GLenum, ptrdiff_t, const void*, GLenum);
void(APIENTRY* GetBufferSubData)(GLenum, ptrdiff_t, ptrdiff_t, void*);
void(APIENTRY* CopyBufferSubData)(GLenum, GLenum, ptrdiff_t, ptrdiff_t, ptrdiff_t);
void(APIENTRY* GetBufferParameteriv)(GLenum, GLenum, GLint*);
void*(APIENTRY* FenceSync)(GLenum, GLbitfield);
GLenum(APIENTRY* ClientWaitSync)(void*, GLbitfield, unsigned long long);
void(APIENTRY* DeleteSync)(void*);
unsigned long long key_of(GLuint indices, unsigned first) { return (static_cast<unsigned long long>(indices) << 32) | first; }
size_t width(GLenum type) { return type == GL_UNSIGNED_SHORT ? 2 : 4; }
}  // namespace

struct Surroundings::Built {
    std::mutex lock;
    struct Done { unsigned long long key; std::shared_ptr<const solid::Mesh> mesh; std::vector<PartTracker::Fixture> fixtures; };
    std::vector<Done> done;
};

bool Surroundings::install() {
    built_ = std::make_shared<Built>();
    return ready_ = load_gl(GenBuffers, "glGenBuffers") && load_gl(DeleteBuffers, "glDeleteBuffers") && load_gl(BindBuffer, "glBindBuffer") && load_gl(BufferData, "glBufferData") &&
                    load_gl(GetBufferSubData, "glGetBufferSubData") && load_gl(CopyBufferSubData, "glCopyBufferSubData") && load_gl(GetBufferParameteriv, "glGetBufferParameteriv") &&
                    load_gl(FenceSync, "glFenceSync") && load_gl(ClientWaitSync, "glClientWaitSync") && load_gl(DeleteSync, "glDeleteSync");
}

void Surroundings::begin() {
    things_.swap(building_);
    building_.clear();
    wanted_.clear();
    rewrites_.next_frame();
}

void Surroundings::rewritten(GLuint buffer) {
    if (!buffer) return;
    vertices_.erase(buffer);
    layouts_.erase(buffer);
    rewrites_.note(buffer);
    std::erase_if(entries_, [&](const auto& e) { return e.second.vertices == buffer || e.second.indices == buffer; });
}

const std::vector<PartTracker::Fixture>* Surroundings::drawn(const PartTracker& buffers, GLenum type, unsigned first_byte, unsigned count, const float* world, const cam::Mat4& to_rest, bool soft, bool clear) {
    if (!ready_ || points_.empty() || count < 3 || (type != GL_UNSIGNED_SHORT && type != GL_UNSIGNED_INT) || !buffers.indices() || !buffers.vertices()) return nullptr;
    for (int c = 0; c < 3; ++c) if (std::abs(cam::length({world[c * 4], world[c * 4 + 1], world[c * 4 + 2]}) - 1) > 0.01) return nullptr;  // agrandi : icone, ciel
    const unsigned first = unsigned(first_byte / width(type));
    const unsigned long long key = key_of(buffers.indices(), first);
    auto found = entries_.find(key);
    if (found != entries_.end() && (found->second.count != count || !buffers.same_buffers(found->second.stamp))) {
        rewritten(buffers.vertices());  // autre modele sous le meme numero : tout relire
        rewritten(buffers.indices());
        found = entries_.end();
    }
    if (found == entries_.end()) {
        // Ou sont les positions dans ce tampon ? Le jeu ne le redit pas a chaque dessin : sinon, attendre le prochain.
        const auto position = std::find_if(buffers.pointers().begin(), buffers.pointers().end(), [](const auto& p) { return p.index == 0 && p.size == 3 && p.type == GL_FLOAT && p.stride > 0; });
        if (position != buffers.pointers().end()) layouts_[buffers.vertices()] = {position->stride, reinterpret_cast<size_t>(position->at)};
        const auto layout = layouts_.find(buffers.vertices());
        if (layout == layouts_.end()) return nullptr;
        found = entries_.try_emplace(key).first;
        Entry& entry = found->second;
        entry.layout = layout->second;
        entry.vertices = buffers.vertices();
        entry.indices = buffers.indices();
        entry.type = type;
        entry.first = first;
        entry.count = count;
        buffers.same_buffers(entry.stamp);
        if (count / 3 > MOST_TRIANGLES) entry.stage = 3;
    }
    Entry& entry = found->second;
    if (entry.stage == 3) return nullptr;
    const cam::Mat4 place = to_rest * cam::Mat4::from(world);
    if (entry.stage < 2) {
        if (entry.stage == 0) wanted_.push_back({cam::length({place.at(0, 3), place.at(1, 3), place.at(2, 3)}), key});
        return nullptr;
    }
    const auto fixtures = entry.fixtures.empty() ? nullptr : &entry.fixtures;
    const cam::Mat4 back = cam::rigid_inverse(place);
    const cam::Vec3 lo = entry.mesh->lo(), hi = entry.mesh->hi();
    if ((std::max)(hi.x - lo.x, hi.z - lo.z) > 2000) { entry.stage = 3; return nullptr; }  // mer, ciel : pas des solides
    bool close = false;
    for (const cam::Vec3& p : points_) {
        const double x = back.at(0, 0) * p.x + back.at(0, 1) * p.y + back.at(0, 2) * p.z + back.at(0, 3), y = back.at(1, 0) * p.x + back.at(1, 1) * p.y + back.at(1, 2) * p.z + back.at(1, 3),
                     z = back.at(2, 0) * p.x + back.at(2, 1) * p.y + back.at(2, 2) * p.z + back.at(2, 3);
        close |= x > lo.x - AROUND && x < hi.x + AROUND && y > lo.y - AROUND && y < hi.y + AROUND && z > lo.z - AROUND && z < hi.z + AROUND;
    }
    if (!close || building_.size() > 200) return fixtures;
    for (const solid::Thing& t : building_)  // le jeu dessine un modele plusieurs fois par image
        if (t.key == unsigned(key ^ (key >> 32) * 2654435761u) && std::abs(t.at[0] - world[12]) + std::abs(t.at[1] - world[13]) + std::abs(t.at[2] - world[14]) < 1e-3) return fixtures;
    solid::Thing thing;
    thing.mesh = entry.mesh;
    thing.place = place;
    thing.back = back;
    thing.key = unsigned(key ^ (key >> 32) * 2654435761u);
    thing.buffer = entry.indices;
    for (int i = 0; i < 3; ++i) thing.at[i] = world[12 + i];
    thing.heading = std::atan2(world[8], world[10]);
    thing.soft = soft;
    thing.clear = clear;
    thing.attached = !buffers.pickable(entry.stamp);
    building_.push_back(std::move(thing));
    return fixtures;
}

// Demande une copie : d'abord les sommets, partages par plusieurs morceaux, puis les indices de celui-ci.
bool Surroundings::copy(unsigned long long key, Entry& entry) {
    const bool vertices = !vertices_.count(entry.vertices);
    if (vertices && coming_.count(entry.vertices)) return false;
    if (rewrites_.restless(entry.vertices) || rewrites_.restless(entry.indices)) return false;  // plus tard, s'il se calme
    GLint bytes = 0;
    BindBuffer(COPY_READ, vertices ? entry.vertices : entry.indices);
    GetBufferParameteriv(COPY_READ, BUFFER_SIZE, &bytes);
    const size_t from = vertices ? 0 : entry.first * width(entry.type), size = vertices ? size_t(bytes) : entry.count * width(entry.type);
    if (bytes <= 0 || from + size > size_t(bytes) || size > (24u << 20)) { entry.stage = 3; BindBuffer(COPY_READ, 0); return false; }
    Copy c{0, nullptr, size, key, vertices ? entry.vertices : entry.indices, vertices, entry.layout};
    GenBuffers(1, &c.buffer);
    BindBuffer(COPY_WRITE, c.buffer);
    BufferData(COPY_WRITE, ptrdiff_t(size), nullptr, STREAM_READ);
    CopyBufferSubData(COPY_READ, COPY_WRITE, ptrdiff_t(from), 0, ptrdiff_t(size));
    c.fence = FenceSync(0x9117 /* SYNC_GPU_COMMANDS_COMPLETE */, 0);
    BindBuffer(COPY_WRITE, 0);
    BindBuffer(COPY_READ, 0);
    if (vertices) coming_.insert(entry.vertices);
    else entry.stage = 1;
    copies_.push_back(c);
    return true;
}

void Surroundings::build(unsigned long long key, Entry& entry, std::vector<unsigned char> indices) {
    const auto points = vertices_[entry.vertices];
    std::thread([built = built_, points, indices = std::move(indices), wide = entry.type == GL_UNSIGNED_INT, key, sought = sought_, first = entry.first] {
        std::vector<solid::Triangle> triangles;
        const size_t count = indices.size() / (wide ? 4 : 2), known = points->xyz.size() / 3;
        const auto at = [&](size_t i) { if (wide) { unsigned v; std::memcpy(&v, &indices[i * 4], 4); return size_t(v); } unsigned short v; std::memcpy(&v, &indices[i * 2], 2); return size_t(v); };
        const auto point = [&](size_t i) { return cam::Vec3{points->xyz[i * 3], points->xyz[i * 3 + 1], points->xyz[i * 3 + 2]}; };
        triangles.reserve(count / 3);
        for (size_t i = 0; i + 2 < count; i += 3) {
            const size_t a = at(i), b = at(i + 1), c = at(i + 2);
            if (a < known && b < known && c < known && a != b && b != c && a != c) triangles.push_back({point(a), point(b), point(c)});
        }
        const auto mesh = std::make_shared<const solid::Mesh>(std::move(triangles));
        std::call_once(points->searched, [&] { points->found = parts::find_embedded(points->xyz, sought); });
        std::vector<PartTracker::Fixture> fixtures;
        if (!points->found.empty()) {
            std::vector<unsigned> list(count);
            for (size_t i = 0; i < count; ++i) list[i] = unsigned(at(i));
            for (const parts::Embedded& found : points->found) {
                for (size_t part = 0; part < found.model->parts.size(); ++part) {
                    auto ranges = parts::moving_runs(list, found, part);
                    for (auto& range : ranges) range.first += first;
                    if (!ranges.empty() || found.model->parts[part].turn == 0) fixtures.push_back({found, int(part), std::move(ranges)});
                }
            }
        }
        std::lock_guard guard(built->lock);
        built->done.push_back({key, mesh, std::move(fixtures)});
    }).detach();
}

void Surroundings::end() {
    if (!ready_) return;
    // 1. Copies arrivees.
    for (int i = 0; i < 4 && !copies_.empty(); ++i) {
        const Copy c = copies_.front();
        const GLenum state = ClientWaitSync(c.fence, 0, 0);
        if (state != 0x911A /* ALREADY_SIGNALED */ && state != 0x911C /* CONDITION_SATISFIED */) break;
        copies_.pop_front();
        std::vector<unsigned char> bytes(c.size);
        BindBuffer(COPY_READ, c.buffer);
        GetBufferSubData(COPY_READ, 0, ptrdiff_t(c.size), bytes.data());
        BindBuffer(COPY_READ, 0);
        DeleteBuffers(1, &c.buffer);
        DeleteSync(c.fence);
        if (c.vertices) {
            coming_.erase(c.source);
            const auto points = std::make_shared<Points>();
            const size_t stride = size_t(c.layout.stride), count = bytes.size() / stride;
            points->xyz.resize(count * 3);
            for (size_t v = 0; v < count; ++v) if (v * stride + c.layout.offset + 12 <= bytes.size()) std::memcpy(&points->xyz[v * 3], &bytes[v * stride + c.layout.offset], 12);
            vertices_[c.source] = points;
        } else if (const auto e = entries_.find(c.key); e != entries_.end() && e->second.stage == 1) {
            if (vertices_.count(e->second.vertices)) build(c.key, e->second, std::move(bytes));
            else e->second.stage = 0;
        }
    }
    // 2. Modeles ranges.
    {
        std::lock_guard guard(built_->lock);
        for (auto& [key, mesh, fixtures] : built_->done) if (const auto e = entries_.find(key); e != entries_.end()) { found_ += fixtures.size(); for (const auto& fixture : fixtures) names_.insert(fixture.found.model->name); e->second.fixtures = std::move(fixtures); e->second.mesh = mesh; e->second.stage = mesh->size() ? 2 : 3; triangles_ += mesh->size(); }
        built_->done.clear();
    }
    // 3. Nouvelles demandes, les plus proches d'abord.
    std::sort(wanted_.begin(), wanted_.end());
    size_t asked = 0;
    for (const auto& [distance, key] : wanted_) {
        if (copies_.size() >= MOST_WAITING || asked > MOST_BYTES) break;
        const auto e = entries_.find(key);
        if (e != entries_.end() && e->second.stage == 0 && copy(key, e->second)) asked += copies_.back().size;
    }
}

std::string Surroundings::describe() const {
    size_t ready = 0, left = 0, dropped = 0;
    for (const auto& e : entries_) { ready += e.second.stage == 2; left += e.second.stage < 2; dropped += e.second.stage == 3; }
    return std::to_string(ready) + " modeles lus (" + std::to_string(triangles_ / 1000) + " k triangles), " + std::to_string(left) + " a lire, " + std::to_string(things_.size()) + " autour des mains, " + std::to_string(dropped) + " ecartes, " + std::to_string(found_) + " barres" + [&] { std::string all; for (const std::string& name : names_) all += " " + name.substr(0, name.size() - 5); return all; }();
}
