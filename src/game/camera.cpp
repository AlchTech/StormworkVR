#include "game/camera.hpp"
#include "game/body.hpp"
#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
using cam::Mat4;
using Update = void(__fastcall*)(BYTE* camera, float aspect);
Update original_update = nullptr;
// Objet camera du jeu : matrice double camera -> monde (droite, haut, avant, position) en +8.
constexpr int WORLD = 8;
// Proportions donnees au jeu : valeur singuliere, pour reconnaitre sa camera a coup sur.
constexpr double ASPECT = 1.0371;
constexpr float WORLD_NEAR = 0.025f;
constexpr double EVERYTHING = 5;  // tangente du demi-champ laisse au jeu pour ce tri : 78 degres de part et d'autre
int near_offset = 0, fov_offset = 0;

SRWLOCK lock = SRWLOCK_INIT;
bool active = false;
Mat4 head;
double head_tangent = 1.6, window_aspect = 1;
float usual_fov = 1.2217f;     // champ voulu par le jeu
struct Change { cam::GameCamera rendered, base; CameraSource::Standing standing; double yaw = 0; cam::Vec3 up{0, 1, 0}; };
Change history[32];
unsigned history_next = 0;
ULONGLONG tilted_until = 0, steep_until = 0;
bool upright = false, anchored = false, in_menu = false;
bool tips = false;             // la vue ne sait plus suivre : trop penchee
double anchor_yaw = 0;
cam::Vec3 anchor_up{0, 1, 0};  // penche avec le vehicule, assis
bool leans = true;
Lean lean;
cam::Vec3 ahead(double yaw) { return {std::sin(yaw), 0, std::cos(yaw)}; }
ViewLead view_lead;
cam::GameCamera latest;
cam::Vec3 latest_sway;  // yeux du personnage moins point de vue du joueur, dans le monde
ULONGLONG latest_at = 0;

float& number(BYTE* camera, int offset) { return *reinterpret_cast<float*>(camera + offset); }

// Vue OpenGL (-z devant) a partir de la matrice du jeu (+z devant).
cam::GameCamera read(const double* world) {
    cam::GameCamera c;
    Mat4 place;
    for (int column = 0; column < 4; ++column)
        for (int row = 0; row < 3; ++row) place.at(row, column) = world[column * 4 + row] * (column == 2 ? -1 : 1);
    c.view = cam::rigid_inverse(place);
    const cam::Vec3 right{place.at(0, 0), place.at(1, 0), place.at(2, 0)}, up{place.at(0, 1), place.at(1, 1), place.at(2, 1)}, back{place.at(0, 2), place.at(1, 2), place.at(2, 2)};
    c.hand = cam::dot(cam::cross(right, up), back) < 0 ? -1 : 1;
    return c;
}

Mat4 level_unlocked(const cam::GameCamera& base) {
    if (upright) return {};
    if (tips) steep_until = GetTickCount64() + 2000;
    if (anchored) return cam::leveling(base, ahead(anchor_yaw), anchor_up);
    // A pied, la camera ne penche jamais : garder l'horizon a plat, la tete fait le reste.
    // Dans un vehicule elle penche avec lui : la suivre, sinon le cockpit bougerait autour de nous.
    const ULONGLONG now = GetTickCount64();
    if (std::abs(base.view.at(0, 1)) > 0.003) tilted_until = now + 2000;
    return now < tilted_until ? Mat4{} : cam::leveling(base);
}

// Diagnostic : cameras distinctes calculees par le jeu, notees au journal a leur premiere apparition.
struct Seen { const void* caller; float close, far_away, fov, aspect; DWORD thread; };
std::vector<Seen> seen;
size_t seen_told = 0;
void remember(const void* caller, BYTE* camera, float aspect) {
    const Seen now{caller, number(camera, near_offset), number(camera, near_offset + 4), number(camera, fov_offset), aspect, GetCurrentThreadId()};
    for (const Seen& s : seen) if (s.caller == now.caller && s.close == now.close && s.aspect == now.aspect) return;
    if (seen.size() < 40) seen.push_back(now);
}

SteadyEyes steady_eyes;
FILE* sheet = nullptr;  // essais
Footfall footfall;
double seconds() {
    static const double tick = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1.0 / double(f.QuadPart); }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return double(now.QuadPart) * tick;
}

void __fastcall my_update(BYTE* camera, float aspect) {
    AcquireSRWLockExclusive(&lock);
    remember(_ReturnAddress(), camera, aspect);
    // Camera du monde, pour le rendu comme pour le tri des objets : plan proche 2,5 cm, proportions de la fenetre.
    const bool ours = active && std::abs(number(camera, near_offset) - WORLD_NEAR) < 1e-4f && std::abs(aspect / window_aspect - 1) < 0.01;
    if (!ours) {
        if (float& fov = number(camera, fov_offset); std::abs(number(camera, near_offset) - WORLD_NEAR) < 1e-4f && fov > 2.7f) fov = usual_fov;
        ReleaseSRWLockExclusive(&lock);
        original_update(camera, aspect);
        return;
    }
    double* world = reinterpret_cast<double*>(camera + WORLD);
    double saved[16];
    std::memcpy(saved, world, sizeof(saved));
    Change change;
    change.base = read(world);
    // Viser fait pivoter le personnage et balancer sa tete : garder notre point de vue immobile.
    cam::Vec3 sway;
    change.standing.at = change.standing.raw = change.base.position();
    change.standing.way = change.base.forward();
    change.standing.when = seconds();
    game_body::Body body;
    const bool known = game_body::read(change.standing.raw, body);
    change.standing.posture = body.posture;
    change.standing.body = known ? body.at : change.standing.raw;
    // Assis, la vue penche avec le siege. Une fois par image : a la premiere des quatre demandes.
    static double image = 0;
    if (known && change.standing.when - image > 0.004) anchor_up = lean.update(body.up, leans && body.posture == Posture::SEATED, change.standing.when);
    else if (!known) anchor_up = {0, 1, 0};
    image = change.standing.when;
    // Assis, la vue penche avec le siege et le suit partout, sauf presque couche. Sans cela, un helicoptere en virage changeait de vue toutes les deux
    // secondes (partie du 30/12). Debout, ou l'horizon garde droit, une camera du jeu qui penche de plus de 17 degres ne permet plus de viser.
    tips = known && leans && body.posture == Posture::SEATED ? body.up.y < 0.26 : std::abs(change.base.view.at(0, 1)) > 0.30;
    change.yaw = anchor_yaw;
    change.up = anchor_up;
    // Orientation de la tete, exprimee dans le repere de la camera du jeu.
    Mat4 turn = cam::rigid_inverse(level_unlocked(change.base)) * head;
    turn.at(0, 3) = turn.at(1, 3) = turn.at(2, 3) = 0;
    const Mat4 place = cam::rigid_inverse(change.base.view) * turn;
    for (int column = 0; column < 3; ++column)
        for (int row = 0; row < 3; ++row) world[column * 4 + row] = place.at(row, column) * (column == 2 ? -1 : 1);
    if (anchored) {
        bool drawn = true;
        if (known) {
            const SteadyEyes::Call call{change.standing.raw, change.standing.way, body.at, body.up, anchor_yaw, change.standing.when, body.speed, body.eyes};
            const SteadyEyes::View steady = steady_eyes.see(call);
            if (sheet) {
                const double row[18] = {call.now, call.camera.x, call.camera.y, call.camera.z, call.forward.x, call.forward.y, call.forward.z, call.body.x, call.body.y, call.body.z, call.up.x, call.up.y, call.up.z, call.yaw, call.speed.x, call.speed.y, call.speed.z, call.high};
                std::fwrite(row, sizeof(row), 1, sheet);
            }
            sway = {change.standing.raw.x - steady.at.x, change.standing.raw.y - steady.at.y, change.standing.raw.z - steady.at.z};
            drawn = steady.drawn;
        } else {  // sans la place du corps : la deviner d'apres la tete, a quelques centimetres pres
            const cam::Vec3 now = cam::eyes_from_neck(change.base.forward()), wanted = cam::eyes_from_neck(ahead(anchor_yaw));
            sway = {now.x - wanted.x, now.y - wanted.y, now.z - wanted.z};
            steady_eyes.forget();
        }
        // Repere de la tete au repos -> monde.
        const Mat4 rest = cam::leveling(change.base, ahead(anchor_yaw), anchor_up) * change.base.view;
        cam::Vec3& at = change.standing.at;
        at = {at.x - sway.x, at.y - sway.y, at.z - sway.z};
        cam::Vec3 l = view_lead.now(at, rest);
        const cam::Vec3 g = drawn ? footfall.shift(at, change.standing.when) : footfall.ahead();
        for (int row = 0; row < 3; ++row) (row == 0 ? l.x : row == 1 ? l.y : l.z) += rest.at(row, 0) * g.x + rest.at(row, 1) * g.y + rest.at(row, 2) * g.z;
        change.standing.lead = l;
        sway.x -= rest.at(0, 0) * l.x + rest.at(1, 0) * l.y + rest.at(2, 0) * l.z;
        sway.y -= rest.at(0, 1) * l.x + rest.at(1, 1) * l.y + rest.at(2, 1) * l.z;
        sway.z -= rest.at(0, 2) * l.x + rest.at(1, 2) * l.y + rest.at(2, 2) * l.z;
        world[12] -= sway.x; world[13] -= sway.y; world[14] -= sway.z;
    }
    change.rendered = read(world);
    history[history_next++ % 32] = change;
    latest = change.base;
    latest_sway = sway;
    latest_at = GetTickCount64();
    const double tangent = head_tangent;
    const bool menu = in_menu;
    if (const float fov = number(camera, fov_offset); fov < 2.7f) usual_fov = fov;  // celui du jeu, pas le notre
    ReleaseSRWLockExclusive(&lock);

    // Le jeu calcule vue, projection et volume visible, puis retrouve sa place et son regard. Pas son champ : il le relit pour choisir les petits objets a
    // dessiner, autour du regard du personnage, et le remet de lui-meme a chaque image. Rendu tel quel, les equipements manquaient au bord de la vue, et a
    // l'oppose d'une main que le personnage regarde.
    number(camera, fov_offset) = float(2 * std::atan(tangent));
    original_update(camera, float(ASPECT));
    number(camera, fov_offset) = menu ? usual_fov : float(2 * std::atan(EVERYTHING));  // a l'accueil, personne ne le remet : le decor y etait vu en 157 degres (essai du 30/12)
    std::memcpy(world, saved, sizeof(saved));
}

// movss xmmN, [reg + decalage] : lit le decalage si les octets correspondent.
bool load(const BYTE* code, const BYTE* shape, int& offset) {
    if (std::memcmp(code, shape, 5)) return false;
    std::memcpy(&offset, code + 5, 4);
    return offset > 0 && offset < 0x1000;
}
}  // namespace

bool game_camera::install(Log log) {
    if (original_update) return true;
    auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto* sections = IMAGE_FIRST_SECTION(nt);
    // Forme recherchee : lecture du champ de vision (r15), du plan proche (r15), puis -1 ecrit dans la projection (r13).
    const BYTE fov_shape[5] = {0xF3, 0x41, 0x0F, 0x10, 0x87}, near_shape[5] = {0xF3, 0x41, 0x0F, 0x10, 0xB7};
    const BYTE minus_one[8] = {0x41, 0xC7, 0x45, 0x2C, 0x00, 0x00, 0x80, 0xBF};
    // Debut attendu : 15 octets independants de leur adresse, donc deplacables.
    const BYTE start[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18, 0x48, 0x89, 0x78, 0x20};
    BYTE* found = nullptr;
    int matches = 0;
    for (int s = 0; s < nt->FileHeader.NumberOfSections; ++s) {
        if (!(sections[s].Characteristics & IMAGE_SCN_CNT_CODE)) continue;
        BYTE* code = base + sections[s].VirtualAddress;
        const size_t size = sections[s].Misc.VirtualSize;
        for (size_t i = 0x400; i + 8 < size; ++i) {
            if (code[i] != 0x41 || std::memcmp(code + i, minus_one, 8)) continue;
            int fov = 0, close = 0;
            for (size_t k = i - 160; k < i; ++k) {
                load(code + k, fov_shape, fov);
                load(code + k, near_shape, close);
            }
            if (!fov || !close) continue;
            DWORD64 image = 0;
            const auto* function = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(code + i), &image, nullptr);
            if (!function || std::memcmp(base + function->BeginAddress, start, 15)) continue;
            found = base + function->BeginAddress;
            fov_offset = fov;
            near_offset = close;
            ++matches;
        }
    }
    char line[160];
    if (matches != 1) {
        std::snprintf(line, sizeof(line), "camera du jeu non reconnue (%d) : des objets peuvent manquer sur les bords", matches);
        log(line);
        return false;
    }
    // Relais : les 15 premiers octets, puis saut vers la suite de la fonction.
    auto* relay = static_cast<BYTE*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!relay) return false;
    const auto jump = [](BYTE* at, const void* to) {
        const BYTE head_[6] = {0xFF, 0x25, 0, 0, 0, 0};
        std::memcpy(at, head_, 6);
        std::memcpy(at + 6, &to, 8);
    };
    std::memcpy(relay, found, 15);
    jump(relay + 15, found + 15);
    original_update = reinterpret_cast<Update>(relay);
    DWORD protection = 0;
    if (!VirtualProtect(found, 16, PAGE_EXECUTE_READWRITE, &protection)) { original_update = nullptr; return false; }
    // 16 octets alignes ecrits d'un coup : un autre thread ne peut pas lire un saut a moitie ecrit.
    BYTE patch[16];
    std::memcpy(patch, found, 16);
    jump(patch, reinterpret_cast<void*>(&my_update));
    patch[14] = 0x90;
    if (reinterpret_cast<uintptr_t>(found) % 16 == 0) {
        LONG64 expected[2];
        std::memcpy(expected, found, 16);
        LONG64 wanted[2];
        std::memcpy(wanted, patch, 16);
        _InterlockedCompareExchange128(reinterpret_cast<LONG64*>(found), wanted[1], wanted[0], expected);
    } else {
        std::memcpy(found, patch, 16);
    }
    VirtualProtect(found, 16, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), found, 16);
    std::snprintf(line, sizeof(line), "camera du jeu trouvee (+%llx, champ +%x, plan proche +%x)", static_cast<unsigned long long>(found - base), fov_offset, near_offset);
    log(line);
    return true;
}

void game_camera::walk(bool on, cam::Vec3 speed, cam::Vec3 ground, bool tied) {
    AcquireSRWLockExclusive(&lock);
    // Ces vitesses sont celles du jeu ; la vue, elle, avance a notre montre. L'oublier la faisait reculer de 0,6 m/s sur un bateau a 15 : le
    // corps etait pousse pendant une seconde apres chaque pas.
    footfall.want(on, cam::scale(speed, beat::FAST), cam::scale(ground, beat::FAST), tied);
    ReleaseSRWLockExclusive(&lock);
}

void game_camera::lend(cam::Vec3 world) {
    AcquireSRWLockExclusive(&lock);
    footfall.lend(world);
    ReleaseSRWLockExclusive(&lock);
}

void game_camera::record(const wchar_t* file) {
    AcquireSRWLockExclusive(&lock);
    if (sheet) std::fclose(sheet);
    sheet = file ? _wfsopen(file, L"wb", _SH_DENYWR) : nullptr;
    ReleaseSRWLockExclusive(&lock);
}

cam::Vec3 game_camera::walk_ahead() {
    AcquireSRWLockShared(&lock);
    const cam::Vec3 ahead = footfall.ahead();
    ReleaseSRWLockShared(&lock);
    return ahead;
}

void game_camera::set_head(const Mat4& new_head, double tangent, double aspect, bool menu, bool keep_view) {
    AcquireSRWLockExclusive(&lock);
    in_menu = menu;
    upright = menu && !keep_view;
    head = new_head;
    head_tangent = tangent;
    window_aspect = aspect;
    active = original_update != nullptr;
    ReleaseSRWLockExclusive(&lock);
}

void game_camera::describe(bool scene_shown, Log log) {
    AcquireSRWLockExclusive(&lock);
    const std::vector<Seen> fresh(seen.begin() + seen_told, seen.end());
    seen_told = seen.size();
    ReleaseSRWLockExclusive(&lock);
    // Une scene est affichee mais sa camera n'est pas reconnue : le dire, plutot que d'echouer en silence.
    static ULONGLONG since = 0;
    static bool told = false;
    cam::GameCamera ignored;
    if (!scene_shown || !original_update || player(ignored)) since = GetTickCount64(), told = false;
    else if (!told && GetTickCount64() - since > 10000 && seen_told) {
        told = true;
        log("ATTENTION : camera du monde introuvable. Tri des objets et visee par la main inactifs. Voir les lignes camera ci-dessus.");
    }
    for (const Seen& s : fresh) {
        char line[200];
        std::snprintf(line, sizeof(line), "camera : appel +%llx, proche %.4f, loin %.0f, champ %.3f, proportions %.4f, fil %lu",
                      static_cast<unsigned long long>(static_cast<const BYTE*>(s.caller) - reinterpret_cast<const BYTE*>(GetModuleHandleW(nullptr))), s.close, s.far_away, s.fov, s.aspect, s.thread);
        log(line);
    }
}

void game_camera::disable() {
    AcquireSRWLockExclusive(&lock);
    active = false;
    ReleaseSRWLockExclusive(&lock);
}

void game_camera::leave_alone() {
    AcquireSRWLockExclusive(&lock);
    active = false;
    in_menu = upright = true;
    ReleaseSRWLockExclusive(&lock);
}

bool game_camera::player(cam::GameCamera& base) {
    AcquireSRWLockShared(&lock);
    base = latest;
    // Vue penchee : donner ses angles par rapport a elle, comme si elle etait droite. La visee n'a rien a en savoir.
    if (anchored) base.view = base.view * cam::rigid_inverse(cam::facing(ahead(anchor_yaw), base.hand, anchor_up)) * cam::facing(ahead(anchor_yaw), base.hand);
    const bool fresh = GetTickCount64() - latest_at < 300;
    ReleaseSRWLockShared(&lock);
    return fresh;
}

cam::Vec3 game_camera::player_eyes() {
    AcquireSRWLockShared(&lock);
    const cam::Vec3 sway = latest_sway;
    ReleaseSRWLockShared(&lock);
    return to_rest(sway);
}

cam::Vec3 game_camera::from_rest(cam::Vec3 r, bool turning) {
    const cam::Vec3 x = to_rest({1, 0, 0}), y = to_rest({0, 1, 0}), z = to_rest({0, 0, 1});
    const double way = turning && cam::dot(cam::cross(x, y), z) < 0 ? -1 : 1;
    return {way * cam::dot(x, r), way * cam::dot(y, r), way * cam::dot(z, r)};
}

cam::Vec3 game_camera::to_rest(cam::Vec3 s) {
    AcquireSRWLockShared(&lock);
    Mat4 turn = latest.view;
    const Mat4 level = anchored ? cam::leveling(latest, ahead(anchor_yaw), anchor_up) : Mat4{};
    ReleaseSRWLockShared(&lock);
    turn = level * turn;
    return {turn.at(0, 0) * s.x + turn.at(0, 1) * s.y + turn.at(0, 2) * s.z, turn.at(1, 0) * s.x + turn.at(1, 1) * s.y + turn.at(1, 2) * s.z,
            turn.at(2, 0) * s.x + turn.at(2, 1) * s.y + turn.at(2, 2) * s.z};
}

bool game_camera::steep() {
    AcquireSRWLockShared(&lock);
    const bool now = GetTickCount64() < steep_until;
    ReleaseSRWLockShared(&lock);
    return now;
}

void game_camera::lean_with_seat(bool on) { leans = on; }

void game_camera::set_anchor(bool on, double yaw, const ViewLead& lead) {
    AcquireSRWLockExclusive(&lock);
    anchored = on;
    anchor_yaw = yaw;
    view_lead = lead;
    ReleaseSRWLockExclusive(&lock);
}

namespace {
struct Source final : CameraSource {
    double aspect() const override { return ASPECT; }
    // Image du jeu d'ou vient cette camera ; nul si elle n'est pas de nous. Verrou tenu.
    const Change* origin(const cam::GameCamera& rendered) {
        const Change* best = nullptr;
        double best_error = 2e-3;
        const cam::Vec3 p = rendered.position();
        for (const Change& change : history) {
            double turn = 0;
            for (int row = 0; row < 3; ++row)
                for (int column = 0; column < 3; ++column) turn = (std::max)(turn, std::abs(change.rendered.view.at(row, column) - rendered.view.at(row, column)));
            const cam::Vec3 q = change.rendered.position();
            const double away = cam::length({p.x - q.x, p.y - q.y, p.z - q.z});
            if (turn > 1e-3 || away > 0.05 + 1e-5 * cam::length(p)) continue;
            // Tete immobile, seule la position distingue deux images qui se suivent.
            if (const double error = turn + 0.01 * away; error < best_error) { best_error = error; best = &change; }
        }
        return best;
    }
    bool original(const cam::GameCamera& rendered, cam::GameCamera& base) override {
        AcquireSRWLockShared(&lock);
        const Change* found = origin(rendered);
        if (found) base = found->base;
        ReleaseSRWLockShared(&lock);
        return found != nullptr;
    }
    Standing standing(const cam::GameCamera& rendered) override {
        AcquireSRWLockShared(&lock);
        const Change* found = origin(rendered);
        const Standing standing = found ? found->standing : Standing{{}, rendered.position()};
        ReleaseSRWLockShared(&lock);
        return standing;
    }
    Mat4 level_for(const cam::GameCamera& base) override {
        AcquireSRWLockExclusive(&lock);
        // Celui de l'image d'ou vient cette camera : depuis, le bateau a penche et tourne.
        Mat4 level = level_unlocked(base);
        if (anchored && !upright) for (const Change& c : history) if (!std::memcmp(c.base.view.m, base.view.m, sizeof(base.view.m))) { level = cam::leveling(base, ahead(c.yaw), c.up); break; }
        ReleaseSRWLockExclusive(&lock);
        return level;
    }
    bool steady_view() override {
        AcquireSRWLockShared(&lock);
        const bool on = anchored && !in_menu;  // un menu se place la ou le personnage regarde
        ReleaseSRWLockShared(&lock);
        return on;
    }
} camera_source;
}  // namespace

CameraSource& game_camera::source() { return camera_source; }
