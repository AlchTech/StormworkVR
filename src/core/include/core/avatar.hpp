// Corps visible du joueur. Le personnage du jeu a 62 cm de jambes pour 69 cm de tronc, et le genou 12 cm sous la hanche : plie, il se
// recroqueville. Le notre a les proportions d'un adulte et ne s'etire jamais : ici sa pose, dans figure.hpp son modele. Le buste ne suit que la
// tete, les bras que les mains, les pieds que la marche (footwork.hpp) ; du jeu ne viennent que le siege et le sol. Calcul pur, repere de la
// tete au repos.
#pragma once
#include "core/camera_math.hpp"
#include "core/hand.hpp"
#include "core/posture.hpp"
#include <vector>

namespace avatar {
// ---- Le personnage du jeu : son squelette, pour ses mains et la place de ses pieds. Gauche, droite partout ailleurs que dans cette liste.
enum Bone { ROOT, STOMACH, CHEST, HEAD, R_SHOULDER, R_ELBOW, R_HAND, R_FINGERS, R_FINGERS_2, L_SHOULDER, L_ELBOW, L_HAND, L_FINGERS, R_HIP, R_KNEE, R_FOOT, L_HIP, L_KNEE, L_FOOT, BONES };
// Articulations au repos, bras en croix, dans le repere du modele : droite vers -x, regard vers -z. Lues dans le fichier .anim du jeu.
struct Skeleton { cam::Vec3 at[BONES]; };
constexpr size_t VERTEX_BYTES = 52;
// Debut du fichier : taille des sommets, qui sert a le reconnaitre ; 0 si ce n'en est pas un.
unsigned vertex_bytes(const std::vector<unsigned char>& head);
bool read(const std::vector<unsigned char>& file, Skeleton& out);

// Ce qu'on lui prend. ground : sous ses semelles ; hips : milieu de ses hanches ; pelvis : leur orientation.
struct Theirs { double ground = 0; cam::Vec3 ankle[2], hips; cam::Mat4 foot[2], pelvis; };
// game : ses os tels que le jeu les anime. placed : modele -> tete au repos (contient un miroir).
Theirs theirs(const Skeleton& skeleton, const cam::Mat4 (&game)[BONES], const cam::Mat4& placed);

// ---- Un adulte de 1,54 m, taille que lui donne la camera du jeu : yeux a 1,44 m du sol (releve du 29/12). Proportions de Drillis et Contini (1966).
constexpr double TALL = 1.54, EYES = 0.936 * TALL, NAPE = 0.170, BEHIND = 0.135;  // du sol aux yeux ; des yeux a la base du cou, dessous et derriere : vues au casque, des epaules exactes paraissent trop pres
constexpr double HIPS = 0.530 * TALL, KNEES = 0.285 * TALL, ANKLES = 0.042 * TALL, TRUNK = EYES - NAPE - HIPS;  // du sol ; des hanches a la base du cou
constexpr double THIGH = HIPS - KNEES, SHIN = KNEES - ANKLES, HIP_OUT = 0.085, SHOULDER_OUT = 0.160, SHOULDER_DOWN = 0.040;
constexpr double UPPER_ARM = 0.310, FOREARM = 0.255;  // 8 % de plus que cette taille : les mains sont celles du joueur, plus grand

// Un pied : la place de sa cheville quand il est a plat (la hauteur ne compte pas), son cap ; puis comment il quitte le sol : talon leve sur la
// pointe, pointe levee sur le talon (radians), hauteur (metres).
struct Foot { cam::Vec3 at; double turned = 0, heel = 0, toes = 0, lift = 0; bool down = true; };
// Comment il se tient debout. under : le point du sol au-dessus duquel il est d'aplomb ; hips : cap du bassin ; sinks : de combien il descend en marchant.
struct Stand { bool known = false; Foot foot[2]; cam::Vec3 under; double hips = 0, sinks = 0; };

struct Wish {
    bool shown = false;
    cam::Mat4 head;                         // milieu des yeux, dans le repere de la tete au repos
    double turned = 0;                      // cap du buste dans ce repere, comme Pack
    bool hand[2] = {false, false};          // gauche, droite : connue
    cam::Mat4 wrist[2];                     // y vers le dos de la main, -z vers les doigts
    bool fingers = false;                   // montrer aussi ses mains, pliees comme les notres
    bool gloved[2] = {false, false};        // sauf celle-ci : notre gant est dessine a sa place
    bool pack = true;                       // le sac est sur le dos
    cam::Mat4 joints[2][hand::JOINT_COUNT];
    Posture posture = Posture::UNKNOWN;
    cam::Vec3 swims;                        // vitesse dans l'eau, metres par seconde
    double now = 0;                         // secondes : battement des jambes
    cam::Vec3 moved;                        // debout : de combien la vue a avance sur le pont depuis l'image d'avant
    double spun = 0;                        // et de combien ce pont a tourne autour d'elle, radians
    Stand stand;                            // ses pieds ; inconnus : joints sous lui
};
struct Arm { cam::Vec3 shoulder, elbow, wrist, pole, dorsal; };  // pole : cote du coude ; dorsal : le dessus de l'avant-bras, au poignet
struct Leg { cam::Vec3 hip, knee, ankle, pole; cam::Mat4 foot; double toes = 0; };  // toes : radians dont la pointe plie
struct Body {
    cam::Mat4 pelvis, chest, head;          // x a droite, y vers le haut, z derriere ; en leur milieu : hanches, base du cou, yeux
    double size = 1;                        // assis, le jeu place les yeux plus haut : tout le corps grandit d'autant, sans se deformer
    Arm arm[2];
    Leg leg[2];
};
Body pose(const Theirs& theirs, const Wish& wish);

// Debout. A un poste tenu debout, le jeu met les yeux un peu plus bas : tout le corps est plus petit d'autant.
double standing_size(Posture posture, double ground);
double lowered(double neck_height, double ground, double size);  // metres dont il s'est baisse
bool on_feet(const Theirs& theirs, Posture posture);

// Base du cou, au milieu des epaules : la tete tourne et s'incline au-dessus, la nuque en prend la moitie. turned : cap du buste.
cam::Vec3 nape(const cam::Mat4& head, double turned = 0);
// Bras de ce buste a cette main (repere comme Wish::wrist). wrist nul : il pend. out : 1 a droite, -1 a gauche. L'epaule avance un peu ; plus
// loin que le bras, il s'allonge d'un rien : la main est toujours au bout.
Arm reach(const cam::Mat4& chest, const cam::Mat4* wrist, double out, double size = 1);
// Le meme quand le jeu ne dessine pas le corps (carte ouverte, corps cache) : le buste d'apres la tete.
Arm guess(const cam::Mat4& head, double turned, const cam::Mat4& wrist, double out);
}
