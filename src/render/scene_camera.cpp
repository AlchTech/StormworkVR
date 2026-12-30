#include "render_gl.hpp"
#include "scene_camera.hpp"
#include <cmath>
#include <cstring>

using cam::GameCamera;
using cam::Mat4;

namespace {
void(APIENTRY* GetProgramiv)(GLuint, GLenum, GLint*);
void(APIENTRY* GetActiveUniform)(GLuint, GLuint, GLsizei, GLsizei*, GLint*, GLenum*, char*);
GLint(APIENTRY* GetUniformLocation)(GLuint, const char*);
}  // namespace

bool SceneCamera::install(CameraSource& source) {
    source_ = &source;
    return load_gl(GetProgramiv, "glGetProgramiv") && load_gl(GetActiveUniform, "glGetActiveUniform") && load_gl(GetUniformLocation, "glGetUniformLocation");
}

SceneCamera::Kind SceneCamera::kind_of(const std::string& name) {
    if (name == "mat_view_proj" || name == "mat_view_proj_prev" || name == "mat_view_proj_next" || name == "mat_view_proj_frag") return VIEW_PROJ;
    if (name == "mat_view_proj_inverse") return VIEW_PROJ_INVERSE;
    if (name == "mat_view") return VIEW;
    if (name == "mat_world") return WORLD;
    if (name == "bone_clip_index") return CLIPPED_BONE;
    if (name == "mat_proj") return PROJ;
    if (name == "mat_proj_inverse") return PROJ_INVERSE;
    if (name == "mat_proj_to_pixel") return PROJ_TO_PIXEL;
    if (name == "camera_position" || name == "camera_position_world" || name == "camera_pos") return CAMERA_POSITION;
    if (name == "camera_direction") return CAMERA_DIRECTION;
    return OTHER;
}

SceneCamera::Program& SceneCamera::learn(GLuint id) {
    auto [entry, added] = programs_.try_emplace(id);
    if (added && id) {
        GLint count = 0;
        GetProgramiv(id, 0x8B86 /* ACTIVE_UNIFORMS */, &count);
        // Reconnus a leurs reglages : les programmes « opaque » (matiere eclairee qui bouge) et « verre » du jeu ; ni les poissons, ni les algues.
        bool lit = false, moves = false, tinted = false, mirrors = false, sways = false;
        for (GLint i = 0; i < count; ++i) {
            char name[128]{};
            GLint size = 0;
            GLenum type = 0;
            GetActiveUniform(id, i, sizeof(name), nullptr, &size, &type, name);
            const auto is = [&](const char* wanted) { return !std::strcmp(name, wanted); };
            lit |= is("light_factor");
            moves |= is("mat_world_prev");
            tinted |= is("override_color");
            mirrors |= is("sky_color_up");
            sways |= is("time_phase") || is("animation_tick") || is("texture_falloff") || is("texture_wave_height_scale");
            if (kind_of(name) == CLIPPED_BONE) entry->second.animated = true;
            if (const bool now = is("bone_matrices[0]"); now || is("bone_matrices_prev[0]") || is("blend_factor")) {
                auto& skin = entry->second.skin;
                if (!skin) skin = std::make_unique<Skin>();
                (now ? skin->now : is("blend_factor") ? skin->share : skin->before) = GetUniformLocation(id, name);
            }
            if (const Kind kind = kind_of(name)) entry->second.uniforms[GetUniformLocation(id, name)] = {kind, !std::strcmp(name, "mat_view_proj")};
        }
        if (entry->second.skin && entry->second.skin->now < 0) entry->second.skin.reset();  // blend_factor seul : autre chose
        entry->second.opaque = lit && moves && !sways;
        entry->second.glass = tinted && mirrors && !sways;
        entry->second.matter = entry->second.opaque || entry->second.glass;
    }
    return entry->second;
}

const SceneCamera::Role* SceneCamera::role(GLint location) const {
    if (!program_ || location < 0) return nullptr;
    const auto found = program_->uniforms.find(location);
    return found == program_->uniforms.end() ? nullptr : &found->second;
}

void SceneCamera::read_integer(GLint location, GLint value) {
    const Role* known = role(location);
    if (known && known->kind == CLIPPED_BONE) program_->headless = value >= 0;
}

const float* SceneCamera::world(GLint& location) const {
    if (!seen_ || !program_ || program_->shared || program_->animated || program_->world_at < 0) return nullptr;
    location = program_->world_at;
    return program_->world;
}

void SceneCamera::read_world(GLint location, const float* world) {
    if (!program_) return;
    program_->world_at = location;
    std::memcpy(program_->world, world, sizeof(program_->world));
    if (program_->animated || program_->skin) std::memcpy(program_->place, world + 12, sizeof(program_->place));
}

void SceneCamera::read_bones(GLint location, GLsizei count, const float* m) {
    if (!program_ || !program_->skin || count < avatar::BONES) return;
    Skin& skin = *program_->skin;
    const int which = location == skin.now ? 0 : location == skin.before ? 1 : -1;
    if (which < 0) return;
    std::memcpy(skin.bones[which], m, sizeof(skin.bones[which]));
    skin.known[which] = true;
}

bool SceneCamera::own_body() {
    if (!seen_ || !program_ || !program_->animated || program_->shared) return false;
    if (program_->headless) { std::memcpy(body_place_, program_->place, sizeof(body_place_)); return true; }
    return at_body();
}
bool SceneCamera::own_shadow() const { return program_ && program_->skin && !program_->animated && at_body(); }
// Le joueur avance de moins de 30 cm par image ; un autre personnage ne se tient pas a sa place.
bool SceneCamera::at_body() const {
    const float* place = program_->place;
    return std::abs(place[0] - body_place_[0]) < 0.3f && std::abs(place[1] - body_place_[1]) < 0.3f && std::abs(place[2] - body_place_[2]) < 0.3f;
}

void SceneCamera::begin(const stereo::View views[2], double aspect, double apart) {
    views_[0] = views[0];
    views_[1] = views[1];
    aspect_ = aspect;
    apart_ = apart;
    if (seen_) last_standing_ = standing_;
    else last_standing_.lead = {};
    seen_ = false;
    interface_ = nullptr;
    notices_ = counted_;
    crowd_ = crowding_;
    counted_ = crowding_ = 0;
}

void SceneCamera::found(const GameCamera& camera, const float* m) {
    if (seen_) return;
    seen_ = true;
    camera_ = camera;
    view_projection_ = Mat4::from(m);
    // La camera recue a peut-etre ete tournee comme la tete : retrouver celle du joueur.
    GameCamera base = camera;
    Mat4 to_base;
    if (source_->original(camera, base)) {
        to_base = base.view * cam::rigid_inverse(camera.view);
        to_base.at(0, 3) = to_base.at(1, 3) = to_base.at(2, 3) = 0;
    }
    level_ = source_->level_for(base);
    standing_ = source_->standing(camera);
    steady_ = source_->steady_view();
    if (apart_ > 0) {
        // A travers la vitre : au milieu des deux yeux, l'image est exactement celle du jeu, donc ce que la main vise est ce qu'il choisit.
        // La vitre fait SCREEN_WIDTH de large ; elle est la ou le champ du jeu la remplit.
        const double half = stereo::GLASS / 2, away = half * camera.fx, high = away / camera.fy;
        for (int i = 0; i < 2; ++i) {
            const double x = (i ? 0.5 : -0.5) * apart_;
            views_[i] = {{(-half - x) / away, (half - x) / away, -high / away, high / away}, cam::pose(0, 0, 0, 1, {x, 0, 0})};
            eyes_[i].set(views_[i].fov, views_[i].pose, {});
        }
        return;
    }
    for (int i = 0; i < 2; ++i) eyes_[i].set(views_[i].fov, views_[i].pose, level_, to_base);
}

SceneCamera::Action SceneCamera::classify(Kind kind, bool main, const float* m, bool to_window) {
    if (kind == WORLD) return KEEP;
    if (kind == VIEW_PROJ) {
        GameCamera camera;
        if (is_camera(m, camera)) {
            if (main) { found(camera, m); program_->shared = false; }
            return seen_ ? SCENE : KEEP;
        }
        const bool flat = m[1] == 0 && m[2] == 0 && m[3] == 0 && m[4] == 0 && m[6] == 0 && m[7] == 0 && m[8] == 0 && m[9] == 0 && m[15] == 1;
        if (main) program_->shared = !flat;
        const bool full_screen = m[0] == 1 && m[5] == 1 && m[12] == 0 && m[13] == 0;
        return flat && !full_screen && seen_ && to_window ? (apart_ > 0 ? GLASS : INTERFACE) : KEEP;
    }
    if (!seen_) return KEEP;
    switch (kind) {
    case VIEW_PROJ_INVERSE: {  // est-ce bien l'inverse de la camera principale ?
        const Mat4 product = view_projection_ * Mat4::from(m);
        for (int i = 0; i < 16; ++i) if (std::abs(product.m[i] - (i % 5 == 0)) > 0.1) return KEEP;
        return SCENE;
    }
    case VIEW:
        for (int l = 0; l < 3; ++l) for (int c = 0; c < 3; ++c)
            if (std::abs(m[c * 4 + l] - camera_.view.at(l, c)) > 0.01) return KEEP;
        return SCENE;
    case PROJ: return m[11] == -1 && m[0] && camera_aspect(m[5] / m[0]) ? SCENE : KEEP;
    case PROJ_INVERSE: return m[5] && camera_aspect(m[0] / m[5]) ? SCENE : KEEP;
    case PROJ_TO_PIXEL: return m[11] == -1 ? SCENE : KEEP;
    default: return KEEP;
    }
}

SceneCamera::Matrix SceneCamera::read(GLint location, const Role& role, const float* m, bool to_window) {
    Matrix matrix{location, role.kind, classify(role.kind, role.main, m, to_window), {}};
    std::memcpy(matrix.m, m, sizeof(matrix.m));
    if (role.main) {
        interface_ = matrix.action == INTERFACE || matrix.action == GLASS ? program_ : nullptr;
        interface_matrix_ = matrix;
    }
    return matrix;
}

std::optional<SceneCamera::Matrix> SceneCamera::place_interface(const float* world) {
    if (!program_ || interface_ != program_) return {};
    const auto size = [&](int c) { return std::sqrt(world[c] * world[c] + world[c + 1] * world[c + 1] + world[c + 2] * world[c + 2]); };
    if (interface_matrix_.action == GLASS) {
        const float x = interface_matrix_.m[0] * world[12] + interface_matrix_.m[12], y = interface_matrix_.m[5] * world[13] + interface_matrix_.m[13];
        if (std::abs(x) < 0.88f && std::abs(y) < 0.80f && std::abs(x - spot.x) < 0.15f && std::abs(y - spot.y) < 0.25f) ++crowding_;  // les barres des bords n'en sont pas
        if (watched && watched->size() < 4000) watched->push_back({x, y, interface_matrix_.m[0] * size(0), interface_matrix_.m[5] * size(4)});
        return {};
    }
    if (screen.on) {  // le voile sombre que le jeu tend derriere ses menus deborderait de la tablette : son ecran est deja noir
        const Action wanted = std::abs(interface_matrix_.m[0]) * size(0) > 1.9f && std::abs(interface_matrix_.m[5]) * size(4) > 1.9f ? HIDDEN : INTERFACE;
        if (wanted == interface_matrix_.action) return {};
        interface_matrix_.action = wanted;
        return interface_matrix_;
    }
    if (!steady_) return {};
    if (watched && watched->size() < 4000) watched->push_back({interface_matrix_.m[0] * world[12] + interface_matrix_.m[12], interface_matrix_.m[5] * world[13] + interface_matrix_.m[13], interface_matrix_.m[0] * size(0), interface_matrix_.m[5] * size(4)});
    // Le jeu range son interface depuis les bords, a une taille qui suit la hauteur de l'image : compter en hauteurs, pas en largeurs. Ces
    // limites ont ete relevees dans une fenetre de 1920 sur 991.
    const float wide = float(aspect_), narrow = wide / float(MEASURED);
    const bool central = std::abs(world[12]) * narrow < 0.35f && std::abs(world[13]) < 0.35f && size(0) * narrow < 0.7f && size(4) < 0.35f;
    Action wanted = central ? INTERFACE_AIM : INTERFACE;
    if (wrist.on) {
        const float x = interface_matrix_.m[0] * world[12] + interface_matrix_.m[12], y = interface_matrix_.m[5] * world[13] + interface_matrix_.m[13];
        const float left = (1 + x) * narrow, right = (1 - x) * narrow, aside = std::abs(x) * narrow;  // du bord gauche, du bord droit, du milieu
        if (right < 0.48f && (y > 0.60f || y < -0.85f)) { wanted = !wrist.read ? HIDDEN : y > 0 ? WRIST_TOP : WRIST_LOW; ++counted_; }
        else if (left < 0.45f && y < -0.42f) wanted = HIDDEN;                                              // l'aide clavier d'un poste
        else if (aside < 0.45f && y < -0.86f) wanted = HIDDEN;                                    // la barre d'outils
        else if (left < 0.7f && y < -0.97f) wanted = HIDDEN;                                              // la version du jeu
        else if (!wrist.tags && aside < 0.25f && y < 0.02f) wanted = HIDDEN;                     // « [f] Barre », le viseur, et le mode d'emploi de l'outil tenu
    }
    if (wanted == interface_matrix_.action) return {};
    interface_matrix_.action = wanted;
    return interface_matrix_;
}

bool SceneCamera::transform(int eye_index, const Matrix& matrix, float* out) const {
    const cam::Eye& eye = eyes_[eye_index];
    const float* m = matrix.m;
    if (matrix.action == KEEP || matrix.action == GLASS) return false;
    const bool placed = screen.on && (matrix.action == INTERFACE || matrix.action == INTERFACE_AIM);
    if (matrix.action == HIDDEN || (placed && screen.hidden)) {  // derriere l'ecran
        Mat4 none;
        for (double& v : none.m) v = 0;
        none.at(2, 3) = 2;
        none.at(3, 3) = 1;
        none.to(out);
        return true;
    }
    if (placed || matrix.action == WRIST_TOP || matrix.action == WRIST_LOW) {
        const Band& band = matrix.action == WRIST_TOP ? TOP : LOW;
        Mat4 scale;
        const double narrow = aspect_ / MEASURED, band_scale = band.scale * narrow, band_x = 1 - (1 - band.x) / narrow;  // la bande suit le bord droit
        scale.at(0, 0) = placed ? screen.half : band_scale;
        scale.at(1, 1) = scale.at(0, 0) / aspect_;
        scale.at(2, 2) = 0;
        if (!placed) scale.at(0, 3) = -band_scale * band_x;
        if (!placed) scale.at(1, 3) = band.at - band_scale / aspect_ * band.y;
        const Mat4 flat = Mat4::from(m);
        Mat4 r = cam::projection(eye.fov, cam::Depth{}) * cam::rigid_inverse(views_[eye_index].pose) * (placed ? screen.place : wrist.place) * scale * flat;
        for (int c = 0; c < 4; ++c) r.at(2, c) = 0.03 * flat.at(2, c);  // l'ordre d'empilement du jeu
        r.to(out);
        return true;
    }
    if (matrix.action == INTERFACE || matrix.action == INTERFACE_AIM) {
        cam::Eye fixed = eye;  // panneau droit devant le joueur, sans suivre la main
        if (matrix.action == INTERFACE && steady_) fixed.from_base = cam::rigid_inverse(views_[eye_index].pose);
        fixed.panel(Mat4::from(m), PANEL_WIDTH * aspect_ / MEASURED, PANEL_WIDTH / MEASURED, PANEL_DISTANCE).to(out);
        return true;
    }
    switch (matrix.kind) {
    case VIEW_PROJ: {
        GameCamera camera;
        if (!is_camera(m, camera)) return false;
        camera.depth = {};  // valeurs exactes du jeu, plus stables que celles recalculees
        eye.view_projection(camera).to(out);
        return true;
    }
    case VIEW_PROJ_INVERSE: { GameCamera camera = camera_; camera.depth = {}; eye.view_projection_inverse(camera).to(out); return true; }
    case VIEW: eye.view(camera_).to(out); return true;
    case PROJ: cam::projection(eye.fov, {m[10], m[14]}).to(out); return true;
    case PROJ_INVERSE: cam::projection_inverse(eye.fov, {}).to(out); return true;
    case PROJ_TO_PIXEL: {
        Mat4 pixel;  // coordonnees de l'image -> pixels, comme le jeu
        pixel.at(0, 0) = pixel.at(0, 3) = -m[8];
        pixel.at(1, 1) = pixel.at(1, 3) = -m[9];
        (pixel * cam::projection(eye.fov, {m[10], m[14]})).to(out);
        return true;
    }
    default: return false;
    }
}

SceneCamera::Kind SceneCamera::read_vector(GLint location, const float* v) const {
    const Role* known = seen_ ? role(location) : nullptr;
    if (known && known->kind == CAMERA_POSITION) {
        const cam::Vec3 p = camera_.position();
        const double tolerance = 0.02 + 1e-5 * cam::length(p);
        if (std::abs(p.x - v[0]) < tolerance && std::abs(p.y - v[1]) < tolerance && std::abs(p.z - v[2]) < tolerance) return CAMERA_POSITION;
    }
    if (known && known->kind == CAMERA_DIRECTION && cam::dot(camera_.forward(), {v[0], v[1], v[2]}) > 0.9999) return CAMERA_DIRECTION;
    return OTHER;
}

cam::Vec3 SceneCamera::transform_vector(int eye, Kind kind, const float* v) const {
    if (kind == CAMERA_POSITION) return eyes_[eye].position(camera_);
    if (kind == CAMERA_DIRECTION) return eyes_[eye].forward(camera_);
    return {v[0], v[1], v[2]};
}

bool SceneCamera::panel_hit(cam::Vec3 origin, cam::Vec3 direction, double& x, double& y, double& distance) const {
    if (!panel_shown_) return false;
    const Mat4 back = cam::rigid_inverse(level_);
    const auto rotate = [&](cam::Vec3 v) {
        return cam::Vec3{back.at(0, 0) * v.x + back.at(0, 1) * v.y + back.at(0, 2) * v.z, back.at(1, 0) * v.x + back.at(1, 1) * v.y + back.at(1, 2) * v.z,
                         back.at(2, 0) * v.x + back.at(2, 1) * v.y + back.at(2, 2) * v.z};
    };
    const cam::Vec3 o = rotate(origin), d = rotate(direction);
    if (d.z > -0.05) return false;
    distance = (-PANEL_DISTANCE - o.z) / d.z;
    x = (o.x + d.x * distance) / (PANEL_WIDTH * aspect_ / MEASURED * PANEL_DISTANCE);
    y = (o.y + d.y * distance) / (PANEL_WIDTH / MEASURED * PANEL_DISTANCE);
    return distance > 0 && std::abs(x) <= 1 && std::abs(y) <= 1;
}
