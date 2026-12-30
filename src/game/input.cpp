#include "game/input.hpp"
#include "game/game_keys.hpp"
#include "core/dose.hpp"
#include "core/pad_presence.hpp"
#include "hooks/gl_table.hpp"
#include <dbt.h>
#include <xinput.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
SRWLOCK lock = SRWLOCK_INIT;
XINPUT_GAMEPAD pad{};
DWORD packet = 0;
bool connected = false;
PadPresence presence;
bool clicking = false;
ULONGLONG menu_since = 0, start_until = 0, map_since = 0, map_until = 0, shut_from = 0, shut_until = 0;
enum Opened { NOTHING_OPEN, MAP_OPEN, PAUSE_OPEN } asked = NOTHING_OPEN;  // le dernier ecran que nous avons demande

DWORD(WINAPI* real_get_state)(DWORD, XINPUT_STATE*);
DWORD(WINAPI* real_get_capabilities)(DWORD, DWORD, XINPUT_CAPABILITIES*);

SHORT stronger(SHORT a, SHORT b) { return std::abs(int(a)) > std::abs(int(b)) ? a : b; }

DWORD WINAPI my_get_state(DWORD index, XINPUT_STATE* state) {
    const DWORD real = real_get_state(index, state);
    if (!connected || !state || index >= PadPresence::PLACES) return real;
    if (real != ERROR_SUCCESS) *state = {};
    presence.polled(index);
    AcquireSRWLockShared(&lock);
    // Une vraie manette branchee continue de fonctionner en meme temps.
    XINPUT_GAMEPAD& g = state->Gamepad;
    g.wButtons |= pad.wButtons;
    g.bLeftTrigger = max(g.bLeftTrigger, pad.bLeftTrigger);
    g.bRightTrigger = max(g.bRightTrigger, pad.bRightTrigger);
    g.sThumbLX = stronger(g.sThumbLX, pad.sThumbLX);
    g.sThumbLY = stronger(g.sThumbLY, pad.sThumbLY);
    g.sThumbRX = stronger(g.sThumbRX, pad.sThumbRX);
    g.sThumbRY = stronger(g.sThumbRY, pad.sThumbRY);
    state->dwPacketNumber += packet;
    ReleaseSRWLockShared(&lock);
    return ERROR_SUCCESS;
}

DWORD WINAPI my_get_capabilities(DWORD index, DWORD flags, XINPUT_CAPABILITIES* caps) {
    const DWORD real = real_get_capabilities(index, flags, caps);
    if (real == ERROR_SUCCESS || !connected || !caps || !presence.present(index, false)) return real;
    *caps = {};
    caps->Type = XINPUT_DEVTYPE_GAMEPAD;
    caps->SubType = XINPUT_DEVSUBTYPE_GAMEPAD;
    caps->Gamepad = {0xF3FF, 255, 255, -64, -64, -64, -64};
    return ERROR_SUCCESS;
}

SHORT axis(float v) {
    constexpr float dead = 0.12f;
    if (std::abs(v) < dead) return 0;
    const float scaled = (std::abs(v) - dead) / (1 - dead) * (v < 0 ? -1.0f : 1.0f);
    return SHORT(max(-1.0f, min(1.0f, scaled)) * 32767);
}

void set_pad(const XINPUT_GAMEPAD& next) {
    AcquireSRWLockExclusive(&lock);
    if (memcmp(&next, &pad, sizeof(pad))) { pad = next; ++packet; }
    ReleaseSRWLockExclusive(&lock);
}

struct Key { UINT scan; bool down = false; } keys[2] = {{0x10}, {0x12}};  // Q : main gauche, E : main droite
// Commandes du jeu : bouton de manette, et touche equivalente si le jeu n'ecoute pas la manette.
// Valeurs par defaut relevees dans l'executable (liste « action_... »).
struct Command { WORD button; Key key; };
Command jump{XINPUT_GAMEPAD_A, {0x39}}, crouch{XINPUT_GAMEPAD_LEFT_THUMB, {0x1D}}, sprint{XINPUT_GAMEPAD_LEFT_SHOULDER, {0x2A}}, seat{XINPUT_GAMEPAD_Y, {0x21}},
        map{XINPUT_GAMEPAD_BACK, {0x32}}, second_use{XINPUT_GAMEPAD_DPAD_UP, {0x13}}, pause_game{XINPUT_GAMEPAD_START, {0x01}}, back{XINPUT_GAMEPAD_B, {0x01}};
Command* const commands[] = {&jump, &crouch, &sprint, &seat, &map, &second_use, &pause_game, &back};
Key walk[4] = {{0x11}, {0x1F}, {0x1E}, {0x20}};  // avancer, reculer, gauche, droite
Key slowly{game_keys::WALK_SCAN};
Key pedals[2] = {{0x14B}, {0x14D}}, throttle[2] = {{0x148}, {0x150}}, trigger{0x39};  // sieges : fleches et espace
// Le joueur a pu changer ses touches dans le jeu. Une touche enfoncee garde la sienne jusqu'a ce qu'on la relache.
void follow_choices() {
    using namespace game_keys;
    struct Bound { Key& key; Action action; UINT usual; };
    static const Bound all[] = {{keys[0], HAND_LEFT, 0x10}, {keys[1], HAND_RIGHT, 0x12}, {walk[0], UP, 0x11}, {walk[1], DOWN, 0x1F}, {walk[2], LEFT, 0x1E}, {walk[3], RIGHT, 0x20},
                                {jump.key, JUMP, 0x39}, {crouch.key, CROUCH, 0x1D}, {sprint.key, SPRINT, 0x2A}, {seat.key, SEAT, 0x21}, {second_use.key, SECOND_USE, 0x13},
                                {pedals[0], PEDAL_LEFT, 0x14B}, {pedals[1], PEDAL_RIGHT, 0x14D}, {throttle[0], THROTTLE_UP, 0x148}, {throttle[1], THROTTLE_DOWN, 0x150}, {trigger, TRIGGER, 0x39}};
    for (const Bound& b : all) if (!b.key.down) b.key.scan = scan(b.action, b.usual);
}
HWND keys_window = nullptr;
void hold(Key& held, bool down) {
    if (held.down == down || !keys_window) return;
    held.down = down;
    game_input::key(keys_window, held.scan, down);
}

// L'etabli. Rang de chaque touche dans la table du jeu, a partir de « action_editor_camera_forward » ; annuler et refaire n'y sont pas : Ctrl+Z, Ctrl+Y.
struct Bench { UINT usual; int rank; Key key; } bench[Workshop::KEYS] = {{0x11, 0, {0x11}}, {0x1F, 1, {0x1F}}, {0x1E, 2, {0x1E}}, {0x20, 3, {0x20}}, {0x12, 4, {0x12}}, {0x10, 5, {0x10}}, {0x0D, 6, {0x0D}}, {0x0C, 7, {0x0C}},
                                                                       {0x24, 9, {0x24}}, {0x25, 10, {0x25}}, {0x26, 11, {0x26}}, {0x21, 8, {0x21}}, {0x2D, 16, {0x2D}}, {0x2C, -1, {0x2C}}, {0x15, -1, {0x15}}};
Key control{0x1D};
bool building = false, turning = false;  // l'etabli est ouvert ; la vue y tourne, bouton droit de la souris enfonce

// Ce que le jeu demande a Windows pour la souris. Notre curseur remplace le vrai tant que la VR s'en sert.
decltype(&GetCursorPos) real_get_cursor;
decltype(&SetCursorPos) real_set_cursor;
decltype(&ClipCursor) real_clip_cursor;
decltype(&GetActiveWindow) real_active_window;
decltype(&GetKeyState) real_key_state;
HWND game_window = nullptr;
bool alone = false;                    // essais : la vraie souris n'est jamais touchee
bool pad_in_test = false;
int captured = -1;                     // le jeu a-t-il enferme la souris ? -1 : inconnu
bool own_cursor = false;
POINT cursor_at{};
ULONGLONG cursor_used = 0;
bool awake = false;                    // VR en cours : le jeu doit se croire au premier plan
bool behind() { return awake && game_window && GetForegroundWindow() != game_window; }  // une autre fenetre est devant
bool ours() { return alone || behind() || (own_cursor && GetTickCount64() - cursor_used < 500); }
BOOL WINAPI my_get_cursor(POINT* p) {
    if (!ours() || !p) return real_get_cursor(p);
    *p = cursor_at;
    return TRUE;
}
BOOL WINAPI my_set_cursor(int x, int y) {
    if (!ours()) return real_set_cursor(x, y);
    cursor_at = {x, y};
    return TRUE;
}
BOOL WINAPI my_clip_cursor(const RECT* area) {
    captured = area != nullptr;
    return alone || behind() ? TRUE : real_clip_cursor(area);  // ne pas enfermer la souris d'un autre programme
}
HWND WINAPI my_active_window() { return (alone || awake) && game_window ? game_window : real_active_window(); }

// SteamVR, Steam Link ou une notification passent souvent devant. Le jeu relache alors la souris, ignore la manette et
// ne tourne plus la tete : les mains ne saisissent plus rien. En VR, il n'apprend pas qu'il n'est plus devant.
WNDPROC game_procedure = nullptr;
// Touches du vrai clavier que le jeu croit enfoncees. En perdant le premier plan, il les relachait toutes ; nous le lui cachons,
// et Alt+Tab lui laissait donc Alt enfonce : plus moyen de sauter (vecu par l'auteur le 24/12).
struct Pressed { WPARAM code = 0; LPARAM where = 0; } pressed[512];
size_t place_of(LPARAM where) { return size_t(where >> 16) & 0x1FF; }
bool held_by_us(UINT scan) {
    const auto is = [&](const Key& key) { return key.down && key.scan == scan; };
    return is(control) || std::any_of(std::begin(bench), std::end(bench), [&](const Bench& b) { return is(b.key); }) || std::any_of(std::begin(keys), std::end(keys), is) || std::any_of(std::begin(walk), std::end(walk), is) || is(slowly) || is(trigger) ||
           std::any_of(std::begin(pedals), std::end(pedals), is) || std::any_of(std::begin(throttle), std::end(throttle), is) ||
           std::any_of(std::begin(commands), std::end(commands), [&](const Command* c) { return is(c->key); });
}
// Le jeu relache de lui-meme une touche Maj que Windows ne dit pas enfoncee : la notre l'est aussi.
SHORT WINAPI my_key_state(int code) { return (code == VK_LSHIFT && held_by_us(0x2A)) || ((code == VK_CONTROL || code == VK_LCONTROL) && control.down) ? SHORT(-0x8000) : real_key_state(code); }
// all : tout relacher ; sinon, seulement ce que le vrai clavier ne tient plus.
void release_pressed(HWND window, bool all) {
    for (size_t i = 0; i < std::size(pressed); ++i) {
        const Pressed was = pressed[i];
        if (!was.code || held_by_us(UINT(i)) || (!all && (GetAsyncKeyState(int(was.code)) & 0x8000))) continue;
        const LPARAM up = was.where | LPARAM(0xC0000000);
        if (all) { pressed[i] = {}; CallWindowProcW(game_procedure, window, WM_KEYUP, was.code, up); }  // deja sur le fil de la fenetre
        else PostMessageW(window, WM_KEYUP, was.code, up);
    }
}
LRESULT CALLBACK my_procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) pressed[place_of(l)] = {w, l};
    if (message == WM_KEYUP || message == WM_SYSKEYUP) pressed[place_of(l)] = {};
    const bool leaving = message == WM_KILLFOCUS || (message == WM_ACTIVATE && LOWORD(w) == WA_INACTIVE) || (message == WM_ACTIVATEAPP && !w) || (message == WM_NCACTIVATE && !w);
    if (message == WM_GETMINMAXINFO) {  // Windows refuse sinon une fenetre plus haute que l'ecran
        const LRESULT result = CallWindowProcW(game_procedure, window, message, w, l);
        reinterpret_cast<MINMAXINFO*>(l)->ptMaxTrackSize = {16384, 16384};
        return result;
    }
    if (awake && leaving) { release_pressed(window, true); return message == WM_NCACTIVATE ? TRUE : 0; }
    return CallWindowProcW(game_procedure, window, message, w, l);
}

// Dit au jeu qu'un appareil vient d'arriver : il cherche alors ses manettes et trouve la notre.
unsigned announce() {
    static DEV_BROADCAST_DEVICEINTERFACE_W device{sizeof(device), DBT_DEVTYP_DEVICEINTERFACE};
    HWND helper = nullptr;
    unsigned windows = 0;
    while ((helper = FindWindowExW(nullptr, helper, nullptr, L"GLFW message window")) != nullptr) {
        DWORD owner = 0;
        GetWindowThreadProcessId(helper, &owner);
        if (owner != GetCurrentProcessId()) continue;
        SendNotifyMessageW(helper, WM_DEVICECHANGE, DBT_DEVICEARRIVAL, reinterpret_cast<LPARAM>(&device));
        ++windows;
    }
    return windows;
}

// Le jeu lit-il notre manette ? Sinon l'annoncer de nouveau, et passer par le clavier en attendant.
bool pad_is_read(ULONGLONG now, bool playing, Log log) {
    static ULONGLONG since = 0, announced = 0;
    static int told = -1;
    const bool read = presence.read(now);
    // Aussi dans un menu : sinon « fermer la carte » partait a une manette que personne n'ecoute.
    if (read || !since) since = now;
    if (!read && connected && now - announced > 3000) { announced = now; announce(); }
    const bool lost = now - since > 700;
    if (playing && (read || lost) && told != int(read)) {
        told = read;
        char line[160];
        std::snprintf(line, sizeof(line), "manette %s (lectures par place : %ld %ld %ld %ld)", read ? "lue par le jeu" : "ignoree par le jeu : commandes au clavier",
                      presence.polls(0), presence.polls(1), presence.polls(2), presence.polls(3));
        log(line);
    }
    return !lost;
}

void click(bool down) {
    if (down == clicking || !keys_window) return;
    clicking = down;
    game_input::button(keys_window, down);
}
}  // namespace

void game_input::isolate() { alone = true; }
void game_input::try_pad(bool on) { pad_in_test = on; }

static void listen(HWND window) {
    if (!game_procedure) game_procedure = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&my_procedure)));
}

static WINDOWPLACEMENT usual{};  // la place de la fenetre avant que nous la changions ; length nul : pas changee
bool game_input::fit(HWND window, int width, int height) {
    RECT now{}, inside{};
    GetWindowRect(window, &now);
    GetClientRect(window, &inside);
    if (inside.right == width && inside.bottom == height) return true;
    MONITORINFO screen{sizeof(screen)};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &screen);
    const DWORD style = DWORD(GetWindowLongPtrW(window, GWL_STYLE));
    if (!usual.length && !(style & WS_CAPTION) && EqualRect(&now, &screen.rcMonitor)) return false;
    listen(window);
    if (!usual.length) { usual.length = sizeof(usual); GetWindowPlacement(window, &usual); }
    if (IsZoomed(window) || IsIconic(window)) ShowWindow(window, SW_SHOWNOACTIVATE);
    RECT outer{0, 0, width, height};
    AdjustWindowRectEx(&outer, DWORD(GetWindowLongPtrW(window, GWL_STYLE)), FALSE, DWORD(GetWindowLongPtrW(window, GWL_EXSTYLE)));
    return SetWindowPos(window, nullptr, screen.rcWork.left, screen.rcWork.top, outer.right - outer.left, outer.bottom - outer.top, SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
}

void game_input::unfit(HWND window) {
    if (usual.length) SetWindowPlacement(window, &usual);
    usual = {};
}

void game_input::keep_awake(HWND window, bool on) {
    if (awake == on) return;
    game_window = window;
    if (on) listen(window);
    const bool hidden = GetForegroundWindow() != window;
    awake = on;
    // Deja derriere quand la VR demarre, ou encore derriere quand elle s'arrete : lui dire ce qu'il a manque.
    if (hidden && game_procedure) PostMessageW(window, on ? WM_SETFOCUS : WM_KILLFOCUS, 0, 0);
    if (hidden && !on && real_clip_cursor) real_clip_cursor(nullptr);
}

void game_input::point(HWND window, int x, int y) {
    POINT at{x, y};
    ClientToScreen(window, &at);
    cursor_at = at;
    own_cursor = true;
    cursor_used = GetTickCount64();
    game_window = window;
    PostMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
}

void game_input::button(HWND window, bool down) {
    POINT at = cursor_at;
    ScreenToClient(window, &at);
    PostMessageW(window, down ? WM_LBUTTONDOWN : WM_LBUTTONUP, down ? MK_LBUTTON : 0, MAKELPARAM(at.x, at.y));
}

void game_input::build(HWND window, const Workshop::Output* wanted) {
    static const Workshop::Output nothing;
    keys_window = window;
    building = wanted != nullptr;
    const Workshop::Output& out = wanted ? *wanted : nothing;
    const bool both = out.pick || out.held[Workshop::UNDO] || out.held[Workshop::REDO];
    if (both) hold(control, true);
    for (int i = 0; i < Workshop::KEYS; ++i) {
        Bench& b = bench[i];
        if (!b.key.down && b.rank >= 0) b.key.scan = game_keys::scan(game_keys::Action(game_keys::BENCH + b.rank), b.usual);
        hold(b.key, out.held[i]);
    }
    if (!both) hold(control, false);
    if (out.wheel) wheel(window, out.wheel);
    static double left_x = 0, left_y = 0;  // les fractions de point qui restent dues
    if (turning != out.dragging) {
        turning = out.dragging;
        left_x = left_y = 0;
        POINT at = cursor_at;
        ScreenToClient(window, &at);
        PostMessageW(window, turning ? WM_RBUTTONDOWN : WM_RBUTTONUP, turning ? MK_RBUTTON : 0, MAKELPARAM(at.x, at.y));
    }
    if (!turning) return;
    left_x += out.drag_x, left_y += out.drag_y;
    const int dx = int(left_x), dy = int(left_y);
    left_x -= dx, left_y -= dy;
    cursor_used = GetTickCount64();
    if (captured == 1 && (dx || dy)) look(window, dx, dy);  // bouton droit enfonce, le jeu enferme la souris comme en partie
}

static std::string trail;
std::string game_input::sent() { std::string all; all.swap(trail); return all; }
void game_input::key(HWND window, unsigned scan, bool down) {
    if (alone) { char one[16]; std::snprintf(one, sizeof(one), " %c%x", down ? '+' : '-', scan); trail += one; }
    const LPARAM where = 1 | (LPARAM(scan) << 16) | (down ? 0 : LPARAM(0xC0000000));
    PostMessageW(window, down ? WM_KEYDOWN : WM_KEYUP, MapVirtualKeyW(scan, MAPVK_VSC_TO_VK), where);
}

void game_input::type(HWND window, char letter) { PostMessageW(window, WM_CHAR, WPARAM(static_cast<unsigned char>(letter)), 1); }

void game_input::hold_key(HWND window, unsigned scan) {
    static unsigned held = 0;
    if (held == scan) return;
    if (held) key(window, held, false);
    if (scan) key(window, scan, true);
    held = scan;
}

void game_input::wheel(HWND window, int notches) { PostMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA * notches), MAKELPARAM(cursor_at.x, cursor_at.y)); }

void game_input::use_item(HWND window, int turn, bool use, bool drop) {
    static bool using_it = false;
    static Key drop_key{0x0E};  // Retour arriere : « Drop Equipment », trouvee par essais dans le jeu
    hold(drop_key, drop);
    if (turn) wheel(window, -turn);
    if (use != using_it) button(window, using_it = use);
}

void game_input::look(HWND window, int dx, int dy) {
    // Souris enfermee : le jeu la ramene au centre de sa fenetre et mesure l'ecart.
    RECT area{};
    GetClientRect(window, &area);
    // Il la compte en fractions de cette fenetre : un point y tourne le regard d'autant moins qu'elle est grande. Nos unites valent un point d'une fenetre
    // de 1920 sur 991, quelle que soit la vraie ; sans cela, l'image plus haute du casque rendait la premiere prise trop lente (30/12).
    static double owed_x = 0, owed_y = 0;
    owed_x += dx * area.right / 1920.0, owed_y += dy * area.bottom / 991.0;
    const int x = int(std::lround(owed_x)), y = int(std::lround(owed_y));
    owed_x -= x, owed_y -= y;
    PostMessageW(window, WM_MOUSEMOVE, 0, MAKELPARAM(area.right / 2 + x, area.bottom / 2 + y));
}

void game_input::install(Log log) {
    real_get_cursor = reinterpret_cast<decltype(real_get_cursor)>(gl_table::replace_import("USER32.dll", "GetCursorPos", reinterpret_cast<void*>(&my_get_cursor)));
    real_set_cursor = reinterpret_cast<decltype(real_set_cursor)>(gl_table::replace_import("USER32.dll", "SetCursorPos", reinterpret_cast<void*>(&my_set_cursor)));
    real_clip_cursor = reinterpret_cast<decltype(real_clip_cursor)>(gl_table::replace_import("USER32.dll", "ClipCursor", reinterpret_cast<void*>(&my_clip_cursor)));
    real_active_window = reinterpret_cast<decltype(real_active_window)>(gl_table::replace_import("USER32.dll", "GetActiveWindow", reinterpret_cast<void*>(&my_active_window)));
    real_key_state = reinterpret_cast<decltype(real_key_state)>(gl_table::replace_import("USER32.dll", "GetKeyState", reinterpret_cast<void*>(&my_key_state)));
    log(real_get_cursor && real_set_cursor && real_clip_cursor && real_active_window ? "souris virtuelle prete" : "souris virtuelle incomplete");
    HMODULE xinput = nullptr;
    for (const wchar_t* name : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll", L"xinput1_2.dll", L"xinput1_1.dll"})
        if (!xinput) xinput = GetModuleHandleW(name);
    if (!xinput) { log("manette : le jeu n'utilise pas XInput"); return; }
    real_get_state = reinterpret_cast<decltype(real_get_state)>(GetProcAddress(xinput, "XInputGetState"));
    real_get_capabilities = reinterpret_cast<decltype(real_get_capabilities)>(GetProcAddress(xinput, "XInputGetCapabilities"));
    if (!real_get_state || !real_get_capabilities) { log("manette : XInput incomplet"); return; }
    const unsigned a = gl_table::replace_pointer(reinterpret_cast<void*>(real_get_state), reinterpret_cast<void*>(&my_get_state));
    const unsigned b = gl_table::replace_pointer(reinterpret_cast<void*>(real_get_capabilities), reinterpret_cast<void*>(&my_get_capabilities));
    connected = a && b;
    const unsigned windows = announce();
    char line[128];
    std::snprintf(line, sizeof(line), "manette virtuelle : %u+%u pointeurs, %u annonce", a, b, windows);
    log(line);
}

bool game_input::menu_open(HWND window, Log log) {
    // En partie, le jeu enferme la souris dans sa fenetre ; dans un menu il la libere.
    RECT clip{}, area{};
    POINT corner{};
    GetClipCursor(&clip);
    GetClientRect(window, &area);
    ClientToScreen(window, &corner);
    const bool locked = captured >= 0 ? captured == 1 : std::abs(clip.left - corner.x) <= 2 && std::abs(clip.top - corner.y) <= 2 &&
                        std::abs((clip.right - clip.left) - area.right) <= 4 && std::abs((clip.bottom - clip.top) - area.bottom) <= 4;
    static int last = -1;
    if (last != int(locked) && !turning) {
        last = locked;
        CURSORINFO cursor{sizeof(cursor)};
        GetCursorInfo(&cursor);
        char line[160];
        std::snprintf(line, sizeof(line), "commandes : %s (zone souris %ldx%ld, curseur %s, lectures manette %ld)", locked ? "partie" : "menu",
                      clip.right - clip.left, clip.bottom - clip.top, cursor.hCursor ? "visible" : "cache", presence.polls(0) + presence.polls(1) + presence.polls(2) + presence.polls(3));
        log(line);
    }
    return !locked || turning;
}

void game_input::update(HWND window, const hand::Pair& state, bool menu, bool pointer_valid, double x, double y, const Aiming::Output& aim, Log log) {
    keys_window = window;
    game_window = window;
    hold(keys[0], !menu && aim.grab[0]);
    hold(keys[1], !menu && aim.grab[1]);
    const auto& left = state[0];
    const auto& right = state[1];
    const ULONGLONG now = GetTickCount64();
    static ULONGLONG checked = 0;
    if (game_procedure && !alone && now - checked > 250) { checked = now; release_pressed(window, false); }  // les touches de l'essai n'existent pas sur le vrai clavier
    if (static ULONGLONG chosen = 0; now - chosen > 500) { chosen = now; follow_choices(); }
    XINPUT_GAMEPAD next{};
    const bool by_pad = pad_is_read(now, !menu, log) && (!alone || pad_in_test);  // en essai, le jeu a l'arriere-plan ignore la manette
    const bool by_keys = aim.walking || aim.slow || aim.by_keys;  // la touche « marcher » n'a d'effet qu'avec les touches de direction
    const auto command = [&](Command& what, bool on) {
        if (on && by_pad) next.wButtons |= what.button;
        hold(what.key, on && !by_pad);
    };
    // Bouton menu : appui court = pause. L'appui long ouvre le panneau VR (vr_mode).
    if (left.menu) { if (!menu_since) menu_since = now; }
    else { if (menu_since && now - menu_since < LONG_PRESS) start_until = now + 100, asked = menu ? NOTHING_OPEN : PAUSE_OPEN; menu_since = 0; }

    // Y : la carte au relachement ; tenu, il ouvre lui aussi le panneau VR.
    if (left.high) { if (!map_since) map_since = now; }
    else { if (map_since && now - map_since < LONG_PRESS) map_until = now + 100, asked = menu ? NOTHING_OPEN : MAP_OPEN; map_since = 0; }

    const bool pointing = menu && pointer_valid;
    if (pointing && !turning) {
        RECT area{};
        GetClientRect(window, &area);
        point(window, int((x + 1) / 2 * area.right), int((1 - y) / 2 * area.bottom));
    }
    if (aim.look_x || aim.look_y) look(window, aim.look_x, aim.look_y);
    click(pointing && !turning && (clicking ? right.trigger > 0.3f : right.trigger > 0.6f));
    // Le bouton qui vient de fermer un menu n'agit pas aussi en partie : il doit d'abord etre relache.
    static bool was_menu = false, closing = false;
    closing = (closing || (was_menu && !menu)) && !menu && (left.low || right.low || right.high);
    was_menu = menu;
    const bool playing = !menu && !closing;
    // Deux commandes partagent la touche Echap : ne pas les melanger.
    command(pause_game, now < start_until);
    // « Fermer » ferme vraiment : dans une page d'un menu du jeu, une seule touche ne remonte que d'un cran.
    const bool shuts = menu && now < shut_until && now >= shut_from && (now - shut_from) % 400 < 100;
    if (!pause_game.key.down) command(back, (menu && (right.high || (left.low && !building))) || shuts);
    if (static bool was_open = false; was_open != menu) { if (was_open) asked = NOTHING_OPEN; was_open = menu; }
    command(jump, playing && right.low);
    command(crouch, playing && aim.crouch);
    command(seat, !menu && ((playing && left.low) || aim.seat_key));
    command(map, now < map_until && !building);
    command(sprint, !menu && left.stick_click);
    command(second_use, !menu && (right.stick_click || aim.second));
    if (!menu) {
        next.bLeftTrigger = BYTE(left.trigger * 255);
        next.bRightTrigger = BYTE(right.trigger * 255);
        next.sThumbLX = axis(by_keys ? 0 : aim.move_x);
        // Assis, pousser le stick d'une manette vaut la touche « reculer » : pour la bibliotheque du jeu (GLFW), le haut d'un stick est negatif, et un
        // siege recoit cette valeur telle quelle (partie du 30/12 : voiture et helicoptere partaient a l'envers).
        next.sThumbLY = axis(by_keys ? 0 : aim.in_seat ? -aim.move_y : aim.move_y);
        if (!aim.anchored) {  // sinon nous orientons deja la camera du jeu
            next.sThumbRX = axis(right.stick_x);
            next.sThumbRY = axis(right.stick_y);
        }
    }
    const bool walking = !menu && (!by_pad || by_keys);  // par la manette, de breves impulsions passent inapercues
    const float ways[4] = {aim.move_y, -aim.move_y, -aim.move_x, aim.move_x};
    for (int i = 0; i < 4; ++i) hold(walk[i], walking && ways[i] > (walk[i].down ? 0.30f : 0.38f));  // 0,38 : diagonales comprises
    hold(slowly, walking && aim.slow);
    const auto lean = [&](Key (&two)[2], float low, float high) { hold(two[0], !menu && low > (two[0].down ? 0.35f : 0.5f)); hold(two[1], !menu && high > (two[1].down ? 0.35f : 0.5f)); };
    static Dose doses[4];
    const auto dosed = [&](Key (&two)[2], int first, float low, float high) { const bool a = doses[first].give(menu ? 0 : low), b = doses[first + 1].give(menu ? 0 : high); hold(two[0], a); hold(two[1], b); };
    // Si le palonnier partage ses touches avec « prendre », chaque appui compte : pas de dosage.
    if (pedals_grab()) lean(pedals, -aim.pedals, aim.pedals); else dosed(pedals, 0, -aim.pedals, aim.pedals);
    dosed(throttle, 2, aim.throttle, -aim.throttle);
    if (aim.fire || trigger.down) hold(trigger, !menu && aim.fire);
    set_pad(next);
}

void game_input::ask_map() { map_until = GetTickCount64() + 100; asked = MAP_OPEN; }
void game_input::ask_pause() { start_until = GetTickCount64() + 100; asked = PAUSE_OPEN; }
void game_input::ask_shut() {
    const ULONGLONG now = GetTickCount64();
    const bool map_first = asked == MAP_OPEN;  // la carte a sa touche ; si elle reste ouverte, comme les autres
    if (map_first) map_until = now + 100;
    shut_from = now + (map_first ? 500 : 0);
    shut_until = shut_from + 2400;
}
bool game_input::ours() { return asked != NOTHING_OPEN; }

bool game_input::pedals_grab() { return pedals[0].scan == keys[0].scan || pedals[0].scan == keys[1].scan || pedals[1].scan == keys[0].scan || pedals[1].scan == keys[1].scan; }

std::string game_input::held() {
    static const char* const names[] = {"sauter", "accroupi", "courir", "siege", "carte", "second usage", "pause", "retour"};
    std::string all;
    const auto add = [&](const Key& key, const char* name) { if (key.down) all += (all.empty() ? "" : " ") + std::string(name); };
    for (size_t i = 0; i < std::size(commands); ++i) add(commands[i]->key, names[i]);
    add(pedals[0], "palonnier gauche"); add(pedals[1], "palonnier droit"); add(throttle[0], "gaz plus"); add(throttle[1], "gaz moins"); add(trigger, "gachette du poste");
    add(keys[0], "main gauche"); add(keys[1], "main droite"); add(slowly, "marcher");
    return all.empty() ? "aucune" : all;
}

void game_input::release() {
    set_pad({});
    click(false);
    if (building && keys_window) build(keys_window, nullptr);
    for (Key& key : keys) hold(key, false);
    for (Key& key : walk) hold(key, false);
    hold(slowly, false);
    for (Key* key : {&pedals[0], &pedals[1], &throttle[0], &throttle[1], &trigger}) hold(*key, false);
    for (Command* command : commands) hold(command->key, false);
}
