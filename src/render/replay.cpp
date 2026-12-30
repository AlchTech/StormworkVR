// Enregistre les commandes OpenGL du jeu pendant l'oeil gauche, puis les rejoue pour l'oeil droit.
// Les remplacements sont des fonctions C appelees par le jeu : leur etat est forcement global a ce fichier.
#include "render/stereo.hpp"
#include "core/footwork.hpp"
#include "core/object_carrier.hpp"
#include "depth_probe.hpp"
#include "frame_timer.hpp"
#include "part_tracker.hpp"
#include "render_gl.hpp"
#include "scene_camera.hpp"
#include "surroundings.hpp"
#include "tape.hpp"

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {
namespace op { struct TagBindBuffer; struct TagVertexAttribPointer; struct TagDeleteBuffers; struct TagDrawElements; struct TagUniform1f; }
Tape tape;
SceneCamera camera;
DepthProbe depth;
PartTracker tracker;
ObjectCarrier carrier;
Surroundings around;
std::atomic<places::Map*> world_map{nullptr};  // lu une fois, garde jusqu'a la fin du jeu
FrameTimer timer;
Log logger = nullptr;
DWORD render_thread = 0;
bool active = false, replaying = false;
int eye_index = 0, window_width = 1, window_height = 1;

bool ours() { return !replaying && GetCurrentThreadId() == render_thread; }
bool recording() { return active && ours(); }

// Etat OpenGL suivi en permanence : l'interroger couterait une attente.
GLuint draw_framebuffer = 0, read_framebuffer = 0, current_program = 0;
GLuint depth_framebuffer = 0;  // derniere copie de la profondeur de la scene

// Passages : entre deux changements de framebuffer.
struct Segment { unsigned shared = 0, other = 0; };
std::vector<Segment> segments;
unsigned skipped = 0, hidden = 0;  // dessins evites a la relecture ; corps du joueur masque
bool skip(unsigned segment) { const auto& s = segments[segment]; return s.shared && !s.other; }

// ======================== Fonctions rejouees telles quelles ========================
// Fonction dont tous les arguments sont des valeurs : executee puis rejouee telle quelle.
template <class Tag, class... A>
struct Op {
    inline static void(APIENTRY* real)(A...) = nullptr;
    static void APIENTRY hook(A... a) {
        if constexpr (std::is_same_v<Tag, op::TagBindBuffer>) if (ours()) tracker.bind(a...);
        if constexpr (std::is_same_v<Tag, op::TagVertexAttribPointer>) if (ours()) tracker.pointer({a...});
        if constexpr (std::is_same_v<Tag, op::TagUniform1f>) if (recording()) camera.read_number(a...);
        run(a...);
    }
    static void run(A... a) {
        real(a...);
        if (recording()) tape.put(&play, std::tuple<A...>(a...));
    }
    static void play(const BYTE* p) { std::apply(real, *reinterpret_cast<const std::tuple<A...>*>(p)); }
};
// Fonction qui lit un tableau de count * N elements : le contenu est copie.
template <class Tag, int N, class T>
struct ArrayOp {
    inline static void(APIENTRY* real)(GLint, GLsizei, const T*) = nullptr;
    static void APIENTRY hook(GLint location, GLsizei count, const T* v) {
        real(location, count, v);
        if (recording() && v && count > 0) tape.put(&play, std::pair<GLint, GLsizei>(location, count), v, sizeof(T) * N * count);
    }
    static void play(const BYTE* p) {
        const auto& a = *reinterpret_cast<const std::pair<GLint, GLsizei>*>(p);
        real(a.first, a.second, reinterpret_cast<const T*>(Tape::extra_of<std::pair<GLint, GLsizei>>(p)));
    }
};
// Suppressions : retardees, car l'objet sert encore pendant la relecture.
std::vector<std::pair<void(APIENTRY*)(GLsizei, const GLuint*), GLuint>> pending_deletes;
template <class Tag>
struct DeleteOp {
    inline static void(APIENTRY* real)(GLsizei, const GLuint*) = nullptr;
    static void APIENTRY hook(GLsizei count, const GLuint* names) {
        if constexpr (std::is_same_v<Tag, op::TagDeleteBuffers>) if (ours()) for (GLsizei i = 0; i < count; ++i) { tracker.forget(names[i]); around.rewritten(names[i]); }
        if (!recording()) { real(count, names); return; }
        for (GLsizei i = 0; i < count; ++i) pending_deletes.emplace_back(real, names[i]);
    }
};

using IntPtr = ptrdiff_t;
#define VALUE_FUNCTIONS(X) \
    X(BindBuffer, GLenum, GLuint) X(EnableVertexAttribArray, GLuint) X(DisableVertexAttribArray, GLuint) \
    X(VertexAttribPointer, GLuint, GLint, GLenum, GLboolean, GLsizei, const void*) \
    X(VertexAttribIPointer, GLuint, GLint, GLenum, GLsizei, const void*) X(VertexAttribDivisor, GLuint, GLuint) \
    X(BindVertexArray, GLuint) X(BindTexture, GLenum, GLuint) X(ActiveTexture, GLenum) X(BindSampler, GLuint, GLuint) \
    X(Uniform2i, GLint, GLint, GLint) X(Uniform3i, GLint, GLint, GLint, GLint) \
    X(Uniform4i, GLint, GLint, GLint, GLint, GLint) X(Uniform1ui, GLint, GLuint) X(Uniform1f, GLint, GLfloat) \
    X(Uniform2f, GLint, GLfloat, GLfloat) X(Uniform4f, GLint, GLfloat, GLfloat, GLfloat, GLfloat) \
    X(BindBufferBase, GLenum, GLuint, GLuint) X(BindBufferRange, GLenum, GLuint, GLuint, IntPtr, IntPtr) \
    X(UniformBlockBinding, GLuint, GLuint, GLuint) X(Enable, GLenum) X(Disable, GLenum) X(Enablei, GLenum, GLuint) \
    X(Disablei, GLenum, GLuint) X(Viewport, GLint, GLint, GLsizei, GLsizei) X(Scissor, GLint, GLint, GLsizei, GLsizei) \
    X(DepthMask, GLboolean) X(DepthFunc, GLenum) X(ColorMask, GLboolean, GLboolean, GLboolean, GLboolean) \
    X(CullFace, GLenum) X(FrontFace, GLenum) X(PolygonOffset, GLfloat, GLfloat) X(PolygonMode, GLenum, GLenum) X(LineWidth, GLfloat) \
    X(BlendFunc, GLenum, GLenum) X(BlendFuncSeparate, GLenum, GLenum, GLenum, GLenum) X(BlendEquation, GLenum) \
    X(BlendEquationSeparate, GLenum, GLenum) X(BlendFunci, GLuint, GLenum, GLenum) X(BlendColor, GLfloat, GLfloat, GLfloat, GLfloat) \
    X(ClearColor, GLfloat, GLfloat, GLfloat, GLfloat) X(ClearDepth, double) X(ClearStencil, GLint) X(StencilMask, GLuint) \
    X(StencilFunc, GLenum, GLint, GLuint) X(StencilOp, GLenum, GLenum, GLenum) \
    X(StencilOpSeparate, GLenum, GLenum, GLenum, GLenum) X(StencilFuncSeparate, GLenum, GLenum, GLint, GLuint) \
    X(StencilMaskSeparate, GLenum, GLuint) X(DrawBuffer, GLenum) X(ReadBuffer, GLenum) \
    X(FramebufferTexture2D, GLenum, GLenum, GLenum, GLuint, GLint) X(FramebufferTexture, GLenum, GLenum, GLuint, GLint) \
    X(FramebufferTextureLayer, GLenum, GLenum, GLuint, GLint, GLint) X(FramebufferRenderbuffer, GLenum, GLenum, GLenum, GLuint) \
    X(BindRenderbuffer, GLenum, GLuint) X(GenerateMipmap, GLenum) X(TexParameteri, GLenum, GLenum, GLint) \
    X(TexParameterf, GLenum, GLenum, GLfloat) X(PixelStorei, GLenum, GLint) \
    X(CopyTexSubImage2D, GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei)
#define ARRAY_FUNCTIONS(X) \
    X(Uniform1fv, 1, GLfloat) X(Uniform2fv, 2, GLfloat) X(Uniform4fv, 4, GLfloat) \
    X(Uniform1iv, 1, GLint) X(Uniform2iv, 2, GLint) X(Uniform3iv, 3, GLint) X(Uniform4iv, 4, GLint)
#define DELETE_FUNCTIONS(X) X(DeleteBuffers) X(DeleteTextures) X(DeleteFramebuffers) X(DeleteRenderbuffers) X(DeleteVertexArrays)

namespace op {
#define DECLARE(name, ...) using name = Op<struct Tag##name, __VA_ARGS__>;
VALUE_FUNCTIONS(DECLARE)
#define DECLARE_ARRAY(name, n, type) using name = ArrayOp<struct Tag##name, n, type>;
ARRAY_FUNCTIONS(DECLARE_ARRAY)
#define DECLARE_DELETE(name) using name = DeleteOp<struct Tag##name>;
DELETE_FUNCTIONS(DECLARE_DELETE)
}  // namespace op

// ======================== Camera ========================
void(APIENTRY* real_UniformMatrix4fv)(GLint, GLsizei, GLboolean, const GLfloat*);
struct RawMatrix { GLint location; GLsizei count; GLboolean transpose; };
void play_raw_matrix(const BYTE* p) {
    const auto& a = *reinterpret_cast<const RawMatrix*>(p);
    real_UniformMatrix4fv(a.location, a.count, a.transpose, reinterpret_cast<const GLfloat*>(Tape::extra_of<RawMatrix>(p)));
}
void play_matrix(const BYTE* p) {
    const auto& a = *reinterpret_cast<const SceneCamera::Matrix*>(p);
    float out[16];
    real_UniformMatrix4fv(a.location, 1, GL_FALSE, camera.transform(eye_index, a, out) ? out : a.m);
}
void send(const SceneCamera::Matrix& matrix) {
    play_matrix(reinterpret_cast<const BYTE*>(&matrix));
    tape.put(&play_matrix, matrix);
}
void APIENTRY my_UniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* m) {
    if (!recording()) { real_UniformMatrix4fv(location, count, transpose, m); return; }
    const auto* role = count == 1 && !transpose ? camera.role(location) : nullptr;
    if (!role) {
        if (count > 1 && !transpose) camera.read_bones(location, count, m);
        real_UniformMatrix4fv(location, count, transpose, m);
        tape.put(&play_raw_matrix, RawMatrix{location, count, transpose}, m, sizeof(float) * 16 * count);
        return;
    }
    if (role->kind == SceneCamera::WORLD) {
        camera.read_world(location, m);
        if (const auto moved = camera.place_interface(m)) send(*moved);
    }
    send(camera.read(location, *role, m, draw_framebuffer == 0));
}

void(APIENTRY* real_Uniform3f)(GLint, GLfloat, GLfloat, GLfloat);
void(APIENTRY* real_Uniform3fv)(GLint, GLsizei, const GLfloat*);
struct Vector { GLint location; SceneCamera::Kind kind; float v[3]; };
void play_vector(const BYTE* p) {
    const auto& a = *reinterpret_cast<const Vector*>(p);
    const cam::Vec3 v = camera.transform_vector(eye_index, a.kind, a.v);
    real_Uniform3f(a.location, float(v.x), float(v.y), float(v.z));
}
void send_vector(GLint location, float x, float y, float z) {
    Vector a{location, SceneCamera::OTHER, {x, y, z}};
    a.kind = camera.read_vector(location, a.v);
    play_vector(reinterpret_cast<const BYTE*>(&a));
    tape.put(&play_vector, a);
}
void APIENTRY my_Uniform3f(GLint location, GLfloat x, GLfloat y, GLfloat z) {
    if (recording()) send_vector(location, x, y, z); else real_Uniform3f(location, x, y, z);
}
void play_vectors(const BYTE* p) {
    const auto& a = *reinterpret_cast<const std::pair<GLint, GLsizei>*>(p);
    real_Uniform3fv(a.first, a.second, reinterpret_cast<const GLfloat*>(Tape::extra_of<std::pair<GLint, GLsizei>>(p)));
}
void APIENTRY my_Uniform3fv(GLint location, GLsizei count, const GLfloat* v) {
    if (recording() && count == 1) { send_vector(location, v[0], v[1], v[2]); return; }
    real_Uniform3fv(location, count, v);
    if (recording()) tape.put(&play_vectors, std::pair<GLint, GLsizei>(location, count), v, sizeof(float) * 3 * count);
}

void(APIENTRY* real_Uniform1i)(GLint, GLint);
void play_integer(const BYTE* p) {
    const auto& a = *reinterpret_cast<const std::pair<GLint, GLint>*>(p);
    real_Uniform1i(a.first, a.second);
}
void APIENTRY my_Uniform1i(GLint location, GLint value) {
    real_Uniform1i(location, value);
    if (!recording()) return;
    camera.read_integer(location, value);
    tape.put(&play_integer, std::pair<GLint, GLint>(location, value));
}

// ======================== Fonctions dont on suit l'effet ========================
void(APIENTRY* real_UseProgram)(GLuint);
void play_program(const BYTE* p) { real_UseProgram(*reinterpret_cast<const GLuint*>(p)); }
void APIENTRY my_UseProgram(GLuint id) {
    real_UseProgram(id);
    if (ours()) current_program = id;
    if (!recording()) return;
    camera.use_program(id);
    tape.put(&play_program, id);
}
void(APIENTRY* real_LinkProgram)(GLuint);
void APIENTRY my_LinkProgram(GLuint id) {
    real_LinkProgram(id);
    if (GetCurrentThreadId() == render_thread) camera.forget_program(id);
}

constexpr GLenum READ_FRAMEBUFFER = 0x8CA8, DRAW_FRAMEBUFFER = 0x8CA9;
void(APIENTRY* real_BindFramebuffer)(GLenum, GLuint);
void play_framebuffer(const BYTE* p) {
    const auto& a = *reinterpret_cast<const std::pair<GLenum, GLuint>*>(p);
    real_BindFramebuffer(a.first, a.second);
}
void APIENTRY my_BindFramebuffer(GLenum target, GLuint id) {
    real_BindFramebuffer(target, id);
    if (ours()) {
        if (target != DRAW_FRAMEBUFFER) read_framebuffer = id;
        if (target != READ_FRAMEBUFFER) draw_framebuffer = id;
    }
    if (!recording()) return;
    if (target != READ_FRAMEBUFFER) segments.emplace_back();
    tape.put(&play_framebuffer, std::pair<GLenum, GLuint>(target, id));
}

// ======================== Corps du joueur ========================
// Le jeu dessine son personnage piece par piece ; a la place de sa tenue, notre corps, et rien d'autre que ses mains.
avatar::Wish body;
struct Game { avatar::Theirs theirs; cam::Mat4 placed, bones[avatar::BONES]; unsigned age = 99; } character;  // tel que le jeu l'a pose, a l'image d'avant ; age : en images
avatar::Body posed;
figure::Bones rings;
bool posed_now = false;            // dress a pose un corps pour cette image
figure::Colours worn = figure::plain();                    // les couleurs de sa tenue, d'apres les pieces dessinees a l'image d'avant
figure::Wardrobe wardrobe;
bool dressing = false;
size_t body_segment = 0, shadow_segment = 0;               // passages ou il est deja dessine
unsigned hands_age = 99;
unsigned bodiless = 0;             // images ou le jeu n'a pas dessine le personnage : mains et tablette perdent leur bras
cam::Mat4 hand_place;
void send_bones(GLint location, const cam::Mat4* pose, int count) {
    std::vector<float> bones(size_t(count) * 16);
    for (int i = 0; i < count; ++i) pose[i].to(&bones[size_t(i) * 16]);
    real_UniformMatrix4fv(location, count, GL_FALSE, bones.data());
    tape.put(&play_raw_matrix, RawMatrix{location, count, GL_FALSE}, bones.data(), bones.size() * sizeof(float));
}
bool draw_hands();
bool draw_figure(const cam::Mat4& placed, bool shadow);
// Sa place pour l'image suivante ; le sol, lisse : une marche ne fait pas tressauter le corps.
void read_character(const SceneCamera::Skin& skin, const avatar::Skeleton& skeleton, const cam::Mat4& placed) {
    for (int i = 0; i < avatar::BONES * 16; ++i) character.bones[i / 16].m[i % 16] = skin.bones[1][i] + (skin.bones[0][i] - skin.bones[1][i]) * double(skin.ratio);
    const double before = character.theirs.ground;
    character.theirs = avatar::theirs(skeleton, character.bones, placed);
    if (character.age < 3 && std::abs(character.theirs.ground - before) < 0.4) character.theirs.ground = before + 0.3 * (character.theirs.ground - before);
    character.placed = placed;
    character.age = 0;
}
// Une piece du personnage est sur le point d'etre dessinee : jamais telle quelle.
void show_body() {
    const SceneCamera::Skin* skin = camera.skin();
    const avatar::Skeleton* skeleton = tracker.skeleton();
    if (!body.shown || !skin || !skeleton || !skin->known[0] || !skin->known[1]) return;
    const cam::Mat4 placed = camera.to_rest() * cam::Mat4::from(camera.placed());
    if (character.age) read_character(*skin, *skeleton, placed);
    if (tracker.only_hands()) {
        hand_place = placed;
        if (posed_now && body.fingers) draw_hands();
        return;
    }
    wardrobe.wear(tracker.garment(current_program));
    dressing = true;
    if (posed_now && camera.opaque() && body_segment != segments.size() && draw_figure(placed, false)) body_segment = segments.size();
}
// Son ombre : la notre. Faux : laisser celle du jeu.
bool cast_body() {
    if (!posed_now || character.age > 3) return false;
    if (tracker.skeleton() && !tracker.only_hands() && shadow_segment != segments.size() && draw_figure(character.placed, true)) shadow_segment = segments.size();
    return true;
}

// Porte ou bouton dont une piece bouge : dessiner cette piece a part. Definis apres DrawOp.
bool draw_in_parts(GLenum mode, GLsizei count, GLenum type, const void* offset);
void draw_guests(GLint location, const float* world, GLenum mode);
void(APIENTRY* real_GenBuffers)(GLsizei, GLuint*);
extern void(APIENTRY* real_BufferData)(GLenum, IntPtr, const void*, GLenum);

// Dessins et effacements : sautes a la relecture dans les passages identiques pour les deux yeux.
template <class Tag, bool Draw, class... A>
struct DrawOp {
    struct Args { unsigned segment; std::tuple<A...> values; };
    inline static void(APIENTRY* real)(A...) = nullptr;
    static void APIENTRY hook(A... a) {
        if (Draw && recording()) {
            if (camera.own_body()) { ++hidden; show_body(); return; }
            if (camera.own_shadow() && cast_body()) return;
        }
        if constexpr (std::is_same_v<Tag, op::TagDrawElements>) if (recording() && draw_in_parts(a...)) return;
        run(a...);
    }
    static void run(A... a) {
        real(a...);
        if (!recording()) return;
        if (Draw) ++(camera.shared_pass() ? segments.back().shared : segments.back().other);
        tape.put(&play, Args{unsigned(segments.size() - 1), std::tuple<A...>(a...)});
    }
    static void play(const BYTE* p) {
        const auto& a = *reinterpret_cast<const Args*>(p);
        if (skip(a.segment)) { ++skipped; return; }
        std::apply(real, a.values);
    }
};
#define DRAW_FUNCTIONS(X) \
    X(Clear, false, GLbitfield) X(DrawArrays, true, GLenum, GLint, GLsizei) X(DrawElements, true, GLenum, GLsizei, GLenum, const void*) \
    X(DrawArraysInstanced, true, GLenum, GLint, GLsizei, GLsizei) \
    X(DrawElementsInstanced, true, GLenum, GLsizei, GLenum, const void*, GLsizei) \
    X(DrawRangeElements, true, GLenum, GLuint, GLuint, GLsizei, GLenum, const void*) \
    X(DrawElementsBaseVertex, true, GLenum, GLsizei, GLenum, const void*, GLint)
namespace op {
#define DECLARE_DRAW(name, draw, ...) using name = DrawOp<struct Tag##name, draw, __VA_ARGS__>;
DRAW_FUNCTIONS(DECLARE_DRAW)
}
bool draw_in_parts(GLenum mode, GLsizei count, GLenum type, const void* offset) {
    GLint location = -1;
    // Vers la fenetre : l'interface, qui cree sans cesse des tampons.
    const float* world = mode == GL_TRIANGLES && draw_framebuffer && count > 0 ? camera.world(location) : nullptr;
    if (!world) return false;
    const auto place = [&](const float* m) {
        real_UniformMatrix4fv(location, 1, GL_FALSE, m);
        tape.put(&play_raw_matrix, RawMatrix{location, 1, GL_FALSE}, m, sizeof(float) * 16);
    };
    float carried[16];
    if (carrier.busy() && carrier.draw(tracker.indices(), world, camera.to_rest(), carried)) {
        place(carried);
        op::DrawElements::run(mode, count, type, offset);
        place(world);
        return true;
    }
    if (places::Map* map = world_map) map->drawn(world, camera.to_rest());
    if (camera.opaque()) draw_guests(location, world, mode);
    const PartTracker::Found* model = tracker.recognise(type);
    const size_t size = type == GL_UNSIGNED_INT ? 4 : 2;
    bool moved = model && tracker.place(*model, world, camera.to_rest(), unsigned(size_t(offset) / 2), unsigned(count));
    // Solide pour les mains, sauf ce qu'elles portent ; un bouton doit pouvoir s'enfoncer.
    if (camera.matter() && !(model && (model->model->carried || tracker.mine()))) {
        bool soft = false;
        if (model) for (const parts::Part& part : model->model->parts) soft |= part.kind == parts::BUTTON || part.kind == parts::KEY || part.kind == parts::SLIDER;
        const auto fixtures = around.drawn(tracker, type, unsigned(size_t(offset)), unsigned(count), world, camera.to_rest(), soft, camera.glass());
        if (fixtures) moved = tracker.place(*fixtures, world, camera.to_rest(), unsigned(size_t(offset) / size), unsigned(count));
    }
    if (!moved) return false;
    tracker.split([&](unsigned first, unsigned number, const float* moved) {
        if (moved) place(moved);
        op::DrawElements::run(mode, GLsizei(number), type, reinterpret_cast<const void*>(size_t(first) * size));
        if (moved) place(world);
    });
    return true;
}

// Le reste de l'equipement, que le jeu ne dessine pas ou dessine ailleurs : invite juste avant un objet ordinaire, avec ses reglages
// et les memes attributs, mais nos copies des modeles.
void draw_guests(GLint location, const float* world, GLenum mode) {
    const auto& guests = tracker.guests(current_program);
    if (guests.empty() || !real_GenBuffers) return;
    struct Copy { GLuint vertices = 0, indices = 0; };
    static std::unordered_map<const parts::Model*, Copy> copies;
    const GLuint vertices = tracker.vertices(), indices = tracker.indices();
    const std::vector<PartTracker::Pointer> pointers = tracker.pointers();
    for (const auto& guest : guests) if (Copy& copy = copies[guest.model]; !copy.vertices) {
        real_GenBuffers(1, &copy.vertices);
        real_GenBuffers(1, &copy.indices);
        op::BindBuffer::real(0x8892 /* ARRAY_BUFFER */, copy.vertices);
        real_BufferData(0x8892, IntPtr(guest.model->vertices.size()), guest.model->vertices.data(), 0x88E4 /* STATIC_DRAW */);
        op::BindBuffer::real(0x8893 /* ELEMENT_ARRAY_BUFFER */, copy.indices);
        real_BufferData(0x8893, IntPtr(guest.model->order.size() * 2), guest.model->order.data(), 0x88E4);
    }
    const auto bind = [&](GLuint v, GLuint i) {
        op::BindBuffer::run(0x8892, v);
        for (const auto& p : pointers) op::VertexAttribPointer::run(p.index, p.size, p.type, p.normalized, p.stride, p.at);
        op::BindBuffer::run(0x8893, i);
    };
    const auto place = [&](const float* m) {
        real_UniformMatrix4fv(location, 1, GL_FALSE, m);
        tape.put(&play_raw_matrix, RawMatrix{location, 1, GL_FALSE}, m, sizeof(float) * 16);
    };
    const cam::Mat4 back = cam::rigid_inverse(camera.to_rest());
    for (const auto& guest : guests) {
        float m[16];
        (back * guest.place).to(m);
        bind(copies[guest.model].vertices, copies[guest.model].indices);
        place(m);
        op::DrawElements::run(mode, GLsizei(guest.model->order.size()), GL_UNSIGNED_SHORT, nullptr);
    }
    bind(vertices, indices);
    place(world);
}

// Notre modele, dessine par le programme du jeu, avec sa lumiere, a la place de la piece en cours. Faux : ce programme ne peut pas l'accueillir.
struct Sewn { GLuint vertices = 0, indices = 0; };
void hang(Sewn& copy, const std::vector<unsigned char>& vertices, const std::vector<unsigned>& indices) {
    if (!copy.vertices) real_GenBuffers(1, &copy.vertices);
    if (!copy.indices) real_GenBuffers(1, &copy.indices);
    op::BindBuffer::real(0x8892 /* ARRAY_BUFFER */, copy.vertices);
    real_BufferData(0x8892, IntPtr(vertices.size()), vertices.data(), 0x88E4 /* STATIC_DRAW */);
    op::BindBuffer::real(0x8893 /* ELEMENT_ARRAY_BUFFER */, copy.indices);
    real_BufferData(0x8893, IntPtr(indices.size() * 4), indices.data(), 0x88E4);
}
bool fits(const std::vector<PartTracker::Pointer>& pointers) {
    if (!real_GenBuffers || pointers.empty()) return false;
    for (const auto& p : pointers) if (p.stride != GLsizei(avatar::VERTEX_BYTES) || size_t(p.at) >= avatar::VERTEX_BYTES) return false;
    return true;
}
template <class Draw>
void draw_sewn(const Sewn& copy, const std::vector<PartTracker::Pointer>& pointers, const std::vector<cam::Mat4>& bones, const Draw& draw) {
    const GLuint vertices = tracker.vertices(), indices = tracker.indices();
    const auto bind = [&](GLuint v, GLuint i) {
        op::BindBuffer::run(0x8892, v);
        for (const auto& p : pointers) op::VertexAttribPointer::run(p.index, p.size, p.type, p.normalized, p.stride, p.at);
        op::BindBuffer::run(0x8893, i);
    };
    for (const GLint at : {camera.skin()->now, camera.skin()->before}) if (at >= 0) send_bones(at, bones.data(), int(bones.size()));
    bind(copy.vertices, copy.indices);
    draw();
    bind(vertices, indices);
}

bool draw_figure(const cam::Mat4& placed, bool shadow) {
    const std::vector<PartTracker::Pointer> pointers = tracker.pointers();
    if (!fits(pointers)) return false;
    static Sewn copy;
    static figure::Skin skin;
    static figure::Colours sewn{};
    if (skin.indices.empty() || sewn != worn) {
        sewn = worn;
        skin = figure::sew(sewn);
        hang(copy, skin.vertices, skin.indices);
    }
    const cam::Mat4 back = cam::scaled_inverse(placed);
    std::vector<cam::Mat4> bones(rings.begin(), rings.end());
    for (cam::Mat4& bone : bones) bone = back * bone;
    draw_sewn(copy, pointers, bones, [&] {
        for (const int part : {int(figure::BODY), int(figure::PACK), int(figure::REST)}) if (part == figure::BODY || (part == figure::PACK ? body.pack : shadow))
            op::DrawElements::run(GL_TRIANGLES, GLsizei(skin.from[part + 1] - skin.from[part]), GL_UNSIGNED_INT, reinterpret_cast<const void*>(size_t(skin.from[part]) * 4));
    });
    return true;
}

// Les mains du personnage : notre copie de leur modele, dont les sommets suivent nos doigts.
bool draw_hands() {
    const hand_rig::Rig* const rig = tracker.rig();
    const std::vector<PartTracker::Pointer> pointers = tracker.pointers();
    if (!rig || !fits(pointers)) return false;
    const auto colour = tracker.hand_colour();
    unsigned key = 0;
    std::memcpy(&key, colour.data(), 4);
    static std::map<std::pair<const hand_rig::Rig*, unsigned>, Sewn> copies;
    Sewn& copy = copies[{rig, key}];
    if (!copy.vertices) {
        hand_rig::Rig painted = *rig;
        hand_rig::paint(painted, colour.data());
        hang(copy, painted.vertices, painted.indices);
    }
    draw_sewn(copy, pointers, hand_rig::pose(*rig, posed, hand_place, body), [&] { op::DrawElements::run(GL_TRIANGLES, GLsizei(rig->indices.size()), GL_UNSIGNED_INT, nullptr); });
    hands_age = 0;
    return true;
}

void(APIENTRY* real_BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
using Blit = std::tuple<GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum>;
void play_blit(const BYTE* p) { std::apply(real_BlitFramebuffer, *reinterpret_cast<const Blit*>(p)); }
void APIENTRY my_BlitFramebuffer(GLint a, GLint b, GLint c, GLint d, GLint e, GLint f, GLint g, GLint h, GLbitfield mask, GLenum filter) {
    real_BlitFramebuffer(a, b, c, d, e, f, g, h, mask, filter);
    if (!recording()) return;
    if ((mask & GL_DEPTH_BUFFER_BIT) && camera.seen() && draw_framebuffer) depth_framebuffer = draw_framebuffer;
    tape.put(&play_blit, Blit(a, b, c, d, e, f, g, h, mask, filter));
}

struct BufferUpload { GLenum target, usage; IntPtr offset, size; bool has_data; };
void(APIENTRY* real_BufferData)(GLenum, IntPtr, const void*, GLenum);
void(APIENTRY* real_BufferSubData)(GLenum, IntPtr, IntPtr, const void*);
void play_buffer(const BYTE* p) {
    const auto& a = *reinterpret_cast<const BufferUpload*>(p);
    real_BufferData(a.target, a.size, a.has_data ? Tape::extra_of<BufferUpload>(p) : nullptr, a.usage);
}
void play_sub_buffer(const BYTE* p) {
    const auto& a = *reinterpret_cast<const BufferUpload*>(p);
    real_BufferSubData(a.target, a.offset, a.size, Tape::extra_of<BufferUpload>(p));
}
void APIENTRY my_BufferData(GLenum target, IntPtr size, const void* data, GLenum usage) {
    real_BufferData(target, size, data, usage);
    if (ours()) {
        tracker.rewritten(target);
        if (target == 0x8892 || target == 0x8893) around.rewritten(target == 0x8892 ? tracker.vertices() : tracker.indices());
    }
    if (recording()) tape.put(&play_buffer, BufferUpload{target, usage, 0, size, data != nullptr}, data, data ? size_t(size) : 0);
}
void APIENTRY my_BufferSubData(GLenum target, IntPtr offset, IntPtr size, const void* data) {
    real_BufferSubData(target, offset, size, data);
    if (recording() && data) tape.put(&play_sub_buffer, BufferUpload{target, 0, offset, size, true}, data, size_t(size));
}
void(APIENTRY* real_DrawBuffers)(GLsizei, const GLenum*);
void play_draw_buffers(const BYTE* p) { real_DrawBuffers(*reinterpret_cast<const GLsizei*>(p), reinterpret_cast<const GLenum*>(Tape::extra_of<GLsizei>(p))); }
void APIENTRY my_DrawBuffers(GLsizei count, const GLenum* buffers) {
    real_DrawBuffers(count, buffers);
    if (recording()) tape.put(&play_draw_buffers, count, buffers, sizeof(GLenum) * count);
}

// ======================== Installation ========================
struct Entry { const char* name; void* mine; void** real; };
#define ENTRY(name, ...) {"gl" #name, reinterpret_cast<void*>(&op::name::hook), reinterpret_cast<void**>(&op::name::real)},
#define SPECIAL(name) {"gl" #name, reinterpret_cast<void*>(&my_##name), reinterpret_cast<void**>(&real_##name)},
const Entry entries[] = {
    VALUE_FUNCTIONS(ENTRY) ARRAY_FUNCTIONS(ENTRY) DELETE_FUNCTIONS(ENTRY) DRAW_FUNCTIONS(ENTRY)
    SPECIAL(UniformMatrix4fv) SPECIAL(Uniform1i) SPECIAL(Uniform3f) SPECIAL(Uniform3fv) SPECIAL(UseProgram) SPECIAL(LinkProgram)
    SPECIAL(BindFramebuffer) SPECIAL(BlitFramebuffer) SPECIAL(BufferData) SPECIAL(BufferSubData) SPECIAL(DrawBuffers)};

// Fonctions qu'il est normal de n'executer qu'une fois (creation, lecture, envoi de textures).
bool once(const std::string& name) {
    static const char* prefixes[] = {"glGen", "glGet", "glIs", "glTexImage", "glTexSubImage", "glCompressedTex", "glCreate", "glDelete",
                                     "glShader", "glCompile", "glLink", "glAttach", "glDetach", "glBindAttrib", "glBindFrag", "glCheck",
                                     "glFlush", "glFinish", "glReadPixels", "glFenceSync", "glClientWait", "glValidate", "glTexStorage"};
    for (const char* prefix : prefixes) if (!name.rfind(prefix, 0)) return true;
    return false;
}
// Fonctions que l'on ne sait pas rejouer. Si l'image en contient une, pas de relecture :
// un etat incomplet pourrait faire planter le jeu.
struct Unknown { std::string name; const unsigned long long* calls; unsigned long long seen; };
std::vector<Unknown> unknown;
bool unsafe = false;
void look_for_unknown() {
    unsafe = false;
    for (Unknown& function : unknown) {
        if (*function.calls == function.seen) continue;
        if (!function.seen) logger(("relief : fonction inconnue " + function.name).c_str());
        function.seen = *function.calls;
        unsafe = true;
    }
}
}  // namespace

bool stereo::install(CameraSource& source, Log log) {
    logger = log;
    render_thread = GetCurrentThreadId();
    timer.install();
    depth.install();
    around.install();
    // Renseigner toutes les fonctions reelles : certaines servent a la relecture d'une autre.
    for (const Entry& entry : entries) *entry.real = gl_table::address(entry.name);
    load_gl(real_GenBuffers, "glGenBuffers");
    if (!camera.install(source) || !real_UniformMatrix4fv || !real_Uniform3f) { log("relief : OpenGL incomplet"); return false; }
    const auto found = gl_table::replace([](const std::string& name, void* real) -> void* {
        for (const Entry& entry : entries) if (name == entry.name) { *entry.real = real; return entry.mine; }
        if (once(name)) return gl_table::counted(name, real);
        const unsigned long long* calls = nullptr;
        void* relay = gl_table::counted(name, real, &calls);
        if (calls) unknown.push_back({name, calls, 0});
        return relay;
    });
    char message[160];
    std::snprintf(message, sizeof(message), "relief : %u pointeurs OpenGL suivis, %u imports", found.pointers, found.imports);
    log(message);
    GLint id = 0;
    glGetIntegerv(0x8CA6 /* DRAW_FRAMEBUFFER_BINDING */, &id);
    draw_framebuffer = GLuint(id);
    glGetIntegerv(0x8CAA /* READ_FRAMEBUFFER_BINDING */, &id);
    read_framebuffer = GLuint(id);
    glGetIntegerv(0x8B8D /* CURRENT_PROGRAM */, &id);
    current_program = GLuint(id);
    return found.pointers > 5;
}

void stereo::begin(const View views[2], int width, int height, double apart) {
    window_width = width;
    window_height = height;
    tape.clear();
    skipped = hidden = 0;
    ++character.age;
    ++hands_age;
    if (dressing) worn = wardrobe.colours();
    wardrobe = {};
    dressing = false;
    body_segment = shadow_segment = 0;
    eye_index = 0;
    segments.assign(1, {});
    depth_framebuffer = 0;
    depth.forget();
    camera.begin(views, double(width) / height, apart);
    tracker.begin();
    carrier.begin();
    around.begin();
    if (places::Map* map = world_map) map->begin();
    camera.use_program(current_program);
    timer.begin();
    active = true;
}

bool stereo::has_scene() { return active && camera.seen() && !tape.overflow(); }

bool stereo::replay_right() {
    look_for_unknown();
    if (!has_scene() || unsafe) return false;
    timer.left_done();
    replaying = true;
    eye_index = 1;
    tape.play();
    replaying = false;
    eye_index = 0;
    timer.right_done();
    return true;
}

size_t stereo::load_parts(const std::wstring& models) {
    const size_t known = tracker.load(models);
    around.seek(tracker.fused());
    return known;
}
const std::vector<parts::Visible>& stereo::visible_parts() { return tracker.visible(); }
const parts::Model* stereo::equipment(int id, bool lying) { return lying ? tracker.lying(id) : tracker.equipment(id); }
void stereo::wear(const std::vector<const parts::Model*>& owned, const Shown& held, const std::vector<Shown>& others) {
    PartTracker::Outfit outfit{owned, {held.model, held.place}, {}};
    for (const Shown& other : others) outfit.others.push_back({other.model, other.place});
    tracker.wear(std::move(outfit));
}
void stereo::dress(const avatar::Wish& wish) {
    static Footwork feet;
    body = wish;
    posed_now = body.shown && character.age <= 3;
    bodiless += body.shown && !posed_now;
    if (!posed_now || !avatar::on_feet(character.theirs, body.posture)) feet.forget();
    else {
        const double ground = character.theirs.ground;
        body.stand = feet.update({avatar::nape(body.head, body.turned), body.moved, body.turned, body.spun, ground, avatar::standing_size(body.posture, ground), body.now});
    }
    if (!posed_now) return;
    posed = avatar::pose(character.theirs, body);
    rings = figure::pose(posed);
}
const avatar::Body* stereo::dressed() { return posed_now ? &posed : nullptr; }
const figure::Bones* stereo::dressed_bones() { return posed_now ? &rings : nullptr; }
const avatar::Stand& stereo::stand() { return body.stand; }
std::string stereo::body_record() {
    std::string out;
    const auto put = [&](const cam::Mat4& m) { char number[32]; for (const double v : m.m) { std::snprintf(number, sizeof(number), "%.6f ", v); out += number; } out += "\n"; };
    put(character.placed); put(body.head); put(body.wrist[0]); put(body.wrist[1]);
    for (const cam::Mat4& m : character.bones) put(m);
    return out + std::to_string(int(body.posture)) + " " + std::to_string(body.turned) + "\n";
}
void stereo::wrist(bool on, bool read, bool tags, const cam::Mat4& place) { camera.wrist = {on, read, tags, place}; }
int stereo::notices() { return camera.notices(); }
std::string stereo::list_interface() {
    static std::vector<SceneCamera::Element> elements;
    std::string out;
    char line[80];
    for (const auto& e : elements) { std::snprintf(line, sizeof(line), "  element %.3f %.3f %.3f %.3f\n", e.x, e.y, e.wide, e.high); out += line; }
    elements.clear();
    camera.watched = &elements;
    return out;
}
void stereo::show_interface(const Screen& screen) { camera.screen = screen; }
int stereo::crowd(double x, double y) { camera.spot = {float(x), float(y)}; return camera.crowd(); }
bool stereo::shows_hand(int hand) { return body.shown && body.fingers && !body.gloved[hand] && !hands_age; }
void stereo::feel(const std::vector<cam::Vec3>& points) { around.feel(points); }
const std::vector<solid::Thing>& stereo::surroundings() { return around.things(); }
const places::Map* stereo::world_places() { return world_map; }
void stereo::load_places(const std::wstring& tiles, Log log) {
    std::thread([tiles, log] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        auto map = std::make_unique<places::Map>();
        std::error_code failed;
        for (std::filesystem::recursive_directory_iterator file(tiles, failed), end; !failed && file != end; file.increment(failed)) {
            if (file->path().extension() != L".xml") continue;
            std::ifstream in(file->path(), std::ios::binary);
            map->add(places::read({std::istreambuf_iterator<char>(in), {}}));
        }
        log(("interrupteurs du monde : " + std::to_string(map->switches())).c_str());
        world_map = map.release();
    }).detach();
}
const CameraSource::Standing& stereo::shown_standing() { return camera.last_standing(); }
void stereo::hold_object(int hand, const ObjectCarrier::Hold& hold) { carrier.hold(hand, hold); }
void stereo::pass_object(int from, int to, const cam::Mat4& grip) { carrier.pass(from, to, grip); }
bool stereo::missed(int hand) { return carrier.missed(hand); }
const ObjectCarrier& stereo::carried() { return carrier; }
bool stereo::carrying(int hand) { return carrier.carrying(hand); }
void stereo::move_parts(const std::vector<parts::Motion>& motions) { tracker.move(motions); }
void stereo::probe(const std::vector<cam::Vec3>& points) { depth.want(points); }
void stereo::read_depth() { if (has_scene()) depth.read(depth_framebuffer, read_framebuffer, camera.view(0), window_width, window_height); }
bool stereo::probed(std::vector<cam::Vec3>& points, std::vector<double>& clearance) { return depth.result(points, clearance); }
bool stereo::panel_hit(cam::Vec3 origin, cam::Vec3 direction, double& x, double& y, double& distance) { return camera.panel_hit(origin, direction, x, y, distance); }

void stereo::end(Log log) {
    if (active) camera.remember_panel();
    active = false;
    around.end();
    for (const auto& [destroy, name] : pending_deletes) destroy(1, &name);
    pending_deletes.clear();
    if (timer.due())
        timer.report(std::to_string(tape.commands()) + " commandes, " + std::to_string(skipped) + " evitees, " + std::to_string(hidden) + " du corps masques, " + std::to_string(std::exchange(bodiless, 0)) + " images sans corps, " + around.describe() + (camera.seen() ? "" : ", pas de scene 3D") + (tape.overflow() ? ", image trop grosse" : ""), log);
}
