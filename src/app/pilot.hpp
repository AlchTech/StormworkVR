// Essais sans joueur (DLL de simulation) : ordres lus dans pilote.txt, executes un par un dans le jeu.
//   clic X Y | touche CODE MS | regard DX DY | attendre MS | photo NOM | vr 0/1 | tete CAP HAUTEUR (degres)
//   piece X Y Z MS (le joueur se deplace dans sa piece, tete et mains, en cm : droite, haut, arriere)
//   visee 0/1 (la main dirige le personnage) | main CAP HAUTEUR (degres) | serrer 0/1 | perdre 0/1 (le casque ne voit plus la manette)
//   cote 0/1 (main gauche ou droite, pour les ordres suivants) | gachette 0/1 | molette CRANS
//   poignet DEGRES (rotation autour de la direction visee)
//   taper TEXTE (caracteres pour un champ du jeu) | entree (touche Entree du clavier VR) | tenir CODE 0/1 (touche gardee)
//   panneau 0 a 6, ou -1 (page du panneau VR, -1 le ferme) | reglage CLE VALEUR | conseil 0/1
//   stick DROITE AVANT (en %) | bouton menu/haut/bas/stick 0/1
//   mesure 0/1 (chaque image : ou l'on voit la barre, le personnage et la vue, dans mesure.csv ; et chaque demande de camera, dans appels.bin)
//   releve NOM (la pose du personnage du jeu et la notre, pour tools/mannequin.py : releve-NOM.txt)
//   ecran NOM (l'image de la fenetre du jeu, apres « vr 0 » celle que verrait un joueur sans casque : ecran-NOM.bmp)
//   marque NOM (nomme l'etape dans la boite noire, pour tests/parcours.py)
//   libre 0/1 (le mod ne touche plus au corps du personnage : voir ce que fait le jeu seul)
//   recul 0/1 (0 : pousser le corps sans rien rendre au bateau, le defaut du 25/12)
//   aveugle 0/1 (le mod ne voit plus les parois autour du corps : reste la reaction, core/recoil)
//   arriere (Windows dit au jeu qu'une autre fenetre passe devant, comme avec Alt+Tab)
//   silence | cadence IMAGES_PAR_SECONDE | fenetre LARGEUR HAUTEUR | quitter (voir quiet.hpp)
//   manette 0/1 (manette virtuelle au lieu du clavier)
//   reprendre (ouvre la derniere partie et attend qu'elle commence)
//   poser X Y Z (la main, en cm depuis les yeux : droite, haut, arriere)
//   glisser X Y Z MS (la meme main y va d'un geste continu, pendant que les ordres suivants s'executent)
//   tirer X Y Z MS (comme glisser, mais depuis la ou est la main)
//   pres NOM X Y Z (la main suit la piece dont le modele contient NOM, a cet ecart ; jusqu'au prochain « poser » ;
//     aussi « bord » : le rebord devant soi, « hancheD », « epauleG », « sac2 », « mur:Lights », « objet0.46 », « support » : un support vide, « tablette » ; « doigt » : le bout de l'index sur l'ecran de la tablette, a droite, en haut, devant)
#pragma once
#include "core/log.hpp"
#include "headset/headset.hpp"
#include <string>
#include <vector>

class Pilot {
public:
    explicit Pilot(std::wstring orders_file) : path_(std::move(orders_file)) {}
    void run(HWND window, Log log);
    SimulatedPose pose;  // lue par le casque simule
    bool vr = true;      // faux : laisser le jeu intact, pour comparer
    static constexpr int NO_PANEL = -2;
    int panel = NO_PANEL;  // page du panneau VR a ouvrir ; -1 : fermer
    bool enter = false;    // touche Entree du clavier VR
    bool listing = false;  // noter les elements de l'interface du jeu
    bool hint = false;     // montrer les conseils sans rien toucher
    std::string screen;    // nom de la copie d'ecran a faire
    std::string record;    // nom du releve de pose a ecrire
    std::string setting;   // « cle valeur » a appliquer
    struct Follow { std::string part; cam::Vec3 away; } follow[2];
    bool measure = false;  // noter chaque image dans mesure.csv
    bool aim = false;    // la main dirige le personnage, comme avec un vrai casque
    bool blind = false;  // ne pas voir les parois autour du corps
    bool recoils = true; // rendre au bateau l'elan donne au joueur
    bool idle = false;   // ne plus agir sur le corps du personnage
    std::string mark;    // etape en cours, notee dans la boite noire
private:
    std::wstring witness() const { return path_.substr(0, path_.find_last_of(L'\\') + 1) + L"son-coupe.txt"; }
    std::wstring path_;
    std::vector<std::string> orders_;
    size_t next_ = 0;
    ULONGLONG until_ = 0, key_until_ = 0;
    unsigned key_ = 0;
    int release_click_ = 0;
    struct Glide { cam::Vec3 from, to; ULONGLONG since = 0; int lasts = 0; } glide_[3];  // les mains, puis tout le joueur
    bool resuming_ = false;
    ULONGLONG played_since_ = 0, clicked_at_ = 0;
};
