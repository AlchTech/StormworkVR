// Un equipement par main, le reste a la ceinture. Le jeu n'en tient qu'un a la fois, celui de la case choisie : la main dont on
// presse la gachette fait choisir la sienne, puis l'utilise. Fermer la main sur un objet de la ceinture le prend ; l'ouvrir a la
// ceinture le range, l'ouvrir ailleurs le pose. Calcul pur, d'apres l'inventaire lu dans le jeu.
#pragma once

struct Inventory {
    static constexpr int SLOTS = 10, NOTHING = 10, CHOICES = 11;  // grande case, huit petites, tenue ; puis « rien en main »
    static constexpr int OUTFIT = 9;
    int id[SLOTS] = {};            // equipement de chaque case ; 0 : vide
    int count[SLOTS] = {};         // munitions, charges ou frequence
    float charge[SLOTS] = {};      // batterie, eau ou oxygene, en pour cent
    bool on[SLOTS] = {};           // en marche
    int chosen = NOTHING;
    bool known = false;            // faux : version du jeu inconnue
};

class ItemHands {
public:
    struct Input {
        Inventory bag;
        bool took[2] = {false, false};         // cette main vient de prendre un equipement du monde
        float trigger[2] = {0, 0};
        bool closed[2] = {false, false};
        int pocket[2] = {-1, -1};                // case de la ceinture sous cette main
        bool at_belt[2] = {false, false};      // main a la ceinture, meme devant une place vide
        bool at_rack[2] = {false, false};      // ou devant un support vide, ou cet objet se range
        bool wants[2] = {false, false};        // sortir l'objet de cette main, sans l'utiliser encore
        bool meets[2] = {false, false};        // main contre l'autre : en se fermant, elle lui prend ce qu'elle tient
        bool in_menu = false, seated = false;  // assis a un poste : les deux mains sont pour lui
        unsigned long long now = 0;
    };
    struct Output {
        int slot[2] = {-1, -1};                // case montree dans chaque main
        int turn = 0;                          // un cran de molette : 1 case suivante, -1 precedente
        bool use = false;                      // clic gauche : utiliser
        bool drop = false;                     // touche « lacher l'equipement »
        int racking = -1;                      // case de l'objet qui rejoint un support : le montrer la
        bool store = false;                    // et il est sorti : actionner le support
        bool owns_trigger[2] = {false, false}; // cette gachette sert a l'equipement, pas a la manette du jeu
        enum Event { NONE, GONE, REFUSED, GIVEN, STRAY } event = NONE;  // parti : pose, utilise ou change ; le jeu refuse de le poser ; le jeu l'a sorti tout seul ; pris par erreur dans la case voisine, a rendre
        int about = -1;                        // et de quelle case il s'agit
        bool pulled[2] = {false, false}, stowed[2] = {false, false};  // a cette image : pris a la ceinture, range
    };
    Output update(const Input& input);
    bool holds(int hand) const { return hands_[hand].slot >= 0; }
private:
    struct Hand { int slot = -1, id = 0; bool gripped = false, was_closed = false; unsigned long long took_at = 0; Inventory before; } hands_[2];
    void give(int hand, int slot, const Inventory& bag, bool gripped);
    void choose(int slot, unsigned long long now) { if (want_ != slot) { want_ = slot; wanted_at_ = now; } }
    void put_back(unsigned long long now);     // main vide : ressortir l'objet de l'autre, ou ranger
    int want_ = -1, seen_ = -1;                // case voulue ; case choisie a l'image precedente
    int dropping_ = -1;                        // case de l'objet qu'on pose
    bool racks_ = false;                       // sur un support, pas par terre
    int stray_ = -1;                           // objet voisin pris par erreur, que l'on rend
    Inventory had_;                            // ce que l'on avait en commencant a poser
    unsigned long long dropped_at_ = 0, wanted_at_ = 0, turned_at_ = 0, chosen_at_ = 0, drop_at_ = 0;
};
