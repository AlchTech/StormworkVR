// Noms francais des equipements, par numero du jeu, et ce qu'ils font, pour les etiquettes pres des mains.
#pragma once
inline const char* item_name(int id) {
    switch (id) {
    case 6: return "Jumelles"; case 7: return "C\xC3\xA2" "ble"; case 8: return "Boussole"; case 9: return "D\xC3\xA9" "fibrillateur"; case 10: return "Extincteur";
    case 11: return "Trousse de secours"; case 12: return "Fus\xC3\xA9" "e \xC3\xA0 main"; case 13: return "Pistolet de d\xC3\xA9tresse"; case 14: return "Fus\xC3\xA9" "es de d\xC3\xA9tresse";
    case 15: return "Lampe torche"; case 16: return "Tuyau"; case 17: return "Jumelles de nuit"; case 18: return "Masque \xC3\xA0 oxyg\xC3\xA8ne"; case 19: return "Radio";
    case 20: return "Localisateur radio"; case 21: return "T\xC3\xA9l\xC3\xA9" "commande"; case 22: return "Corde"; case 23: return "Lampe \xC3\xA0 \xC3\xA9" "clats"; case 24: return "Lampe infrarouge";
    case 25: return "Transpondeur"; case 26: return "Chalumeau sous-marin"; case 27: return "Chalumeau"; case 28: return "Charbon"; case 30: return "Compteur Geiger";
    case 31: return "Explosif C4"; case 32: return "D\xC3\xA9tonateur"; case 33: return "Fusil \xC3\xA0 harpon"; case 34: return "Harpons"; case 35: return "Pistolet"; case 36: return "Balles de pistolet";
    case 37: return "Mitraillette"; case 38: return "Balles de mitraillette"; case 39: return "Fusil"; case 40: return "Balles de fusil"; case 41: return "Grenade";
    case 72: return "B\xC3\xA2ton lumineux"; case 73: return "Sifflet"; case 81: return "Canne \xC3\xA0 p\xC3\xAA" "che";
    default: return "Objet";
    }
}

// Comment s'en sert-on ? Tire des conseils du jeu, que le casque ne montre pas ; nul : rien de particulier.
inline const char* item_use(int id) {
    switch (id) {
    case 6: return "Lever \xC3\xA0 hauteur des yeux : voir de pr\xC3\xA8s";
    case 17: return "Lever aux yeux : voir de pr\xC3\xA8s\nG\xC3\xA2" "chette : vision de nuit";
    case 8: return "\xC3\x80 plat devant soi : le cap";
    case 9: return "G\xC3\xA2" "chette : ranimer quelqu'un";
    case 10: return "G\xC3\xA2" "chette : arroser";
    case 11: return "G\xC3\xA2" "chette : se soigner, ou soigner quelqu'un";
    case 12: return "G\xC3\xA2" "chette : allumer et lancer";
    case 13: return "G\xC3\xA2" "chette : tirer une fus\xC3\xA9" "e\nClic du stick droit : recharger";
    case 14: return "G\xC3\xA2" "chette : recharger le pistolet de d\xC3\xA9tresse";
    case 15: return "G\xC3\xA2" "chette : allumer, \xC3\xA9teindre";
    case 16: return "G\xC3\xA2" "chette : arroser\nClic du stick droit : changer de jet";
    case 18: return "G\xC3\xA2" "chette : reprendre de l'oxyg\xC3\xA8ne";
    case 19: return "G\xC3\xA2" "chette : parler\nClic du stick droit : fr\xC3\xA9quence";
    case 21: return "G\xC3\xA2" "chette : prendre la main sur l'engin\nClic du stick droit : fr\xC3\xA9quence";
    case 23: case 24: return "G\xC3\xA2" "chette : allumer, \xC3\xA9teindre\nClic du stick droit : homme \xC3\xA0 la mer";
    case 25: return "G\xC3\xA2" "chette : \xC3\xA9mettre, arr\xC3\xAAter\nClic du stick droit : homme \xC3\xA0 la mer";
    case 26: case 27: return "G\xC3\xA2" "chette : r\xC3\xA9parer";
    case 30: return "G\xC3\xA2" "chette : mesurer";
    case 31: return "G\xC3\xA2" "chette : poser";
    case 32: return "G\xC3\xA2" "chette : faire sauter";
    case 33: case 35: case 37: case 39: return "G\xC3\xA2" "chette : tirer\nClic du stick droit : recharger";
    case 34: case 36: case 38: case 40: return "G\xC3\xA2" "chette : recharger";
    case 41: case 72: return "G\xC3\xA2" "chette : lancer";
    case 73: return "G\xC3\xA2" "chette : siffler";
    case 81: return "G\xC3\xA2" "chette : lancer, ramener\nClic du stick droit : profondeur";
    default: return nullptr;
    }
}
