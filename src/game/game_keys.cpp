#include "game/game_keys.hpp"
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <string>

namespace {
// Une ligne par commande, 0x58 octets : la touche choisie, puis celle d'origine. Les touches d'origine, dans l'ordre, sont la
// signature de la table : avancer, reculer, gauche, droite, s'accroupir, sauter, courir, marcher (aucune), mains gauche et droite.
// Celle dont le jeu se sert est dans ses donnees, a une place fixe ; le menu des reglages a sa propre copie, ailleurs.
constexpr size_t ROW = 0x58;
constexpr int32_t NONE = 106, OURS = 104, ORIGINAL[] = {44, 40, 22, 25, 97, 0, 96, NONE, 38, 26};
constexpr int ROWS = int(sizeof(ORIGINAL) / sizeof(*ORIGINAL)), KNOWN = 43;  // les six touches du siege sont les dernieres dont on se serve
constexpr size_t LENGTH = (ROWS - 1) * ROW + 8;
uint8_t* table = nullptr;

struct Keys { int32_t chosen, original; };
Keys row(const uint8_t* from, int i) { Keys keys; std::memcpy(&keys, from + i * ROW, sizeof(keys)); return keys; }
bool is_table(const uint8_t* p) {
    for (int i = 0; i < ROWS; ++i) if (const int32_t key = row(p, i).original; key != ORIGINAL[i] && !(i == game_keys::WALK && key == OURS)) return false;
    return true;
}

// Numero du jeu -> touche du clavier, a sa place sur un clavier americain.
unsigned scan_of(int32_t code) {
    static const uint8_t letters[26] = {0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C};
    if (code >= 22 && code < 48) return letters[code - 22];
    return code == 0 ? 0x39 : code == 3 ? 0x0C : code == 7 ? 0x0D : code == 61 ? 0x1C : code == 96 ? 0x2A : code == 97 ? 0x1D : 0;
}

uint8_t* search() {
    uint8_t* const game = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    const auto* const head = reinterpret_cast<const IMAGE_NT_HEADERS64*>(game + reinterpret_cast<const IMAGE_DOS_HEADER*>(game)->e_lfanew);
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(head);
    for (int s = 0; s < head->FileHeader.NumberOfSections; ++s, ++section) {
        if (!(section->Characteristics & IMAGE_SCN_MEM_WRITE)) continue;
        uint8_t* const first = game + section->VirtualAddress;
        for (size_t i = 0; i + LENGTH + 4 <= section->Misc.VirtualSize; i += 4)
            if (is_table(first + i) && !is_table(first + i + 4)) return first + i;  // les deux colonnes se ressemblent : la seconde
    }
    return nullptr;
}
}

bool game_keys::ready(Log log) {
    static ULONGLONG next = 0;
    static int tries = 0;
    if (!table) {
        if (GetTickCount64() < next || tries >= 20) return false;
        next = GetTickCount64() + 3000;
        table = search();
        if (!table) { if (++tries == 20) log("touches du jeu : table introuvable, celles d'origine a la place, et courses breves au lieu de la marche"); return false; }
        std::string text = "touches choisies par le joueur :";
        for (int i = 0; i < KNOWN; ++i) if (const Keys keys = row(table, i); keys.chosen != keys.original) text += " " + std::to_string(i) + "=" + std::to_string(keys.chosen) + "(" + std::to_string(keys.original) + ")";
        log(text.c_str());
    }
    const Keys keys = row(table, WALK);
    if (keys.chosen == OURS) return true;
    if (keys.chosen != NONE || !is_table(table)) return false;  // le joueur a choisi sa touche
    const Keys ours{OURS, OURS};                                // les deux : rien n'a change, donc rien a enregistrer
    std::memcpy(table + WALK * ROW, &ours, sizeof(ours));
    log("marche : touche donnee au jeu, en memoire");
    return true;
}

unsigned game_keys::scan(Action action, unsigned usual) {
    if (!table) return usual;
    const Keys keys = row(table, action);
    if (keys.chosen == keys.original) return usual;
    const unsigned found = scan_of(keys.chosen);
    return found ? found : usual;
}
