#include "hooks/gl_table.hpp"
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <unordered_map>

namespace {
// Relais : "lock inc [compteur] ; jmp [reelle]". Compteurs sur des pages distinctes du code,
// sinon le processeur ralentit a chaque ecriture.
struct Slot { unsigned long long calls; void* real; };
constexpr size_t MAX_SLOTS = 4096, CODE_BYTES = MAX_SLOTS * 16;
BYTE* thunks = nullptr;
Slot* slots = nullptr;
std::vector<std::string> slot_names;

void write_pointer(void** where, void* value) {
    DWORD protection = 0;
    if (!VirtualProtect(where, sizeof(void*), PAGE_READWRITE, &protection)) return;
    InterlockedExchangePointer(where, value);
    VirtualProtect(where, sizeof(void*), protection, &protection);
}
}  // namespace

void* gl_table::address(const char* name) {
    if (auto* found = reinterpret_cast<void*>(wglGetProcAddress(name))) return found;
    return reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"opengl32.dll"), name));
}

void* gl_table::counted(const std::string& name, void* real, const unsigned long long** counter) {
    if (!thunks) {
        thunks = static_cast<BYTE*>(VirtualAlloc(nullptr, CODE_BYTES + MAX_SLOTS * sizeof(Slot), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        slots = reinterpret_cast<Slot*>(thunks + CODE_BYTES);
    }
    const size_t i = slot_names.size();
    if (!thunks || i >= MAX_SLOTS) return real;
    slot_names.push_back(name);
    slots[i] = {0, real};
    if (counter) *counter = &slots[i].calls;
    BYTE* code = thunks + i * 16;
    const int increment = int(CODE_BYTES - 8), jump = int(CODE_BYTES + 8 - 14);
    const BYTE head[] = {0xF0, 0x48, 0xFF, 0x05}, tail[] = {0xFF, 0x25};
    std::memcpy(code, head, 4);
    std::memcpy(code + 4, &increment, 4);
    std::memcpy(code + 8, tail, 2);
    std::memcpy(code + 10, &jump, 4);
    return code;
}

std::vector<std::pair<std::string, unsigned long long>> gl_table::calls() {
    std::vector<std::pair<std::string, unsigned long long>> result;
    for (size_t i = 0; i < slot_names.size(); ++i) result.emplace_back(slot_names[i], slots[i].calls);
    return result;
}

gl_table::Found gl_table::replace(const std::function<void*(const std::string&, void*)>& resolver) {
    auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto* sections = IMAGE_FIRST_SECTION(nt);
    Found found;

    // 1. Noms "gl..." presents dans l'executable -> adresses donnees par le pilote. Plusieurs
    //    noms peuvent designer la meme fonction (glX, glXARB) : garder le plus court.
    std::unordered_map<void*, std::string> known;
    for (int s = 0; s < nt->FileHeader.NumberOfSections; ++s) {
        if (std::strncmp(reinterpret_cast<const char*>(sections[s].Name), ".rdata", 6)) continue;
        const char* data = reinterpret_cast<const char*>(base + sections[s].VirtualAddress);
        const size_t size = sections[s].Misc.VirtualSize;
        for (size_t i = 0; i + 4 < size; ++i) {
            if (data[i] != 'g' || data[i + 1] != 'l' || data[i + 2] < 'A' || data[i + 2] > 'Z' || (i && data[i - 1])) continue;
            const size_t length = strnlen(data + i, std::min<size_t>(size - i, 100));
            if (length < 100)
                if (void* where = reinterpret_cast<void*>(wglGetProcAddress(data + i))) {
                    auto [entry, added] = known.try_emplace(where, data + i);
                    if (!added && length < entry->second.size()) entry->second = data + i;
                }
            i += length;
        }
    }
    found.names = unsigned(known.size());
    // 2. Pointeurs vers ces adresses dans les donnees modifiables du jeu.
    std::unordered_map<void*, void*> replaced;
    for (int s = 0; s < nt->FileHeader.NumberOfSections; ++s) {
        if (!(sections[s].Characteristics & IMAGE_SCN_MEM_WRITE)) continue;
        auto** cell = reinterpret_cast<void**>(base + sections[s].VirtualAddress);
        const size_t count = sections[s].Misc.VirtualSize / sizeof(void*);
        for (size_t i = 0; i < count; ++i) {
            const auto match = known.find(cell[i]);
            if (!cell[i] || match == known.end()) continue;
            auto [entry, added] = replaced.try_emplace(cell[i], nullptr);
            if (added) entry->second = resolver(match->second, cell[i]);
            write_pointer(&cell[i], entry->second);
            ++found.pointers;
        }
    }
    // 3. Fonctions anciennes, importees directement d'OPENGL32.dll.
    const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (auto* dll = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress); dll->Name; ++dll) {
        if (_stricmp(reinterpret_cast<const char*>(base + dll->Name), "OPENGL32.dll") || !dll->OriginalFirstThunk) continue;
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + dll->OriginalFirstThunk);
        auto** cells = reinterpret_cast<void**>(base + dll->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++cells) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            const std::string name = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData)->Name;
            if (name.rfind("gl", 0)) continue;
            write_pointer(cells, resolver(name, *cells));
            ++found.imports;
        }
    }
    return found;
}

unsigned gl_table::replace_pointer(void* from, void* to) {
    auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto* sections = IMAGE_FIRST_SECTION(nt);
    unsigned count = 0;
    for (int s = 0; s < nt->FileHeader.NumberOfSections; ++s) {
        if (!(sections[s].Characteristics & IMAGE_SCN_MEM_WRITE)) continue;
        auto** cell = reinterpret_cast<void**>(base + sections[s].VirtualAddress);
        for (size_t i = 0; i < sections[s].Misc.VirtualSize / sizeof(void*); ++i)
            if (cell[i] == from) { write_pointer(&cell[i], to); ++count; }
    }
    return count;
}

void* gl_table::replace_import(const char* wanted_dll, const char* wanted, void* to) {
    auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (auto* dll = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress); dll->Name; ++dll) {
        if (_stricmp(reinterpret_cast<const char*>(base + dll->Name), wanted_dll) || !dll->OriginalFirstThunk) continue;
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + dll->OriginalFirstThunk);
        auto** cells = reinterpret_cast<void**>(base + dll->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++cells) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            if (std::strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData)->Name, wanted)) continue;
            void* original = *cells;
            write_pointer(cells, to);
            return original;
        }
    }
    return nullptr;
}
