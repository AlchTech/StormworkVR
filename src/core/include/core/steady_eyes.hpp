// D'ou regarde le joueur : un point fixe par rapport au corps du personnage. La camera du jeu, elle, est portee par une tete
// animee, qui tourne et se penche avec retard des que le regard change : s'y fier secouait la vue de 10 cm a chaque mouvement.
//
// Le jeu calcule toutes les 16 ms, et dessine entre ses deux derniers calculs. A chaque image il demande sa camera quatre
// fois : maintenant, entre les deux (celle qu'on voit), avant, puis maintenant. On part de celle qu'on voit, qui avance
// exactement comme le bateau dessine, et on n'en retire que le balancement de la tete : camera moins corps. La vitesse du
// bateau n'entre donc pas dans le resultat.
//
// Le corps se lit pendant que le jeu calcule sur un autre fil : il a parfois un pas d'avance, ou deux sur une machine chargee.
// Se tromper d'un pas ferait aller et venir la vue le long du chemin du bateau. Trois faits l'evitent : la tete ne quitte pas
// sa place d'un coup ; le corps n'est jamais en retard ; et il est parfois pile a l'heure. Sur une machine chargee c'est rare : une fois
// vu a l'heure, s'en souvenir. L'oublier en une seconde deplacait la vue d'un pas de bateau, 25 cm a 15 m/s, jusqu'a la moitie du temps (28/12).
// Quand le jeu assoit, releve ou deplace le personnage d'un bond, la vue glisse jusqu'a la nouvelle place. Calcul pur.
#pragma once
#include "core/beat.hpp"
#include "core/camera_math.hpp"
#include <algorithm>
#include <cmath>

class SteadyEyes {
public:
    struct Call {
        cam::Vec3 camera, forward;   // camera du jeu
        cam::Vec3 body;              // le corps, au dernier calcul
        cam::Vec3 up{0, 1, 0};       // le haut du corps : penche avec le bateau quand il est assis
        double yaw = 0;              // cap du joueur
        double now = 0;              // secondes
        cam::Vec3 speed;             // vitesse du corps d'apres la physique du jeu, par seconde
        double high = 0;             // a pied : hauteur des yeux au-dessus du corps, connue ; 0 : la relever sur la camera (assis, echelle)
    };
    struct View { cam::Vec3 at; bool drawn = false; };  // drawn : la camera de l'image
    static constexpr double JUMP = 0.10, REAPPEARS = 2.2;  // metres en un calcul : au-dela, il a ete deplace ; il est reapparu ailleurs
    static constexpr double THROWN = 0.35;                 // idem a pied : sauter en s'accroupissant fait deja 10 cm par calcul
    static constexpr int AHEADS = 4;                       // a pied : de zero a trois calculs d'avance pour le corps lu
    static constexpr double RARE = 0.10;                   // et ce que coute chaque calcul d'avance au-dela du premier : cela arrive, mais ne dure pas
    static constexpr double BOLTS = 0.12;                  // metres par calcul : plus vite, ce n'est pas un elan
    static constexpr double LATE = 0.02;                   // a pied, metres : ce que coute un calcul d'ecart avec l'horloge
    static constexpr double FORGETS = 0.97, AHEAD = 0.02;  // a pied : ce qu'il reste d'un doute a l'image suivante ; et ce que coute, en pas, de croire le corps en avance
    static constexpr double CHANGES = 0.3;                 // a pied, en pas : de combien une autre histoire doit etre plus plausible pour quitter celle qu'on suit
    static constexpr double STILL = 2e-4;                  // metres : une camera immobile bouge jusqu'a 60 microns, arrondis du jeu
    static constexpr double HABIT = 0.02;                  // ce que pese l'elan connu de la tete quand l'image ne tranche pas ; de 0 a 0,1, memes resultats
    static constexpr double SOFT = 4.2;                    // par seconde : raideur de la glissade, environ une seconde
    static constexpr double COUNTED = 0.05;                // metres : ce que vaut le compte des pas face a la place de la tete
    static constexpr int SETTLES = 45;                     // images apres un bond avant de croire la place de la tete a plat
    static constexpr double PATIENCE = 90;                 // images sans une seule lecture a l'heure
    static constexpr double LOOSE = 0.15, SINKS = 0.12;    // metres : ecart admis a plat et en hauteur avant de suivre la tete (accroupi, assis)
    static constexpr double STOOPS = 9;                    // par seconde : se baisser et se relever en une demi-seconde, 3 m/s au plus
    static constexpr double CROUCHES = 0.30;               // idem en hauteur, quand il regarde en bas ou de cote : l'animation l'avance et la baisse deja

    View see(const Call& c) {
        if (!known_ || c.now - group_ > 0.5) begin(c);
        // Premiere demande de l'image. Machine chargee : les quatre s'espacent parfois.
        if (c.now - group_ > 0.006 || (c.now - group_ > 0.002 && (calls_ >= 4 || alone_))) {
            alone_ = calls_ < 2;
            calls_ = 0;
            group_ = c.now;
            newest_ = c.camera;
            read_ = c.body;
            pace_ = scale(c.speed, beat::STEP);
        }
        ++calls_;
        if (calls_ == (alone_ ? 1 : 2)) {
            draw(c);
            return {shown_, true};
        }
        const cam::Vec3 back = near_zero(minus(camera_, c.camera));
        if (calls_ == 3 && cam::length(back) <= STILL) last_ = {};
        else if (calls_ == 3) {  // la camera d'avant, la vraie : la fraction de cette image est maintenant sure
            last_ = back;
            part_ = 1 - along(near_zero(minus(camera_, seen_)), last_);
            if (started_) { step_ = stride_ = last_; started_ = false; }       // premiere image : sa vitesse est deja la
            else if (several_ && !moved_) sway_ = minus(last_, step_);
        }
        return {eyes(c, calls_ == 3 ? sway_ : cam::Vec3{}), false};
    }
    void forget() { known_ = false; }
private:
    static cam::Vec3 minus(cam::Vec3 a, cam::Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    static cam::Vec3 plus(cam::Vec3 a, cam::Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    static cam::Vec3 scale(cam::Vec3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
    static cam::Vec3 near_zero(cam::Vec3 a) { return {std::remainder(a.x, 1000), a.y, std::remainder(a.z, 1000)}; }  // le jeu recentre son monde

    // Du corps aux yeux : le long du haut du corps, puis a plat dans le sens du joueur ; et les yeux devant le cou.
    cam::Vec3 place(const Call& c) const {
        const double s = std::sin(c.yaw), k = std::cos(c.yaw);
        const cam::Vec3 ahead = cam::eyes_from_neck({s, 0, k});
        return {c.up.x * high_ + k * right_ + s * front_ + ahead.x, c.up.y * high_ + ahead.y, c.up.z * high_ - s * right_ + k * front_ + ahead.z};
    }

    // Quelle part de « whole » fait « piece », de 0 a 1 ; et ce qui n'est pas dans sa direction.
    static double along(cam::Vec3 piece, cam::Vec3 whole) {
        const double size = cam::dot(whole, whole);
        return size > 1e-10 ? (std::min)(1.0, (std::max)(0.0, cam::dot(piece, whole) / size)) : 0;
    }
    static double beside(cam::Vec3 piece, cam::Vec3 whole) { return cam::length(minus(piece, scale(whole, along(piece, whole)))); }

    // Les yeux, depuis une camera du jeu prise quand il restait a la tete « turn » a faire pour etre ou elle est au dernier calcul.
    cam::Vec3 eyes(const Call& c, cam::Vec3 turn) const { return plus(plus(minus(c.camera, minus(head_, turn)), place(c)), rest_); }

    // Idem pour l'image. A pied, la hauteur vient du corps seul : la tete animee du jeu sursaute parfois de 11 cm, une image sur deux cents.
    cam::Vec3 posed(const Call& c, cam::Vec3 turn) const {
        cam::Vec3 at = eyes(c, turn);
        if (afoot_) at.y = camera_.y - head_.y - (1 - part_) * stepped_.y + place(c).y + rest_.y;
        return at;
    }

    void begin(const Call& c) {
        known_ = true;
        alone_ = moved_ = several_ = false;
        started_ = true;
        lead_ = 0;
        waited_ = 0;
        on_time_ = 0;
        paced_ = pace_ = scale(c.speed, beat::STEP);
        told_ = c.body;
        missed_ = 0;
        stepped_ = swung_ = {};
        patience_ = PATIENCE;
        settling_ = 0;
        stalled_ = 0;
        born_ = SETTLES;
        up_ = c.up;
        calls_ = 2;
        each_ = stride_ = rest_ = slide_ = step_ = sway_ = last_ = {};
        camera_ = seen_ = newest_ = c.camera;
        read_ = read_before_ = c.body;
        head_ = near_zero(minus(c.camera, c.body));
        for (Story& s : stories_) s = Story{head_};
        followed_ = 0;
        part_ = 1;
        group_ = drawn_at_ = c.now - 0.011;
        fit(c, 1e9);
        shown_ = eyes(c, {});
    }

    // La camera qu'on voit.
    void draw(const Call& c) {
        const double dt = c.now - drawn_at_, clock = dt / beat::EVERY, reached = part_ + stalled_ + clock, before = part_;
        const cam::Vec3 travelled = near_zero(minus(newest_, camera_)), back = near_zero(minus(newest_, c.camera));
        const cam::Vec3 gone = near_zero(minus(read_, read_before_));
        const bool fresh = cam::length(travelled) > STILL;
        drawn_at_ = c.now;
        camera_ = newest_;
        read_before_ = read_;
        seen_ = c.camera;
        if (cam::length(minus(c.up, up_)) > 0.03) {  // assis il penche avec le bateau, debout il se redresse d'un coup : y glisser aussi
            Call old = c;
            old.up = up_;
            rest_ = plus(rest_, minus(place(old), place(c)));
        }
        up_ = c.up;
        yaw_ = c.yaw;
        if (born_ > 0) --born_;
        double count = 0;
        bool jump = false, measured = false;
        cam::Vec3 turned;
        if (!fresh) {
            part_ = cam::length(last_) > STILL ? 1 - along(back, last_) : (std::min)(1.0, reached);
            lead_ += note(gone);
            stalled_ = part_ > 0.999 ? (std::min)(1.5, (std::max)(0.0, reached - 1)) : 0;  // le jeu cale : il rattrapera ce temps d'un coup
            // A pied, a l'arret, le corps a bouge et pas la camera : en se relevant pendant qu'on tombe, les deux se compensent. Des calculs ont
            // eu lieu. Sur un bateau en marche, au contraire, c'est qu'il n'y en a pas eu.
            if (afoot_ && reached >= 1 && cam::length(gone) > STILL && cam::length(step_) < 0.02) { missed_ += std::floor(reached); part_ = reached - std::floor(reached); stalled_ = 0; }
        } else {
            stalled_ = 0;

            // Teleporte (barre prise ou quittee) : le jeu ne dessine rien entre les deux places, la camera ne dit plus ou en est le
            // bateau. L'horloge seule le sait.
            const double leap_size = afoot_ ? THROWN : JUMP;
            const bool leapt = !alone_ && cam::length(back) < STILL && cam::length(minus(travelled, scale(step_, (std::max)(1.0, std::round(reached - 1))))) > leap_size;
            count = leapt ? (std::max)(1.0, std::floor(reached)) : afoot_ && !alone_ ? 0 : calculations(travelled, back, clock, reached);  // 0 : head_afoot le dira
            const cam::Vec3 was = head_, before_rest = rest_, found = afoot_ ? head_afoot(count, travelled, back, reached) : find_head(gone, travelled, count);
            const cam::Vec3 way = minus(travelled, minus(minus(found, was), minus(rest_, before_rest)));  // du corps ; ce qui vient d'etre rectifie ne compte pas
            const cam::Vec3 sudden = minus(way, scale(step_, count)), each = scale(way, 1 / count);
            if (cam::length(sudden) > REAPPEARS) { begin(c); return; }
            jump = cam::length(sudden) > leap_size * count;  // par calcul : un saut du personnage n'est pas un bond
            // Ou en est-on entre les deux derniers calculs ? S'il y en a eu plusieurs, l'avant-dernier est inconnu : un pas derriere,
            // plus le bond s'il vient d'avoir lieu.
            const cam::Vec3 usual = plus(step_, jump ? cam::Vec3{} : sway_), leap = plus(usual, minus(travelled, scale(usual, count)));
            if (alone_) part_ = 1;
            else if (leapt) part_ = (std::min)(1.0, (std::max)(0.0, reached - count));
            else if (count == 1) part_ = 1 - along(back, travelled);
            else if (jump && beside(back, leap) < beside(back, usual)) part_ = 1 - along(back, leap);
            else if (afoot_ && std::hypot(stepped_.x, stepped_.z) > 0.03) {
                part_ = 1 - along(back, last_step(back));
                turned = minus(back, scale(stepped_, 1 - part_));  // ce qui n'est pas le corps est la tete : cela se mesure
                measured = !jump;
            }
            else part_ = cam::length(usual) > 0.03 ? 1 - along(back, usual) : (std::min)(1.0, (std::max)(0.0, reached - count));
            if (!jump) step_ = plus(step_, scale(minus(each, step_), 1 - std::exp(-dt / 0.06)));
            else if (moved_ && cam::length(minus(each, each_)) < 0.03) step_ = each;  // deux fois le meme pas : c'est sa vitesse, pas un bond
            if (jump) { moved_ = true; sway_ = {}; }
            each_ = each;
            last_ = scale(travelled, 1 / count);
            several_ = count > 1;
        }
        // Ce qu'il lui restait a tourner. Plusieurs calculs d'un coup, bateau lent : tout ce qui n'est pas le bateau, c'est elle.
        const bool slow = several_ && cam::length(step_) < cam::length(sway_);
        const cam::Vec3 turn = measured ? turned : slow ? minus(back, scale(step_, 1 - part_)) : scale(sway_, 1 - part_);
        const cam::Vec3 expected = plus(shown_, plus(scale(step_, count + part_ - before), scale(slide_, dt)));
        // Deplace d'un bond : l'image continue du meme pas, et le chemin restant se fait en glissant.
        if (moved_) rest_ = plus(rest_, near_zero(minus(expected, posed(c, turn))));
        if (fresh && !jump) moved_ = false;
        fit(c, dt);
        // Rejoindre sa place comme au bout d'un ressort amorti : jamais de rupture de vitesse.
        for (int i = 0; i < 4; ++i) {
            const double h = dt / 4;
            slide_ = plus(slide_, scale(plus(scale(rest_, SOFT * SOFT), scale(slide_, 2 * SOFT)), -h));
            rest_ = plus(rest_, scale(slide_, h));
        }
        shown_ = posed(c, turn);
    }

    // A pied, plusieurs calculs depuis l'image d'avant : quel a ete le dernier pas de la camera ? Celui du corps est connu, et le chemin total de
    // la tete aussi, mais pas ce qu'elle en a fait au dernier calcul : elle bondit parfois de 11 cm en un seul. L'image est pile sur le vrai pas,
    // c'est ce qui le designe. Avant, on partageait ce chemin entre les calculs, et la vue sautait de 3 cm le temps d'une image.
    cam::Vec3 last_step(cam::Vec3 back) const {
        const double size = cam::length(swung_), habit = size > 1e-4 ? (std::min)(1.0, (std::max)(0.0, cam::dot(sway_, swung_) / (size * size))) : 0;
        cam::Vec3 best = stepped_;
        double least = 1e9;
        for (int i = 0; i <= 20; ++i) {
            const double share = i / 20.0;
            const cam::Vec3 tried = plus(stepped_, scale(swung_, share));
            if (const double doubt = beside(back, tried) + HABIT * size * std::abs(share - habit); doubt < least) { least = doubt; best = tried; }
        }
        return best;
    }

    // Combien de calculs le jeu a-t-il faits depuis l'image d'avant ? Le nombre qui s'accorde le mieux avec l'horloge et avec le
    // chemin parcouru, sachant ou l'image se trouve entre les deux derniers.
    double calculations(cam::Vec3 travelled, cam::Vec3 back, double clock, double reached) const {
        if (alone_) return (std::max)(1.0, std::round(clock));
        const cam::Vec3 usual = plus(step_, sway_);
        const double pace = cam::length(usual);
        double best = 1, least = 1e9;
        for (int n = 1; n <= 12; ++n) {
            if (n > 1 && std::abs(n - reached) > 2.5) continue;  // l'horloge borne le compte : un saut faisait croire a huit calculs d'un coup
            // Un seul : la camera d'avant est connue, l'image est pile sur le chemin. Sinon, un pas d'habitude derriere la derniere.
            if (n == 1 && beside(back, travelled) > STILL) continue;
            const double part = n == 1 ? 1 - along(back, travelled) : pace > 0.01 ? 1 - along(back, usual) : (std::min)(1.0, (std::max)(0.0, reached - n));
            const double late = std::abs(n + part - reached), off = pace > 0.01 ? (std::min)(1.0, (std::min)(cam::length(minus(travelled, scale(usual, n))), cam::length(minus(travelled, scale(step_, n)))) / pace) : 0;  // la tete continue son balancement, ou l'arrete
            if (const double doubt = (std::min)(late, 0.8) + off + (n == 1 ? 0 : 0.1); doubt < least) { least = doubt; best = n; }
        }
        return best;
    }

    // De combien de calculs le corps a-t-il avance ? Il ne porte pas le balancement de la tete : son pas se compte bien.
    double steps(cam::Vec3 gone) const {
        const double pace = cam::length(step_);
        return pace > 0.002 ? std::round(cam::dot(gone, step_) / (pace * pace)) : 0;
    }

    // Le corps a bouge depuis l'image d'avant : de combien de calculs, et de combien a chaque.
    double note(cam::Vec3 gone) {
        const double n = steps(gone);
        if (n >= 1 && cam::length(minus(gone, scale(step_, n))) < 0.03 * n) stride_ = scale(gone, 1 / n);
        else if (n >= 1) stride_ = step_;
        else if (cam::length(step_) <= 0.002) stride_ = step_;  // arrete, ou descendu : le pas d'avant ne vaut plus rien
        return n;
    }

    // Une histoire possible : ou est la tete par rapport au corps, son elan, le doute, les calculs faits depuis l'image d'avant, et le chemin du
    // corps pendant ses derniers calculs. least : la moindre avance qu'elle ait vue ; a zero, plus rien a lui reprocher. follows : elle prolonge
    // celle qu'on suivait.
    struct Story { cam::Vec3 head, sway; double doubt = 0, count = 1; cam::Vec3 past[AHEADS + 1]; int least = AHEADS; bool follows = true; };

    // Le chemin du corps pendant ses « e » derniers calculs, sur les « ran » faits depuis l'image d'avant : il part a sa vitesse d'alors,
    // finit a celle de maintenant, et tombe juste aux deux bouts. Au depart d'un saut, sa seule vitesse de maintenant trompait de 10 cm.
    // Plus loin que l'image d'avant, l'histoire « was » s'en souvient.
    cam::Vec3 since(int e, double ran, cam::Vec3 gone, const Story& was) const {
        if (e == 0) return {};
        if (e > ran) return plus(gone, was.past[(std::min)(int(AHEADS), e - int(ran))]);
        const double part = e / ran;
        return plus(scale(pace_, e), scale(minus(gone, scale(pace_, ran)), part * part));
    }

    // A pied, la physique du jeu donne la vitesse du corps : inutile de la deviner. En marchant, a chaque changement d'allure, la deviner
    // se trompait et la vue partait un metre devant le corps. Deux doutes : combien de calculs le jeu a-t-il faits depuis l'image d'avant,
    // et de combien le corps lu devance-t-il la camera, de zero a trois ? Tout se juge ensemble, en metres : l'horloge, le chemin du corps
    // a sa vraie vitesse, et la tete, qui ne change pas d'elan d'un coup. On suit une histoire par avance possible, et on croit la plus
    // plausible : une erreur se corrige des que la suite la contredit. count : le nombre de calculs s'il est connu, sinon 0 ; le rend.
    cam::Vec3 head_afoot(double& count, cam::Vec3 travelled, cam::Vec3 back, double reached) {
        const cam::Vec3 gone = near_zero(minus(read_, told_)), read = near_zero(minus(newest_, read_)), mean = scale(plus(pace_, paced_), 0.5), usual = plus(mean, sway_);
        const double pace = cam::length(pace_), known = count;
        Story next[AHEADS];
        for (Story& s : next) s.doubt = 1e9;
        for (double n = known > 0 ? known : 1; n <= (known > 0 ? known : 12); ++n) {
            double late = 0;
            if (known <= 0) {
                if (n > 1 && std::abs(n - reached) > 2.5) continue;
                // Un seul : la camera d'avant est connue, l'image est pile sur le chemin. Sinon, un pas d'habitude derriere la derniere.
                if (n == 1 && beside(back, travelled) > STILL) continue;
                const double part = n == 1 ? 1 - along(back, travelled) : cam::length(usual) > 0.03 ? 1 - along(back, usual) : (std::min)(1.0, (std::max)(0.0, reached - n));
                late = (std::min)(1.5, std::abs(n + part - reached)) * LATE;
            }
            const double all = n + missed_;
            for (int e = 0; e < AHEADS; ++e) for (const Story& was : stories_) {
                const double ran = all + e - double(&was - stories_);  // calculs faits par le corps depuis l'image d'avant
                if (ran < 0) continue;
                const cam::Vec3 path = ran > 0 ? plus(pace_, scale(mean, ran - 1)) : cam::Vec3{}, head = plus(read, since(e, ran, gone, was)), moves = scale(minus(head, was.head), 1 / all);
                const double doubt = was.doubt * FORGETS + late + cam::length(minus(gone, path)) + all * (std::min)(cam::length(minus(moves, was.sway)), cam::length(moves)) + pace * (AHEAD * (std::min)(e, was.least) + RARE * (std::max)(0, e - 1));
                // (La tete continue son mouvement, ou s'arrete net : la camera du jeu bondit parfois de 11 cm en un seul calcul.)
                // Plusieurs calculs d'un coup : on garde l'elan de la tete au dernier, pas sa moyenne.
                if (doubt >= next[e].doubt) continue;
                next[e] = {head, cam::length(moves) < BOLTS ? plus(moves, scale(minus(moves, was.sway), (all - 1) / (all + 1))) : cam::Vec3{}, doubt, n};
                for (int k = 1; k <= AHEADS; ++k) next[e].past[k] = since(k, ran, gone, was);
                next[e].least = (std::min)(e, was.least);
                next[e].follows = &was - stories_ == followed_;
            }
        }
        const Story* best = next;
        const auto weighed = [&](const Story& s) { return s.doubt + (s.follows ? 0 : CHANGES * pace); };
        for (const Story& s : next) if (weighed(s) < weighed(*best) - 1e-6) best = &s;
        const Story chosen = *best;
        for (int e = 0; e < AHEADS; ++e) { stories_[e] = next[e]; stories_[e].doubt -= chosen.doubt; }
        paced_ = pace_;
        told_ = read_;
        missed_ = 0;
        count = chosen.count;
        const int ahead = followed_ = int(best - next);
        stepped_ = ahead ? minus(chosen.past[ahead + 1], chosen.past[ahead]) : chosen.past[1];
        swung_ = minus(chosen.head, head_);
        sway_ = chosen.sway;
        return head_ = chosen.head;
    }

    // Ou est la tete par rapport au corps, au dernier calcul de la camera.
    cam::Vec3 find_head(cam::Vec3 gone, cam::Vec3 travelled, double count) {
        lead_ += note(gone) - count;  // le compte des pas : fiable, sauf erreur qu'il garderait
        const cam::Vec3 read = near_zero(minus(newest_, read_)), was = head_, guess = plus(was, sway_);
        const double pace = cam::length(stride_);
        if (cam::length(minus(travelled, scale(step_, count))) > 0.15 * count) {  // assis, releve, deplace : tout est a reprendre
            lead_ = 0;
            waited_ = 0;
            on_time_ = 0;
            settling_ = SETTLES;
            return head_ = read;
        }
        // De combien de pas etait-il en avance ? Ce qui laisse la tete au plus pres d'ou elle etait.
        cam::Vec3 head = read;
        double least = 1e9, chosen = 0;
        for (int lead = pace > 0.004 ? -2 : 0; lead <= (pace > 0.004 ? 3 : 0); ++lead) {
            const cam::Vec3 there = plus(read, scale(stride_, lead));
            if (const double d = cam::length(minus(there, guess)) + (lead == lead_ ? 0 : COUNTED); d < least - 1e-9) { least = d; head = there; chosen = lead; }
        }
        lead_ = chosen;
        if (cam::length(minus(head, was)) > 0.15 && ++waited_ < 4) return was;  // le corps vient de bondir, pas encore la camera
        if (waited_ >= 4) rest_ = plus(rest_, minus(head, was));
        else sway_ = scale(minus(head, was), 1 / count);
        waited_ = 0;
        // En retard ? C'est qu'on se trompait d'autant depuis le depart. Jamais a l'heure ? De meme, dans l'autre sens.
        fewest_ = on_time_++ ? (std::min)(fewest_, lead_) : lead_;
        double wrong = lead_ < 0 ? lead_ : 0;  // (bateau presque arrete : un pas ne compte pas)
        if (on_time_ > patience_) { if (fewest_ > 0) wrong = fewest_; on_time_ = 0; }
        if (wrong != 0 && std::hypot(stride_.x, stride_.z) > 0.04) {  // le chemin du bateau : un saut sur place n'en est pas un
            if (wrong < 0) patience_ = (std::min)(4 * PATIENCE, patience_ * 1.5);  // un jeu toujours en avance d'un pas : ne pas hesiter sans fin
            const cam::Vec3 shift = scale(stride_, -wrong), held = minus(head, was);
            head = plus(head, shift);
            lead_ -= wrong;
            on_time_ = 0;
            // Rectifiee, la tete revient ou elle etait : on ne se trompait pas avant, c'est ce mouvement qui etait faux. L'oublier. Le garder le
            // faisait recommencer a chaque image, et les yeux partaient a 1,35 m du corps, sur l'echelle, apres un vehicule (partie du 30/12).
            if (cam::length(plus(held, shift)) < cam::length(held)) sway_ = scale(plus(held, shift), 1 / count);
            else if (born_ > 0 && !afoot_) shift_neck(shift);  // sa place avait ete relevee avec la meme erreur : rien ne bouge
            else rest_ = plus(rest_, shift);   // y glisser
        }
        return head_ = head;
    }

    // Sa place habituelle, dans le sens du joueur, deplacee d'autant.
    void shift_neck(cam::Vec3 by) {
        const double s = std::sin(yaw_), k = std::cos(yaw_), right = k * by.x - s * by.z, front = s * by.x + k * by.z;
        right_ += right; mean_right_ += right;
        front_ += front; mean_front_ += front;
    }

    // Ou est le cou par rapport au corps. Il change quand on s'accroupit ou s'assoit ; le reste vient de l'animation, on l'ignore.
    void fit(const Call& c, double dt) {
        const cam::Vec3 swing = cam::eyes_from_neck(c.forward), neck = minus(head_, swing);
        const double s = std::sin(c.yaw), k = std::cos(c.yaw), high = cam::dot(neck, c.up);
        const cam::Vec3 flat = minus(neck, scale(c.up, high));
        const double right = k * flat.x - s * flat.z, front = s * flat.x + k * flat.z;
        const double part = dt > 100 ? 1 : 1 - std::exp(-dt / 0.10);  // sa place moyenne, sans le balancement
        mean_high_ += (high - mean_high_) * part;
        mean_right_ += (right - mean_right_) * part;
        mean_front_ += (front - mean_front_) * part;
        // A pied, les yeux sont poses sur le corps. La tete animee se penche, avance de 40 cm a la nage, revient : la suivre deplacait
        // le joueur tout seul, d'une douzaine de centimetres en une demi-seconde.
        const bool was_afoot = afoot_;
        afoot_ = c.high != 0;
        if (afoot_) {
            const double wanted = c.high - cam::eyes_from_neck({s, 0, k}).y;
            if (dt > 100) { high_ = wanted; right_ = front_ = stoops_ = 0; return; }
            if (!was_afoot) { for (Story& each : stories_) each = Story{head_}; followed_ = 0; paced_ = pace_; told_ = read_; const cam::Vec3 old = place(c); high_ = wanted; right_ = front_ = stoops_ = 0; rest_ = plus(rest_, minus(old, place(c))); }  // il se leve : y glisser
            for (int i = 0; i < 4; ++i) { const double h = (std::min)(0.05, dt) / 4; stoops_ += ((wanted - high_) * STOOPS * STOOPS - 2 * STOOPS * stoops_) * h; high_ += stoops_ * h; }
            away_ = c.now;
            seated_ = false;
            return;
        }
        if (dt > 100) { high_ = high; right_ = right; front_ = front; away_ = c.now; return; }
        // Regard baisse vers la ceinture, ou tourne vers la main : la tete avance de 15 cm, le corps non. La suivre decalait le joueur.
        const bool level = std::abs(c.forward.y) < 0.35 && c.forward.x * s + c.forward.z * k > 0.93 * std::hypot(c.forward.x, c.forward.z);
        const bool sank = std::abs(high - high_) > (level ? SINKS : CROUCHES), aside = level && std::hypot(right - right_, front - front_) > LOOSE;
        if (settling_ > 0) --settling_;
        if (settling_ == 1) seated_ = true;                               // assis ou releve : la nouvelle place a plat, une fois sure
        if (!sank && !(aside && cam::length(stride_) < 0.04)) away_ = c.now;  // passager : un mouvement de tete
        const bool lasts = c.now - away_ > 0.25;
        if (!lasts && !seated_) return;
        const cam::Vec3 old = place(c);
        if (lasts) high_ = mean_high_;
        if (seated_ || (lasts && settling_ == 0 && cam::length(stride_) < 0.04)) { right_ = mean_right_; front_ = mean_front_; }
        rest_ = plus(rest_, minus(old, place(c)));                        // y glisser, comme pour un bond
        seated_ = false;
        away_ = c.now;
    }

    bool known_ = false, afoot_ = false, alone_ = false, moved_ = false, several_ = false, started_ = false, seated_ = false;  // several_ : plusieurs calculs depuis l'image d'avant
    int calls_ = 0, waited_ = 0;
    double lead_ = 0;                                        // de combien de calculs le corps lu devance la camera
    double fewest_ = 0, patience_ = PATIENCE, on_time_ = 0;  // la moindre avance vue, en combien d'images, sur combien en juger
    int settling_ = 0, born_ = 0;                            // images restantes avant de se fier a la place de la tete ; depuis l'apparition
    double yaw_ = 0, stalled_ = 0;                           // stalled_ : calculs que le jeu a en retard sur l'horloge
    double group_ = 0, drawn_at_ = 0, away_ = 0, part_ = 1;  // part_ : ou en est l'image entre les deux derniers calculs
    cam::Vec3 newest_, read_, read_before_;  // camera et corps lus au debut de l'image, et de celle d'avant
    cam::Vec3 camera_, seen_, last_;         // camera au dernier calcul, celle de l'image, et le dernier pas de la camera
    cam::Vec3 head_, sway_;                  // de la camera au corps, et son changement a chaque calcul
    cam::Vec3 step_, each_, stride_;         // le pas du bateau a chaque calcul ; celui de l'image d'avant ; le dernier du corps lu
    cam::Vec3 up_;                           // le haut du corps dans l'image d'avant
    cam::Vec3 shown_;                        // les yeux dans la derniere image
    cam::Vec3 rest_, slide_;                 // ce qu'il reste a glisser, et a quelle vitesse
    cam::Vec3 pace_, paced_, told_;          // a pied : son pas a chaque calcul, maintenant et au dernier compte ; et le corps lu a ce compte
    Story stories_[AHEADS];  // si le corps lu a zero, un, deux ou trois calculs d'avance
    int followed_ = 0;       // celle qu'on croit
    cam::Vec3 stepped_, swung_;              // a pied : le pas du corps au dernier calcul de la camera ; et le chemin de la tete depuis l'image d'avant
    double missed_ = 0;                      // calculs faits sans que la camera bouge
    double stoops_ = 0;                      // vitesse a laquelle il se baisse
    double high_ = 0, right_ = 0, front_ = 0, mean_high_ = 0, mean_right_ = 0, mean_front_ = 0;
};
