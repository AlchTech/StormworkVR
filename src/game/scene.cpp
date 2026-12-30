#include "game/scene.hpp"
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <string>

namespace {
struct Program {
    uint8_t* base;
    size_t size;
    const uint8_t* kinds[scene::KINDS];
    const uint8_t* rigid;
    Program() {
        base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        size = head()->OptionalHeader.SizeOfImage;
        kinds[scene::CHARACTER] = find(".?AUc_scene_object_character@@");
        kinds[scene::MOVABLE] = find(".?AUc_scene_object_movable@@");
        rigid = find(".?AVbtRigidBody@@");
        if (kinds[0] || kinds[1]) if (const HANDLE thread = CreateThread(nullptr, 0, search, nullptr, 0, nullptr)) CloseHandle(thread);
    }
    const IMAGE_NT_HEADERS64* head() const { return reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew); }
    template <class Use> const uint8_t* each(Use use) const {
        const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(head());
        for (int s = 0; s < head()->FileHeader.NumberOfSections; ++s, ++section) {
            if (section->Characteristics & IMAGE_SCN_CNT_CODE || !(section->Characteristics & IMAGE_SCN_MEM_READ)) continue;
            if (const uint8_t* const found = use(base + section->VirtualAddress, std::min<size_t>(section->Misc.VirtualSize, size - section->VirtualAddress))) return found;
        }
        return nullptr;
    }
    const uint8_t* find(const char* text) const {
        const size_t length = std::strlen(text) + 1;
        const uint8_t* const name = each([&](const uint8_t* p, size_t n) -> const uint8_t* { for (size_t i = 0; i + length <= n; i += 8) if (p[i] == '.' && !std::memcmp(p + i, text, length)) return p + i; return nullptr; });
        if (!name) return nullptr;
        const uint32_t type = uint32_t(name - 16 - base);
        // Descripteur : signature 1, puis a l'octet 12 ce type, a l'octet 20 sa propre place.
        const uint8_t* const locator = each([&](const uint8_t* p, size_t n) -> const uint8_t* {
            for (size_t i = 0; i + 24 <= n; i += 4) { uint32_t v[6]; std::memcpy(v, p + i, 24); if (v[0] == 1 && v[1] == 0 && v[3] == type && v[5] == uint32_t(p + i - base)) return p + i; }
            return nullptr;
        });
        if (!locator) return nullptr;
        return each([&](const uint8_t* p, size_t n) -> const uint8_t* { for (size_t i = 0; i + 16 <= n; i += 8) if (*reinterpret_cast<const uint8_t* const*>(p + i) == locator) return p + i + 8; return nullptr; });
    }
    static DWORD WINAPI search(void*);
};
const Program& program() { static const Program one; return one; }

std::mutex lock;
std::vector<uint8_t*> known[scene::KINDS];
std::atomic<bool> wanted{true};

DWORD WINAPI Program::search(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    std::vector<uint8_t> part(4 << 20);
    for (;; Sleep(1500)) {
        if (!wanted) continue;
        std::vector<uint8_t*> found[scene::KINDS];
        MEMORY_BASIC_INFORMATION block{};
        for (uint8_t* p = nullptr; VirtualQuery(p, &block, sizeof(block)); p = static_cast<uint8_t*>(block.BaseAddress) + block.RegionSize) {
            if (block.State != MEM_COMMIT || block.Type != MEM_PRIVATE || block.Protect != PAGE_READWRITE) continue;
            uint8_t* const start = static_cast<uint8_t*>(block.BaseAddress);
            for (size_t from = 0; from < block.RegionSize; from += part.size()) {
                SIZE_T got = 0;
                if (!ReadProcessMemory(GetCurrentProcess(), start + from, part.data(), std::min(part.size(), block.RegionSize - from), &got)) continue;
                for (size_t i = 0; i + 8 <= got; i += 8) {
                    const uint8_t* const v = *reinterpret_cast<const uint8_t* const*>(&part[i]);
                    for (int k = 0; k < scene::KINDS; ++k) if (v && v == program().kinds[k] && found[k].size() < 4000) found[k].push_back(start + from + i);
                }
            }
        }
        { std::lock_guard guard(lock); for (int k = 0; k < scene::KINDS; ++k) known[k] = std::move(found[k]); }
        wanted = false;
    }
}
}

bool scene::read(const uint8_t* from, void* to, size_t size) { SIZE_T got = 0; return ReadProcessMemory(GetCurrentProcess(), from, to, size, &got) && got == size; }
bool scene::write(uint8_t* to, const void* from, size_t size) { SIZE_T put = 0; return WriteProcessMemory(GetCurrentProcess(), to, from, size, &put) && put == size; }
const uint8_t* scene::table(Kind kind) { return program().kinds[kind]; }
const uint8_t* scene::rigid_body() { return program().rigid; }
std::vector<uint8_t*> scene::all(Kind kind) { std::lock_guard guard(lock); return known[kind]; }
void scene::look_again() { wanted = true; }
bool scene::looking() { return wanted; }
