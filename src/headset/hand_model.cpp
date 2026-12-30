#include "headset/hand_model.hpp"
#include <windows.h>
#include <GL/gl.h>

#include <cstddef>
#include <cstring>
#include <initializer_list>
#include <utility>

// Modele de main "generic-hand" (immersive-web/webxr-input-profiles, licence MIT), anime par les
// articulations suivies. Corps sombre et contour clair, a la maniere des mains du Quest.
namespace {
using cam::Mat4;

const char* const VERTEX = R"(#version 330 compatibility
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 weight;
layout(location = 3) in vec4 bone;
uniform mat4 bones[26];
uniform mat4 projection;
uniform float grow;                   // epaisseur du contour
out vec3 where, facing;
out float arm;                        // distance au-dela du poignet
void main() {
    mat4 skin = weight.x * bones[int(bone.x)] + weight.y * bones[int(bone.y)] + weight.z * bones[int(bone.z)] + weight.w * bones[int(bone.w)];
    facing = normalize(mat3(skin) * normal);
    vec4 p = skin * vec4(position, 1.0);
    where = p.xyz / p.w + facing * grow;
    arm = position.y - 0.056;         // le poignet du modele est a y = 0.056, le bras vers +y
    gl_Position = projection * vec4(where, 1.0);
})";

const char* const FRAGMENT = R"(#version 330 compatibility
in vec3 where, facing;
in float arm;
out vec4 color;
uniform float outline, glow;
void main() {
    vec3 n = normalize(facing), eye = normalize(-where);
    float rim = pow(1.0 - clamp(dot(n, eye), 0.0, 1.0), 2.4);
    float light = 0.62 + 0.38 * clamp(dot(n, normalize(vec3(-0.25, 0.85, 0.45))), 0.0, 1.0);
    vec3 body = mix(vec3(0.17, 0.18, 0.20) * light, vec3(0.62, 0.66, 0.72), rim * 0.75);
    vec3 edge = mix(vec3(0.93, 0.95, 0.98), vec3(0.45, 0.80, 1.0), glow);
    float fade = 1.0 - smoothstep(-0.028, 0.012, arm);
    color = mix(vec4(body, 0.93 * fade), vec4(edge, 0.9 * fade), outline);
})";

struct Vertex { float position[3], normal[3], weight[4]; unsigned char bone[4]; };
static_assert(sizeof(Vertex) == 44);
struct Model { const Vertex* vertices; const unsigned short* indices; const float (*inverse)[16]; unsigned count; } models[2];

GLuint program = 0;
bool broken = false;
GLint where_bones, where_projection, where_grow, where_outline, where_glow;
GLuint(APIENTRY* CreateShader)(GLenum);
void(APIENTRY* ShaderSource)(GLuint, GLsizei, const char* const*, const GLint*);
void(APIENTRY* CompileShader)(GLuint);
GLuint(APIENTRY* CreateProgram)();
void(APIENTRY* AttachShader)(GLuint, GLuint);
void(APIENTRY* LinkProgram)(GLuint);
void(APIENTRY* GetProgramiv)(GLuint, GLenum, GLint*);
void(APIENTRY* UseProgram)(GLuint);
GLint(APIENTRY* GetUniformLocation)(GLuint, const char*);
void(APIENTRY* UniformMatrix4fv)(GLint, GLsizei, GLboolean, const GLfloat*);
void(APIENTRY* Uniform1f)(GLint, GLfloat);
void(APIENTRY* VertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
void(APIENTRY* EnableVertexAttribArray)(GLuint);
void(APIENTRY* DisableVertexAttribArray)(GLuint);

bool prepare() {
    if (program || broken) return program != 0;
    broken = true;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&prepare), &self);
    const HRSRC resource = FindResourceW(self, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(10) /* RCDATA */);
    if (!resource) return false;
    const auto* at = static_cast<const BYTE*>(LockResource(LoadResource(self, resource)));
    for (Model& model : models) {
        unsigned vertices, indices;
        std::memcpy(&vertices, at, 4);
        std::memcpy(&indices, at + 4, 4);
        model.vertices = reinterpret_cast<const Vertex*>(at + 8);
        model.indices = reinterpret_cast<const unsigned short*>(model.vertices + vertices);
        model.inverse = reinterpret_cast<const float(*)[16]>(model.indices + indices);
        model.count = indices;
        at = reinterpret_cast<const BYTE*>(model.inverse + 26);
    }
#define LOAD(name) name = reinterpret_cast<decltype(name)>(wglGetProcAddress("gl" #name)); if (!name) return false;
    LOAD(CreateShader) LOAD(ShaderSource) LOAD(CompileShader) LOAD(CreateProgram) LOAD(AttachShader) LOAD(LinkProgram) LOAD(GetProgramiv)
    LOAD(UseProgram) LOAD(GetUniformLocation) LOAD(UniformMatrix4fv) LOAD(Uniform1f) LOAD(VertexAttribPointer) LOAD(EnableVertexAttribArray)
    LOAD(DisableVertexAttribArray)
    const GLuint built = CreateProgram();
    for (const auto& [kind, source] : {std::pair<GLenum, const char*>{0x8B31, VERTEX}, {0x8B30, FRAGMENT}}) {
        const GLuint shader = CreateShader(kind);
        ShaderSource(shader, 1, &source, nullptr);
        CompileShader(shader);
        AttachShader(built, shader);
    }
    LinkProgram(built);
    GLint linked = 0;
    GetProgramiv(built, 0x8B82 /* GL_LINK_STATUS */, &linked);
    if (!linked) return false;
    where_bones = GetUniformLocation(built, "bones");
    where_projection = GetUniformLocation(built, "projection");
    where_grow = GetUniformLocation(built, "grow");
    where_outline = GetUniformLocation(built, "outline");
    where_glow = GetUniformLocation(built, "glow");
    program = built;
    broken = false;
    return true;
}

void draw_one(const hand::Hand& h, const Model& model, const Mat4& to_eye) {
    float bones[26][16];
    for (int j = 0; j < 26; ++j) (to_eye * h.joints[j] * Mat4::from(model.inverse[j])).to(bones[j]);
    UniformMatrix4fv(where_bones, 26, GL_FALSE, bones[0]);
    Uniform1f(where_glow, (h.trigger > h.squeeze ? h.trigger : h.squeeze) * 0.8f);
    VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), model.vertices->position);
    VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), model.vertices->normal);
    VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), model.vertices->weight);
    VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(Vertex), model.vertices->bone);
    const auto pass = [&](float grow, float outline) {
        Uniform1f(where_grow, grow);
        Uniform1f(where_outline, outline);
        glDrawElements(GL_TRIANGLES, GLsizei(model.count), GL_UNSIGNED_SHORT, model.indices);
    };
    // 1. profondeur seule, pour ne pas voir l'interieur ; 2. corps ; 3. contour, derriere le corps.
    glDepthMask(GL_TRUE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    pass(0, 0);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_EQUAL);
    pass(0, 0);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_FRONT);
    pass(0.0013f, 1);
    glDisable(GL_CULL_FACE);
}
}  // namespace

void hand_model::draw(const hand::Pair& state, const cam::Fov& fov, const Mat4& eye_pose, const Ray& ray, const std::vector<float>& solids) {
    const Mat4 to_eye = cam::rigid_inverse(eye_pose);
    float m[16];
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    if (ray.hand >= 0 && ray.length > 0 && state[ray.hand].visible) {
        const auto& h = state[ray.hand];
        cam::projection(fov, {-1.0002, -0.02}).to(m);
        glMatrixMode(GL_PROJECTION);
        glLoadMatrixf(m);
        (to_eye * h.aim).to(m);
        glMatrixMode(GL_MODELVIEW);
        glLoadMatrixf(m);
        if (!ray.dot_only) {
            glLineWidth(3);
            glBegin(GL_LINES);  // rayon qui apparait progressivement
            glColor4f(0.8f, 0.9f, 1, 0.0f); glVertex3d(0, 0, -0.03);
            glColor4f(0.8f, 0.9f, 1, 0.85f); glVertex3d(0, 0, -ray.length);
            glEnd();
        }
        const double r = (h.trigger > 0.5f || h.squeeze > 0.5f ? 0.004 : 0.0065) * (ray.length < 0.4 ? 0.4 : ray.length);
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(1, 1, 1, 0.95f);
        for (int i = 0; i < 24; ++i) glVertex3d(r * std::cos(i * 0.2618), r * std::sin(i * 0.2618), -ray.length);
        glEnd();
    }
    if (prepare()) {
        glClearDepth(1);
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        cam::projection(fov, {-1.002, -0.02}).to(m);
        if (!solids.empty()) {  // profondeur seule, un peu reculee : la main posee sur une surface reste visible
            float view[16];
            to_eye.to(view);
            glMatrixMode(GL_PROJECTION);
            glLoadMatrixf(m);
            glMatrixMode(GL_MODELVIEW);
            glLoadMatrixf(view);
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
            glDepthFunc(GL_LESS);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(1, 4000);
            glEnableClientState(GL_VERTEX_ARRAY);
            glVertexPointer(3, GL_FLOAT, 0, solids.data());
            glDrawArrays(GL_TRIANGLES, 0, GLsizei(solids.size() / 3));
            glDisableClientState(GL_VERTEX_ARRAY);
            glDisable(GL_POLYGON_OFFSET_FILL);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        }
        UseProgram(program);
        UniformMatrix4fv(where_projection, 1, GL_FALSE, m);
        for (GLuint i = 0; i < 4; ++i) EnableVertexAttribArray(i);
        for (int i = 0; i < 2; ++i) {
            glDepthFunc(GL_LESS);
            if (state[i].shown()) draw_one(state[i], models[i], to_eye);
        }
        for (GLuint i = 0; i < 4; ++i) DisableVertexAttribArray(i);
        UseProgram(0);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glDisable(GL_DEPTH_TEST);
    }
    glDisable(GL_BLEND);
}
