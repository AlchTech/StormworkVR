// Pieces mobiles reconnues dans les modeles 3D du jeu : leviers et boutons de porte, boutons des vehicules.
// Lecture d'un modele et geometrie seulement ; le dessin est dans render/part_tracker.
#pragma once
#include "core/camera_math.hpp"
#include <string>
#include <utility>
#include <vector>

namespace parts {
// PULL : barre fixe ou vanne, on la tire et le jeu fait le reste. PANEL : porte coulissante sans poignee, on la pousse de cote. CRANK :
// manivelle ou bras de pompe, le jeu la tourne tant que la main tourne. SLIDER : manette des gaz, le jeu la fait pivoter
// lui-meme vers x ou -x. ITEM : equipement a prendre. RACK : le support d'un equipement, ou en ranger un. WHEEL : barre, volant ou guidon, tourne autour de z. STICK : manche, penche
// autour de son pied. Ces deux-la (kind >= WHEEL) prennent un poste ; comme les supports, le jeu les fond dans le vehicule.
enum Kind { LEVER, KNOB, PULL, PANEL, BUTTON, KEY, SLIDER, ITEM, RACK, CRANK, WHEEL, STICK };
struct Part {
    Kind kind = PULL;
    std::vector<std::pair<unsigned, unsigned>> ranges;  // indices a deplacer : premier, nombre
    cam::Vec3 a, b;      // segment a saisir ; bouton : centre de la face, deux fois
    cam::Vec3 pivot;     // axe d'un levier ou d'un bouton rond
    cam::Vec3 normal;    // vers l'utilisateur
    double turn = 0;     // sens de rotation autour de z qui baisse le levier ; une cle tourne autour de y
    double half_x = 0, half_z = 0, travel = 0;  // bouton : taille de la face et course, en metres ; barre : rayon en half_x
    // Postes de pilotage.
    std::vector<bool> moving;                    // sommets qui suivent la main
    std::vector<std::pair<cam::Vec3, cam::Vec3>> grips;  // guidon : ses poignees, au lieu d'une jante
    std::vector<cam::Vec3> firm;                 // siege a volant : le haut du dossier, le bout de l'assise. Le regard du jeu traverse le volant, mais pas eux
    cam::Vec3 look, eyes;                        // ce que le personnage vise (CRANK aussi), et ou sont ses yeux une fois assis
    double full = 1.4, most = 2.1;               // WHEEL, radians : angle qui dirige a fond ; butee
    bool second = false;                         // manche de la main gauche : palonnier et gaz
    bool roams = false;                          // une fois assis, le personnage regarde ou l'on regarde
    bool rim() const { return (kind == WHEEL && grips.empty()) || (kind == KNOB && half_x > 0.1); }  // tenue par son bord, pas par son centre
    std::pair<cam::Vec3, cam::Vec3> bar(cam::Vec3 p) const;  // a, b, ou la poignee la plus proche
    cam::Vec3 nearest(cam::Vec3 p) const;        // point a saisir le plus proche, dans le repere du modele
};
struct Model {
    std::string name;
    unsigned index_count = 0, vertex_count = 0;
    std::vector<unsigned char> vertices;  // tels que dans le fichier, pour reconnaitre le modele en memoire
    cam::Vec3 lo, hi;
    std::vector<Part> parts;
    std::vector<cam::Vec3> corners;      // equipement : ses triangles, trois points chacun, pour que les doigts en suivent la forme
    std::vector<unsigned short> order;   // idem, ses indices, pour le dessiner nous-memes
    bool opened = false;                 // le verre de son viseur, opaque dans le jeu, est retire : c'est a nous de le dessiner
    bool carried = false;                // equipement tel que le personnage le tient (equipment_handitem_*), et non pose dans le monde
    std::string kind;                    // equipement : son nom sans prefixe, le meme en main et dans le monde
};
constexpr unsigned VERTEX_BYTES = 28;     // position, couleur, normale

constexpr const char SMALL_RACK[] = "component_inventory_small.mesh", LARGE_RACK[] = "component_inventory_medium.mesh";  // petits objets ; grand objet
bool useful(const std::string& name);  // ce nom de fichier peut-il contenir une piece ?
// Faux si le fichier n'est pas un modele lisible ou n'a aucune piece mobile. name : nom du fichier.
bool read(const std::string& name, const std::vector<unsigned char>& file, Model& out);
// Le jeu range les pieces d'un vehicule deja tournees et deplacees : retrouver cette transformation en
// comparant ses sommets (memes octets par sommet) a ceux du fichier. Faux si ce n'est pas ce modele.
bool placed(const Model& model, const unsigned char* memory, cam::Mat4& place);
// Deplacement de la piece, dans le repere du modele. value : radians, ou metres pour un bouton. Manche : vers z, et side vers x.
cam::Mat4 motion(const Part& part, double value, double side = 0);

// Une piece visible dans l'image, placee dans le repere de la tete au repos.
struct Visible {
    int id = 0;                    // stable d'une image a l'autre
    const Model* model = nullptr;
    const Part* part = nullptr;
    cam::Mat4 place, back;         // modele -> tete au repos, et l'inverse
};
// Ou dessiner l'equipement porte, dans notre main plutot qu'a la hanche du personnage. Ces modeles sont
// ranges par rapport au poignet : -x vers les doigts, y vers le haut. Meme repere que hand.
// Distance d'un point a la boite de ce modele, place ainsi (metres ; 0 : dedans).
double apart(const Model& model, const cam::Mat4& place, cam::Vec3 point);
struct Fit { double forward = 0, up = 0, right = 0, pitch = 0; };  // reglage du joueur, en metres et radians
// Comment un equipement se tient, dans le repere de son modele : ce qui regarde devant et en haut ; le point au creux du poing, et de combien il
// est a droite du milieu de l'objet dans la main droite, a gauche dans l'autre. Une arme : sa ligne de mire, et ou va l'autre main.
struct Hold { cam::Vec3 ahead{-1, 0, 0}, up{0, 0, -1}, palm{-0.088, 0, 0}; double side = 0; bool centred = true, weapon = false; cam::Vec3 sight, fore;
    // Sa visee : le point du guidon ; le milieu de la hausse, et ou sont ses deux points de part et d'autre. Ou un viseur a point rouge : le milieu
    // de son verre, qui regarde devant, et sa demi-largeur et demi-hauteur (nulles : aucun).
    cam::Vec3 front, rear, aside, glass; double wide = 0, tall = 0; };
cam::Mat4 carried_place(const cam::Mat4& grip, const cam::Mat4& pointing, const Model& item, const Hold& hold, bool left, const Fit& fit = {});
struct Motion { int id = 0; double value = 0, side = 0; };
}  // namespace parts
