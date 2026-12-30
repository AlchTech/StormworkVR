// Reglages du joueur, modifiables au casque et gardes d'une partie a l'autre.
#pragma once
#include <string>
#include <vector>

struct Settings {
    int height = 0;         // cm ajoutes a la hauteur des yeux
    int world = 100;        // % : plus grand, le monde parait plus petit
    int hands = 100;        // % : taille des mains
    int arms = 115;         // % : portee du bras tendu
    int tracked = 0;        // 1 : doigts vus par le casque meme avec les manettes ; 0 : main posee sur la manette
    int item_forward = 0, item_up = 0, item_side = 0;  // cm : equipement dans la main
    int item_pitch = 0;     // degres
    int snap = 0;           // degres par cran ; 0 : rotation fluide
    int turn_speed = 100;   // %
    int walk = 18;          // dixiemes de m/s, stick a fond ; un clic du stick fait courir
    int seated = 0;         // 0 : d'apres la hauteur du casque ; 1 : assis ; 2 : debout
    int lean = 1;           // 1 : assis, la vue penche avec le vehicule ; 0 : horizon toujours droit
    int buzz = 100;         // % : vibrations
    int ray = 1, hints = 1; // rayon de visee, conseils pres des mains
    int display = 2;        // l'affichage du jeu : 0 devant soi, 1 au poignet avec ses etiquettes, 2 au poignet seulement
    int solid = 1;          // le decor arrete les mains
    int body = 1;           // montrer son propre corps
    int skin = 1;           // et ses mains ; 0 : gants
    int language = 0;       // 0 : celle de Windows ; 1 : anglais ; 2 : francais
    int sharp = 2;          // finesse de l'image : 0 legere, 1 normale, 2 fine, 3 tres fine
    int helped = 0;         // aides deja montrees : 1, les manettes ; 2, aussi celles de l'etabli

    struct Entry { const char* key; const char* label; const char* about; const char* unit; int Settings::*value; int lowest, highest, step; int page = 0; };  // page : 0 corps et mains, 1 confort, 2 mod
    static const std::vector<Entry>& entries();       // ceux du menu
    std::string text() const;
    void read(const std::string& text);                // lignes « cle valeur » ; le reste est ignore
    std::string shown(const Entry& entry) const;       // valeur telle qu'on la lit dans le menu
    void change(const Entry& entry, int direction);
};
