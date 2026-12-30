// Ce que l'on porte sur soi : un objet dans l'etui de chaque hanche, d'acces rapide, et le reste dans un sac a dos a huit compartiments. Main
// par-dessus l'epaule, comme dans la plupart des jeux VR : on attrape le sac par sa poignee, et il pend a cette main, ouvert vers soi, tant
// qu'elle le tient ; l'autre main y prend ou y range. Lache, il retourne sur le dos. Le grand objet du jeu (extincteur, fusil) se prend
// par-dessus l'epaule droite. Repere de la tete au repos ; une « case » est celle de l'inventaire du jeu. Calcul pur.
#pragma once
#include "core/camera_math.hpp"
#include "core/item_hands.hpp"

class Pack {
public:
    enum Where { NOWHERE, RIGHT_HIP, LEFT_HIP, BAG, BACK };
    static constexpr int LARGE = 0, SPACES = 8;               // la grande case du jeu ; autant de compartiments que de petites cases
    static constexpr double REACH = 0.115, STOW = 0.15;       // metres de la paume a une hanche : pour prendre, pour ranger ; plus loin, une main qui pend les frolerait sans cesse
    static constexpr double SPACE_REACH = 0.085, SHOULDER = 0.20;  // a un compartiment ; a une epaule, sans voir
    static constexpr double WIDE = 0.176, TALL = 0.212, DEEP = 0.085;  // le sac : demi-largeur, demi-hauteur, profondeur

    // left, right : les mains, nulles si on ne les voit pas.
    void follow(const cam::Mat4& head, const cam::Vec3* left, const cam::Vec3* right, double now);
    void face(double turned) { turned_ = turned; }             // recentrer : le buste est la
    // Range les nouveaux objets, oublie les poses. A chaque image, avant le reste. held : case tenue par chaque main, -1 : aucune.
    void sort(const Inventory& bag, const int (&held)[2]);
    void stow(int slot, Where where, int space = -1);         // la main vient de le laisser la ; space : dans ce compartiment

    // hand : la vraie main, meme si une cloison arrete celle qu'on montre.
    int under(cam::Vec3 hand, const Inventory& bag) const;    // case de l'objet a prendre ici, -1 : aucun
    Where over(cam::Vec3 hand, int slot) const;               // ou irait cet objet si la main s'ouvrait
    int space_at(cam::Vec3 hand) const;                       // le compartiment sous cette main, -1 : aucun, ou sac sur le dos
    bool calls_bag(cam::Vec3 hand, const Inventory& bag) const;  // derriere une epaule, sans grand objet a y prendre

    void take(int hand, double now) { bearer_ = hand; taken_at_ = now; }
    void put_back() { bearer_ = -1; }
    int bearer() const { return bearer_; }                    // la main qui tient le sac, -1 : il est sur le dos
    void carry(const cam::Mat4& grip, const cam::Vec3& eyes, double now);  // il suit cette main, ouvert vers les yeux
    double unfolded(double now) const;                        // de 0 a 1 : il s'ouvre

    int hip(int side) const { return hip_[side]; }            // case a cette hanche (0 droite, 1 gauche), -1 : vide
    int space(int index) const { return space_[index]; }      // case dans ce compartiment, -1 : vide
    void wish(int right, int left) { wish_[0] = right; wish_[1] = left; }  // objets preferes de chaque hanche, par numero ; 0 : aucun
    int wished(int side) const { return wish_[side]; }

    // Pour le dessin.
    cam::Mat4 body() const;                                   // depuis le cou a hauteur des yeux ; z derriere
    double turned() const { return turned_; }                 // cap du buste
    // Les etuis du corps visible (droit, gauche), voir figure::holster ; nul : pas de corps, sous le cou.
    void gird(const cam::Mat4* right, const cam::Mat4* left);
    const cam::Mat4& hip_seat(int side) const { return holster_[side]; }  // le bord de l'etui : x en travers, y vers le haut, z vers l'exterieur
    const cam::Mat4& bag_place() const { return bag_; }       // le sac tenu : son milieu ; x a droite, y vers la poignee, z vers les yeux
    static cam::Vec3 space_place(int index);                  // milieu du fond d'un compartiment, dans le repere du sac
    static cam::Vec3 space_half(int index);                   // sa demi-largeur, sa demi-hauteur
    cam::Mat4 space_seat(int index) const;
    // Place d'un modele du jeu : dans un etui, debout, le haut qui depasse ; dans un compartiment, a plat ; sur le dos, a sa taille.
    static cam::Mat4 lay_in_holster(const cam::Mat4& seat, cam::Vec3 lo, cam::Vec3 hi);
    static cam::Mat4 lay_in_space(const cam::Mat4& seat, int index, cam::Vec3 lo, cam::Vec3 hi);
    static cam::Mat4 lay_on_back(const cam::Mat4& seat, cam::Vec3 lo, cam::Vec3 hi);
    cam::Mat4 back_seat() const;                              // le grand objet, dans le dos
    cam::Vec3 shoulder(int side) const;                       // 0 droite, 1 gauche
private:
    cam::Vec3 out(cam::Vec3 p) const;
    int free_space() const;
    double turned_ = 0, last_ = 0, taken_at_ = 0, carried_at_ = -1, faces_ = 0;
    cam::Vec3 neck_;
    cam::Mat4 bag_, holster_[2];
    int bearer_ = -1;
    int hip_[2] = {-1, -1}, wish_[2] = {0, 0}, before_[Inventory::SLOTS] = {}, space_[SPACES] = {-1, -1, -1, -1, -1, -1, -1, -1};
    bool sorted_ = false, turns_ = false;
};
