#include "core/settings.hpp"
#include "core/words.hpp"
#include <algorithm>
#include <sstream>

const std::vector<Settings::Entry>& Settings::entries() {
    static const std::vector<Entry> all = {
        {"hauteur", "Hauteur des yeux", "Plus bas si vous vous sentez trop grand", " cm", &Settings::height, -80, 60, 2, 0},
        {"echelle", "Taille du joueur", "Moins de 100 % : le monde para\xC3\xAE" "t plus grand autour de vous", " %", &Settings::world, 70, 140, 5, 0},
        {"mains", "Taille des mains", "Taille de vos mains virtuelles", " %", &Settings::hands, 70, 130, 5, 0},
        {"bras", "Longueur des bras", "Plus de 100 % : atteindre plus loin sans tendre le bras", " %", &Settings::arms, 100, 160, 5, 0},
        {"objet_avant", "Objet : avancer", "\xC3\x89" "quipement tenu, vers l'avant ou vers vous", " cm", &Settings::item_forward, -15, 15, 1, 0},
        {"objet_haut", "Objet : monter", "\xC3\x89" "quipement tenu, vers le haut ou vers le bas", " cm", &Settings::item_up, -15, 15, 1, 0},
        {"objet_cote", "Objet : c\xC3\xB4" "t\xC3\xA9", "\xC3\x89" "quipement tenu, vers la droite ou la gauche", " cm", &Settings::item_side, -15, 15, 1, 0},
        {"objet_inclinaison", "Objet : incliner", "\xC3\x89" "quipement tenu, pencher vers le haut ou le bas", "\xC2\xB0", &Settings::item_pitch, -90, 90, 5, 0},
        {"murs", "Mains solides", "Les murs et les objets arr\xC3\xAA" "tent vos mains", "", &Settings::solid, 0, 1, 1, 0},
        {"corps", "Corps visible", "Voir votre buste, vos bras et vos jambes. Non : les mains seules", "", &Settings::body, 0, 1, 1, 0},
        {"peau", "Mains du personnage", "Les mains de votre personnage, peau ou gants. Non : des gants gris", "", &Settings::skin, 0, 1, 1, 0},
        {"doigts", "Doigts suivis", "Avec les manettes : montrer les doigts vus par le casque", "", &Settings::tracked, 0, 1, 1, 0},
        {"crans", "Tourner", "En continu, ou par crans si la rotation vous g\xC3\xAA" "ne", "", &Settings::snap, 0, 45, 15, 1},
        {"vitesse", "Vitesse de rotation", "Vitesse du stick droit", " %", &Settings::turn_speed, 40, 200, 20, 1},
        {"marche", "Vitesse de marche", "Stick pouss\xC3\xA9 \xC3\xA0 fond ; un clic du stick fait courir", "", &Settings::walk, 8, 45, 1, 1},
        {"assis", "Position de jeu", "Assis, vos mains descendent jusqu'au sol sans vous pencher", "", &Settings::seated, 0, 2, 1, 1},
        {"pencher", "Pencher avec le bateau", "Assis, le poste reste fixe autour de vous. Non : l'horizon reste droit", "", &Settings::lean, 0, 1, 1, 1},
        {"vibrations", "Vibrations", "Force des vibrations des manettes", " %", &Settings::buzz, 0, 100, 25, 1},
        {"rayon", "Rayon de vis\xC3\xA9" "e", "Le rayon qui sort de la main en partie", "", &Settings::ray, 0, 1, 1, 1},
        {"langue", "Langue", "Celle de Windows, ou la v\xC3\xB4tre", "", &Settings::language, 0, 2, 1, 2},
        {"finesse", "Finesse de l'image", "Plus haut : plus net, mais plus lourd pour la carte graphique", "", &Settings::sharp, 0, 3, 1, 2},
        {"affichage", "Affichage", "Date, missions et \xC3\xA9tat : sur une tablette au poignet gauche, ou devant vous", "", &Settings::display, 0, 2, 1, 2},
        {"conseils", "Conseils", "Petites \xC3\xA9" "tiquettes pr\xC3\xA8" "s des mains", "", &Settings::hints, 0, 1, 1, 2}};
    return all;
}

std::string Settings::text() const {
    std::ostringstream out;
    for (const Entry& e : entries()) out << e.key << ' ' << this->*e.value << '\n';
    out << "aide_vue " << helped << '\n';
    return out.str();
}

void Settings::read(const std::string& text) {
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream words(line);
        std::string key;
        int value = 0;
        if (!(words >> key >> value)) continue;
        if (key == "aide_vue") helped = value;
        for (const Entry& e : entries()) if (key == e.key) this->*e.value = (std::max)(e.lowest, (std::min)(e.highest, value));
    }
}

std::string Settings::shown(const Entry& e) const {
    const int value = this->*e.value;
    if (e.highest == 1) return value ? "oui" : "non";
    if (e.value == &Settings::snap) return value ? (words::english() ? "by " : "par ") + std::to_string(value) + "\xC2\xB0" : "fluide";
    if (e.value == &Settings::walk) return std::to_string(value / 10) + (words::english() ? "." : ",") + std::to_string(value % 10) + " m/s";
    if (e.value == &Settings::display) return value == 0 ? "devant vous" : value == 1 ? "poignet, \xC3\xA9tiquettes" : "poignet";
    if (e.value == &Settings::language) return value == 0 ? "auto" : value == 1 ? "English" : "fran\xC3\xA7" "ais";
    if (e.value == &Settings::sharp) return value == 0 ? "l\xC3\xA9g\xC3\xA8re" : value == 1 ? "normale" : value == 2 ? "fine" : "tr\xC3\xA8s fine";
    if (e.value == &Settings::seated) return value == 1 ? "assis" : value == 2 ? "debout" : "auto";
    return (e.lowest < 0 && value > 0 ? "+" : "") + std::to_string(value) + e.unit;
}

void Settings::change(const Entry& e, int direction) {
    if (e.highest == 1) { this->*e.value = !(this->*e.value); return; }
    this->*e.value = (std::max)(e.lowest, (std::min)(e.highest, this->*e.value + direction * e.step));
}
