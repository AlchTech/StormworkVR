// Solidite du decor : triangles des modeles du jeu, points les plus proches, et main arretee par les surfaces.
#pragma once
#include "core/camera_math.hpp"
#include "core/hand.hpp"
#include <memory>
#include <vector>

namespace solid {
struct Triangle { cam::Vec3 a, b, c; };
cam::Vec3 closest_on(const Triangle& t, cam::Vec3 p);

// Un modele, range en arbre de boites : trouver les triangles proches sans les parcourir tous.
class Mesh {
public:
    Mesh(std::vector<Triangle> triangles);
    void near_box(cam::Vec3 lo, cam::Vec3 hi, std::vector<Triangle>& out) const;
    cam::Vec3 lo() const { return lo_; }
    cam::Vec3 hi() const { return hi_; }
    size_t size() const { return triangles_.size(); }
private:
    struct Node { cam::Vec3 lo, hi; unsigned first = 0, count = 0, right = 0; };  // count 0 : deux branches, la gauche suit
    unsigned build(unsigned first, unsigned count);
    std::vector<Triangle> triangles_;
    std::vector<Node> nodes_;
    cam::Vec3 lo_, hi_;
};

// Un modele pose dans le decor, dans le repere de la tete au repos.
struct Thing {
    std::shared_ptr<const Mesh> mesh;
    cam::Mat4 place, back;
    unsigned key = 0;            // meme dessin d'une image a l'autre (tampon et premier indice)
    unsigned buffer = 0;         // tampon d'indices
    double at[3] = {};           // position dans le monde
    double heading = 0;          // son cap dans le monde, en radians
    bool soft = false;           // a toucher, pas a bloquer : boutons
    bool clear = false;          // verre : arrete la main sans la cacher
    bool attached = false;       // piece d'un vehicule ou d'un batiment : ne se ramasse jamais
    cam::Vec3 center() const;
    double size() const;         // plus grande dimension, en metres
    bool loose() const { return !attached && size() < 1.3; }  // assez petit pour etre pris ; une caisse, une chaise, pas un mur
};

// Ce que touche une main.
struct Touch {
    bool on = false;
    double distance = 1;         // de la main a la surface
    cam::Vec3 point;             // sur la surface
    cam::Vec3 local;             // idem, dans le repere du modele
    cam::Vec3 normal;            // orientation de cette face, dans ce meme repere, du cote de la main
    const Thing* thing = nullptr;
    cam::Vec3 aim;               // ou viser pour que le jeu designe le meme objet
    bool loose = false;
    bool soft = false;           // bouton, cle, manche : a actionner, pas a tenir comme une rambarde
    bool control = false;        // petite piece fixe : interrupteur, clapet, ecran
    unsigned key = 0, buffer = 0;
    double at[3] = {};           // son origine : dans le monde, et par rapport a nous
    cam::Vec3 origin;
    double size = 0;
};
Touch touch(const std::vector<Thing>& around, cam::Vec3 point, double reach);
// Surface la plus haute sous ce point, a moins de depth : vrai si trouvee, et sa hauteur.
bool floor_under(const std::vector<Thing>& around, cam::Vec3 from, double depth, double& height);
// Marche, plat-bord ou boudin juste devant ces pieds, dans cette direction : de combien il faut monter, 0,80 m au plus. 0 : a plat.
double step_ahead(const std::vector<Thing>& around, cam::Vec3 feet, cam::Vec3 way);
// Nager contre une coque : le jeu fait glisser le corps dessous. Rend way sans ce qui va dans la paroi : on la longe. from : les yeux.
cam::Vec3 along_hull(const std::vector<Thing>& around, cam::Vec3 from, cam::Vec3 way);
// Paroi a moins de 64 cm dans cette direction : vers ou elle fait face, a plat ; nul sinon.
cam::Vec3 hull_off(const std::vector<Thing>& around, cam::Vec3 from, cam::Vec3 way);

// Une paroi autour du corps : vers ou elle fait face, a plat, et a quelle distance du milieu du corps elle est.
struct Wall { cam::Vec3 off; double away; };
// Parois a moins de reach autour de cet axe vertical, entre ces deux hauteurs. Les marches, sous low, se montent ; un petit objet se pousse.
std::vector<Wall> walls_around(const std::vector<Thing>& around, cam::Vec3 axis, double low, double high, double reach);
// La vitesse way sans ce qui entre dans ces parois, le corps ayant ce rayon : freiner en arrivant, puis longer.
cam::Vec3 beside(const std::vector<Wall>& walls, cam::Vec3 way, double radius);

// Une main que les surfaces arretent. Elle glisse le long des murs et rejoint la vraie main des que la voie est libre.
class Body {
public:
    // Deplacement a appliquer a la main suivie pour l'afficher. free : main fermee sur un objet, elle peut y entrer.
    // eyes : d'ou le joueur voit sa main. Rien entre elles et la vraie main : celle qui est restee derriere un meuble la rejoint.
    cam::Vec3 solve(const hand::Hand& hand, const std::vector<Thing>& around, bool free, const cam::Vec3* eyes = nullptr);
    double pushed() const { return cam::length(offset_); }  // ecart entre la vraie main et celle affichee
    bool blocked() const { return blocked_; }
    // Main tenue a sa prise, montree la : une fois ouverte, elle repart d'ici, un peu en avant vers les yeux. Sinon, si le
    // corps a avance entre-temps, elle resterait coincee derriere l'echelle.
    void resume_from(cam::Vec3 shown) {
        const double size = cam::length(shown);
        shown_ = size > 0.1 ? cam::scale(shown, 1 - 0.07 / size) : shown;
        known_ = true;
    }
    void forget() { known_ = false; offset_ = {}; last_.clear(); blocked_ = false; clear_ = 0; }
private:
    struct Seen { unsigned key; cam::Mat4 back; };
    bool known_ = false, blocked_ = false, over_ = false;
    int clear_ = 0;              // images d'affilee ou la vraie main est en vue et libre ; au-dela de SEEN, elle est rejointe
    static constexpr int SEEN = 6;
    static constexpr double STRAY = 0.07;  // metres : une main plus proche glisse encore sur sa surface
    static constexpr double LOST = 0.22, OVER = 0.12;  // si loin de la vraie, elle est restee derriere un autre objet ; par ou elle la rejoint
    cam::Vec3 shown_, offset_;
    std::vector<Seen> last_;
};
}  // namespace solid
