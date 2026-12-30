#include "quiet.hpp"
#include "game/input.hpp"
#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <atomic>
#include <thread>

using Microsoft::WRL::ComPtr;
namespace {
int limit = 0;
std::atomic<bool> silent{false};

// Nombre de sorties sonores de ce programme qui ont recu l'ordre.
int set_mute(bool on) {
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioSessionManager2> manager;
    ComPtr<IAudioSessionEnumerator> sessions;
    int count = 0, done = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) || FAILED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
        FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &manager)) || FAILED(manager->GetSessionEnumerator(&sessions)) || FAILED(sessions->GetCount(&count))) return 0;
    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> control;
        ComPtr<IAudioSessionControl2> owner;
        ComPtr<ISimpleAudioVolume> volume;
        DWORD process = 0;
        if (FAILED(sessions->GetSession(i, &control)) || FAILED(control.As(&owner)) || FAILED(owner->GetProcessId(&process)) || process != GetCurrentProcessId() || FAILED(control.As(&volume))) continue;
        if (SUCCEEDED(volume->SetMute(on, nullptr))) ++done;
    }
    return done;
}
bool there(const std::wstring& file) { return GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES; }
template <class Work> void with_com(Work work) {
    const HRESULT ready = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    work();
    if (SUCCEEDED(ready)) CoUninitialize();
}
}  // namespace

void quiet::mute(const std::wstring& witness) {
    if (silent.exchange(true)) return;
    const HANDLE file = CreateFileW(witness.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) { silent = false; return; }  // sans temoin, on ne pourrait pas promettre de le retablir
    CloseHandle(file);
    std::thread([] { with_com([] { while (silent) { set_mute(true); Sleep(1000); } }); }).detach();
}

void quiet::restore_sound(const std::wstring& witness) {
    if (!there(witness)) return;
    std::thread([witness] { with_com([&] { for (int i = 0; i < 60; ++i, Sleep(1000)) if (set_mute(false)) { DeleteFileW(witness.c_str()); return; } }); }).detach();
}

void quiet::pace(int frames_per_second) { limit = frames_per_second; }

void quiet::wait_turn() {
    static LONGLONG next = 0;
    if (limit <= 0) return;
    LARGE_INTEGER now, rate;
    QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&now);
    if (next > now.QuadPart) Sleep(DWORD((next - now.QuadPart) * 1000 / rate.QuadPart));
    QueryPerformanceCounter(&now);
    next = (next > now.QuadPart - rate.QuadPart / 10 ? next : now.QuadPart) + rate.QuadPart / limit;
}

void quiet::resize(HWND window, int width, int height) {
    game_input::fit(window, width, height);
}

void quiet::quit(const std::wstring& witness) {
    silent = false;
    std::thread([&] { with_com([&] { Sleep(50); if (set_mute(false)) DeleteFileW(witness.c_str()); }); }).join();
    TerminateProcess(GetCurrentProcess(), 0);
    Sleep(INFINITE);
    std::terminate();
}
