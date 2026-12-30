#include "loader.hpp"
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <filesystem>
#include <fstream>

std::wstring loader::folder() {
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    return std::filesystem::path(self).parent_path().wstring();
}

bool loader::english() {
    std::ifstream settings(std::filesystem::path(folder()) / L"swvr_reglages.txt");
    std::string key;
    for (int value = 0; settings >> key >> value;) if (key == "langue" && value) return value == 1;
    return PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_FRENCH;
}
static const wchar_t* tell(const wchar_t* french, const wchar_t* other) { static const bool english = loader::english(); return english ? other : french; }

static DWORD find_process(const wchar_t* name) {
    HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{sizeof(entry)};
    DWORD found = 0;
    for (BOOL more = Process32FirstW(list, &entry); more; more = Process32NextW(list, &entry))
        if (!_wcsicmp(entry.szExeFile, name)) { found = entry.th32ProcessID; break; }
    CloseHandle(list);
    return found;
}

// Un anti-triche surveille tout le PC : charger un module dans un autre programme pendant qu'il tourne pourrait valoir des
// ennuis au joueur dans son jeu en ligne. Stormworks n'en a pas ; attendre que l'autre jeu soit ferme.
static const wchar_t* anti_cheat() {
    for (const wchar_t* name : {L"EasyAntiCheat_EOS.exe", L"EasyAntiCheat.exe", L"BEService.exe", L"BEService_x64.exe", L"vgc.exe", L"FACEITService.exe", L"EAAntiCheat.GameService.exe"}) if (find_process(name)) return name;
    return nullptr;
}

// Demande a Steam de lancer le jeu et attend sa fenetre.
static DWORD start_game(const wchar_t* name, const loader::Say& say) {
    say(tell(L"Lancement de Stormworks par Steam\u2026", L"Starting Stormworks through Steam\u2026"));
    ShellExecuteW(nullptr, L"open", L"steam://rungameid/573090", nullptr, nullptr, SW_SHOWNORMAL);
    for (int i = 0; i < 120; ++i) {
        Sleep(1000);
        const DWORD pid = find_process(name);
        HWND window = FindWindowW(nullptr, L"Stormworks");
        DWORD owner = 0;
        if (window) GetWindowThreadProcessId(window, &owner);
        if (pid && owner == pid && IsWindowVisible(window)) {
            Sleep(10000);  // laisser le jeu creer son contexte d'affichage
            return pid;
        }
    }
    return 0;
}

static bool has_module(DWORD pid, const wchar_t* name) {
    HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    MODULEENTRY32W entry{sizeof(entry)};
    bool found = false;
    for (BOOL more = Module32FirstW(list, &entry); more && !found; more = Module32NextW(list, &entry))
        found = !_wcsicmp(entry.szModule, name);
    CloseHandle(list);
    return found;
}

loader::Result loader::load(const wchar_t* target, const wchar_t* module, bool may_start, const Say& say) {
    const std::filesystem::path home = folder();
    const std::wstring dll = (home / module).wstring();
    if (!std::filesystem::exists(dll)) { say(tell(L"Il manque swvr_hook.dll. Extrayez tout le dossier du ZIP, puis relancez.", L"swvr_hook.dll is missing. Extract the whole ZIP folder, then try again.")); return FAILED; }

    if (anti_cheat()) { say(tell(L"Un jeu avec anti-triche est ouvert. Fermez-le d'abord, puis relancez la VR.", L"A game with anti-cheat is running. Close it first, then try again.")); return FAILED; }
    DWORD pid = find_process(target);
    if (!pid && may_start) {
        std::error_code ignored;  // un journal par partie
        std::filesystem::remove(std::filesystem::path(dll).replace_extension(L".log"), ignored);
        pid = start_game(target, say);
    }
    if (!pid) { say(tell(L"Le jeu n'est pas lanc\u00e9.", L"The game is not running.")); return NOT_RUNNING; }
    if (has_module(pid, module)) { say(tell(L"Le mod est d\u00e9j\u00e0 charg\u00e9. Apr\u00e8s une mise \u00e0 jour, fermez le jeu puis relancez.", L"The mod is already loaded. After an update, close the game and start again.")); return LOADED; }

    say(tell(L"Chargement du mod\u2026", L"Loading the mod\u2026"));
    HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
                                     PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!process) { say(tell(L"Windows refuse l'acc\u00e8s au jeu.", L"Windows denied access to the game.")); return FAILED; }
    const SIZE_T size = (dll.size() + 1) * sizeof(wchar_t);
    void* memory = VirtualAllocEx(process, nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    const auto entry = reinterpret_cast<LPTHREAD_START_ROUTINE>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
    HANDLE thread = nullptr;
    if (memory && WriteProcessMemory(process, memory, dll.c_str(), size, nullptr))
        thread = CreateRemoteThread(process, nullptr, 0, entry, memory, 0, nullptr);
    // Au demarrage du jeu, le chargement peut prendre bien plus de 10 s.
    const bool finished = thread && WaitForSingleObject(thread, 60000) == WAIT_OBJECT_0;
    if (thread) CloseHandle(thread);
    if (memory && (finished || !thread)) VirtualFreeEx(process, memory, 0, MEM_RELEASE);
    CloseHandle(process);
    bool loaded = false;  // la liste des modules peut etre indisponible un instant
    for (int i = 0; finished && !loaded && i < 20; ++i, Sleep(500)) loaded = has_module(pid, module);
    if (!loaded) { say(tell(L"Le mod n'a pas pu se charger dans le jeu.", L"The mod could not be loaded into the game.")); return FAILED; }
    say(tell(L"Le mod est charg\u00e9 dans le jeu.", L"The mod is loaded into the game."));
    AllowSetForegroundWindow(pid);
    if (HWND window = FindWindowW(nullptr, L"Stormworks")) SetForegroundWindow(window);
    return LOADED;
}
