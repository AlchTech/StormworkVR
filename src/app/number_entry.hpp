// Fenetre d'un pave numerique du jeu. Elle attend un clic dans un champ avant d'accepter le moindre chiffre, et seul son
// bouton vert valide. Ici : premier champ choisi et vide des l'ouverture ; Entree passe au suivant, puis valide.
#pragma once
#include <windows.h>
#include <deque>

class NumberEntry {
public:
    void open(bool two);             // la fenetre vient de s'ouvrir ; two : grand pave, deux nombres
    void enter();                    // touche Entree du clavier VR
    void close() { steps_.clear(); field_ = -1; }
    bool active() const { return field_ >= 0; }
    bool busy() const { return !steps_.empty(); }  // le curseur est a nous
    void run(HWND window);           // une image
private:
    enum Kind { CLICK, KEY, WAIT };
    struct Step { Kind kind; double x = 0, y = 0; unsigned scan = 0; int frames = 1; };
    void choose(int field);
    std::deque<Step> steps_;
    int field_ = -1, count_ = 1;
    int spent_ = 0;                  // images passees sur l'etape en cours
};
