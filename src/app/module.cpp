// Module charge dans le jeu : relie son affichage au casque. Le nom de la copie choisit le role :
// swvr_hook.dll = VR, swvr_simule.dll = VR sans casque (images enregistrees).
#include "quiet.hpp"
#include "vr_mode.hpp"
#include <share.h>
#include <windows.h>
#include <GL/gl.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>

namespace {
using SwapFn = BOOL(WINAPI*)(HDC);
SwapFn real_swap = nullptr;
wchar_t log_path[MAX_PATH]{};
ULONGLONG window_start = 0;
unsigned frames = 0;
bool described = false;

void write_log(const char* line) {
    FILE* file = nullptr;
    // Partage total : un lecteur du journal ne doit pas faire perdre de lignes.
    file = _wfsopen(log_path, L"a", _SH_DENYNO);
    if (!file) return;
    std::fprintf(file, "%s\n", line);
    std::fclose(file);
}

BOOL WINAPI counting_swap(HDC dc) {
    char line[256];
    if (!described) {  // le contexte OpenGL du jeu est actif sur ce thread
        const auto text = [](GLenum name) {
            const auto* value = glGetString(name);
            return value ? reinterpret_cast<const char*>(value) : "?";
        };
        std::snprintf(line, sizeof(line), "OpenGL %s | %s", text(GL_VERSION), text(GL_RENDERER));
        write_log(line);
        described = true;
        if (!wcsstr(log_path, L"swvr_simule.")) quiet::restore_sound(std::wstring(log_path, wcsrchr(log_path, L'\\') + 1) + L"son-coupe.txt");
        window_start = GetTickCount64();
    }
    ++frames;
    const ULONGLONG now = GetTickCount64();
    if (now - window_start >= 2000) {
        RECT area{};
        GetClientRect(WindowFromDC(dc), &area);
        GLint view[4]{};
        glGetIntegerv(GL_VIEWPORT, view);
        std::snprintf(line, sizeof(line), "images/s %.1f | fenetre %ldx%ld | viewport %dx%d",
                      frames * 1000.0 / double(now - window_start), area.right, area.bottom, view[2], view[3]);
        write_log(line);
        frames = 0;
        window_start = now;
    }
    vr_mode::before_swap(dc, write_log);
    const BOOL result = real_swap(dc);
    vr_mode::after_swap(dc, write_log);
    quiet::wait_turn();
    return result;
}

// Remplace SwapBuffers dans la table d'imports de l'executable (en memoire seulement).
bool hook_import() {
    auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (auto* dll = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress); dll->Name; ++dll) {
        if (_stricmp(reinterpret_cast<const char*>(base + dll->Name), "GDI32.dll") || !dll->OriginalFirstThunk) continue;
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + dll->OriginalFirstThunk);
        auto* addresses = reinterpret_cast<IMAGE_THUNK_DATA*>(base + dll->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++addresses) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            auto* symbol = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            if (std::strcmp(symbol->Name, "SwapBuffers")) continue;
            DWORD protection = 0;
            if (!VirtualProtect(&addresses->u1.Function, sizeof(void*), PAGE_READWRITE, &protection)) return false;
            real_swap = reinterpret_cast<SwapFn>(addresses->u1.Function);
            InterlockedExchangePointer(reinterpret_cast<void**>(&addresses->u1.Function),
                                       reinterpret_cast<void*>(&counting_swap));
            VirtualProtect(&addresses->u1.Function, sizeof(void*), protection, &protection);
            return true;
        }
    }
    return false;
}

// Version affichee par le menu du jeu, « v1.15.33 », telle qu'elle est ecrite dans son programme. Les joueurs la donnent avec le journal
// quand une mise a jour du jeu rend le mod incompatible.
std::string game_version() {
    const auto* base = reinterpret_cast<const char*>(GetModuleHandleW(nullptr));
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    for (int s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++section) {
        if (std::memcmp(section->Name, ".rdata", 6)) continue;
        const char* const from = base + section->VirtualAddress;
        for (size_t i = 1; i + 16 < section->Misc.VirtualSize; ++i) {
            if (from[i] != 'v' || from[i - 1] || from[i + 1] < '0' || from[i + 1] > '9') continue;
            int dots = 0;
            size_t n = 1;
            while (n < 15 && ((from[i + n] >= '0' && from[i + n] <= '9') || from[i + n] == '.')) dots += from[i + n++] == '.';
            if (dots == 2 && !from[i + n] && from[i + n - 1] != '.') return {from + i, n};
        }
    }
    return "inconnue";
}
}  // namespace

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(module);
    GetModuleFileNameW(module, log_path, MAX_PATH);
    if (auto* dot = wcsrchr(log_path, L'.')) wcscpy_s(dot, 5, L".log");
    if (wcsstr(log_path, L"swvr_simule.")) vr_mode::simulate(std::wstring(log_path, wcsrchr(log_path, L'\\') + 1) + L"vue");
    // Le module reste charge : le jeu appelle notre fonction jusqu'a sa fermeture.
    HMODULE pinned = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                       reinterpret_cast<LPCWSTR>(&counting_swap), &pinned);
    write_log(("StormworkVR " SWVR_VERSION ", Stormworks " + game_version()).c_str());
    write_log(hook_import() ? "module charge, SwapBuffers intercepte" : "module charge, SwapBuffers introuvable");
    return TRUE;
}
