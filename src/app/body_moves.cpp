#include "body_moves.hpp"
#include "core/carry_force.hpp"
#include "game/body.hpp"
#include "game/camera.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

using cam::Vec3;

namespace {
constexpr double FEET = 1.35, REACH = 0.45;               // metres sous les yeux : ou chercher ce qui nous porte
constexpr double SETTLES = 1.0;                           // secondes apres le dernier pas
constexpr double JOINS = 6, JOINED = 0.01, SHOVES = 0.6, HURRIES = 0.6;  // HURRIES, metres par seconde : en marchant, de combien il force l'allure pour la rejoindre. Les autres, par seconde ; metres ; metres par seconde, sinon le frottement du jeu l'arrete 4 cm trop tot : le corps rejoint la vue
Vec3 minus(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 plus(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 at(const cam::Mat4& m) { return {m.at(0, 3), m.at(1, 3), m.at(2, 3)}; }
}

// Le meme point du meme objet, dans la geometrie d'aujourd'hui. Des pieces jumelles ont la meme cle : la plus proche d'ou il etait.
bool BodyMoves::find(const std::vector<solid::Thing>& things, Point& p, bool anywhere) {
    double nearest = 0.8;
    bool found = false;
    const Vec3 was = p.point;
    for (const solid::Thing& t : things) if (t.key == p.key) {
        const Vec3 here = at(t.place * cam::pose(0, 0, 0, 1, p.local));
        if (const double d = anywhere ? 0 : cam::length(minus(here, was)); d < nearest) { nearest = d; p.point = here; p.place = t.place; p.at = {t.at[0], t.at[1], t.at[2]}; found = true; if (anywhere) break; }
    }
    return found;
}

// Ce qui nous porte : la prise si l'on tient quelque chose, sinon ce qu'il y a sous les pieds.
void BodyMoves::carried_by(const Input& in, const std::vector<solid::Thing>& things) {
    const auto world = [&](Vec3 p) { return plus(in.standing.at, game_camera::from_rest(plus(p, in.standing.lead))); };
    bool same = ride_.known && find(things, ride_, false);
    if (ledge_.known && (!same || ride_.key != ledge_.key || cam::length(minus(ride_.local, ledge_.local)) > 1e-6)) {
        static_cast<Point&>(ride_) = ledge_;
        same = false;
    } else if (!same && !ledge_.known) {
        const solid::Touch under = solid::touch(things, {0, -FEET, 0}, REACH);
        ride_.known = under.on && !under.loose && !under.soft;
        if (ride_.known) {  // le point de ce sol exactement sous les yeux : ailleurs, le tangage le leverait et l'abaisserait
            ride_.key = under.key;
            ride_.point = {0, under.point.y, 0};
            ride_.local = at(cam::rigid_inverse(under.thing->place) * cam::pose(0, 0, 0, 1, ride_.point));
            ride_.place = under.thing->place;
            ride_.at = {under.thing->at[0], under.thing->at[1], under.thing->at[2]};
        }
    } else if (!ledge_.known && std::hypot(ride_.point.x, ride_.point.z) > 0.6) {  // on a marche : reprendre sous les pieds, du meme objet ou d'un autre
        ride_.known = false;
    }
    ride_.same = same;
    if (ride_.known) follow_deck(same, in.standing.when);
    if (ride_.known) { ride_.world = world(ride_.point); support_.ride(ride_.world, in.standing.when, same); }
    // Debout, sans rien demander depuis un moment : la vitesse du corps est exactement celle du pont.
    // in.jump, et la vitesse verticale : a l'instant de l'envol l'image le montre encore debout, et l'elan du saut passerait pour celui du pont.
    if (in.walking || in.jump || std::abs(body_.y - base_.y) > 1.5 || author_ > BodyMotor::STAND || cam::length(in.stick) > 0 || in.standing.posture != Posture::FREE) moved_at_ = in.standing.when;
    if (in.standing.when - moved_at_ > 0.35) support_.stand(body_, in.standing.when);
    if (in.standing.posture == Posture::SWIMMING || in.standing.posture == Posture::LADDER) support_.leave();
    const Vec3 guess = support_.speed(in.standing.when);
    // Un vehicule bouge toujours un peu : sa vitesse exacte est dans la physique du jeu. La deviner d'apres les images, ou garder la derniere
    // connue, se trompait de 1,6 m/s une fois sur dix en marchant sur un bateau lance : on glissait sur le pont (partie du 28/12, 22 h 55).
    // La terre ferme, elle, est immobile : ne pas la prendre pour le bateau amarre a cote.
    Vec3 exact;
    const bool carried = ride_.known && in.standing.when - deck_.moved_at < 1 &&
        game_body::carried({std::remainder(ride_.world.x - in.standing.body.x, 1000), ride_.world.y - in.standing.body.y, std::remainder(ride_.world.z - in.standing.body.z, 1000)}, sure_ ? base_ : guess, exact);
    sure_ = carried;
    base_ = carried ? exact : guess;
}

// Le cap du pont, sans jamais sauter : on change parfois de planche, ou de repere, en marchant.
void BodyMoves::follow_deck(bool same, double now) {
    const auto axis = [&](int c) { return game_camera::from_rest({ride_.place.at(0, c), ride_.place.at(1, c), ride_.place.at(2, c)}); };
    if (same) {
        const Vec3 flat = axis(deck_.axis);
        const double heading = std::atan2(flat.x, flat.z), turn = std::remainder(heading - deck_.heading, 6.283185307179586);
        if (std::abs(turn) < 0.3) deck_.turned += turn;
        deck_.heading = heading;
        if (std::abs(std::remainder(ride_.at.x - deck_.at.x, 1000)) + std::abs(ride_.at.y - deck_.at.y) + std::abs(std::remainder(ride_.at.z - deck_.at.z, 1000)) > 5e-4) deck_.moved_at = now;
    } else {
        double most = -1;
        for (int c = 0; c < 3; ++c) if (const Vec3 a = axis(c); std::hypot(a.x, a.z) > most) { most = std::hypot(a.x, a.z); deck_.axis = c; deck_.heading = std::atan2(a.x, a.z); }
    }
    deck_.at = ride_.at;
}

Vec3 BodyMoves::on_deck(Vec3 rest) const {
    const Vec3 w = game_camera::from_rest(rest);
    const double c = std::cos(deck_.turned), s = std::sin(deck_.turned);
    return {c * w.x - s * w.z, 0, s * w.x + c * w.z};
}

Vec3 BodyMoves::off_deck(Vec3 deck) const {
    const double c = std::cos(deck_.turned), s = std::sin(deck_.turned);
    return game_camera::to_rest({c * deck.x + s * deck.z, 0, -s * deck.x + c * deck.z});
}

void BodyMoves::update(const Input& in, const std::vector<solid::Thing>& things, const Aiming::Output& aimed, Log log) {
    const double now = in.standing.when;
    const Vec3 eyes = at(in.head);
    game_body::Now here;
    if (!game_body::now(here)) { author_ = BodyMotor::NOBODY; return; }
    const Posture posture = here.posture;  // a l'instant meme : l'image, elle, a deux images de retard
    body_ = here.speed;

    // --- Les prises ---
    const bool climbing = aimed.on_ladder || aimed.climbing, swimming = posture == Posture::SWIMMING, floating = swimming || posture == Posture::AIRBORNE;
    Aboard::Input over;
    for (int i = 0; i < 2; ++i) {
        Grip& grip = grips_[i];
        const bool hangs = aimed.hanging[i] && !climbing;
        if (!hangs) { grip.on = false; continue; }
        if (!grip.on || cam::length(minus(grip.local, aimed.taken[i].local)) > 0.03) grip = {true, swimming, aimed.taken[i].local, in.hands[i].at};
        if (grip.wet) {
            const Vec3 gone = minus(in.hands[i].at, grip.from);
            if (-gone.y > over.drop) { over.drop = -gone.y; over.aside = std::hypot(gone.x, gone.z); }
        }
        if (!over.hanging || aimed.pull[i].y < over.pull.y) {
            over.pull = aimed.pull[i];
            if (!aboard_.on()) { ledge_.known = true; ledge_.key = aimed.taken[i].key; ledge_.local = aimed.taken[i].local; ledge_.point = aimed.taken[i].point; }
        }
        over.hanging = true;
        ++over.hands;
    }
    // Prise depuis l'eau : en emergeant contre la coque, le jeu se croit un instant debout, ou en l'air. C'est la meme montee.
    const bool wet = (grips_[0].on && grips_[0].wet) || (grips_[1].on && grips_[1].wet);
    if (!over.hanging && !aboard_.on()) ledge_.known = false;
    over.seen = ledge_.known && find(things, ledge_, false);

    carried_by(in, things);
    const Vec3 base = game_camera::to_rest(base_), body = game_camera::to_rest(body_), relative = minus(body, base);
    BodyMotor::Wish wishes[BodyMotor::AUTHORS];
    const auto clear = [&](Vec3 v) { return in.walls ? solid::beside(*in.walls, v, RADIUS) : v; };

    // --- Monter a bord ---
    if (over.seen) {
        over.edge = minus(ledge_.point, eyes);
        // Ce qui depasse juste derriere : plat-bord, marche. Une console, un siege sont plus haut : viser leur sommet faisait passer 60 cm trop haut.
        const double flat = (std::max)(0.05, std::hypot(over.edge.x, over.edge.z));
        double top = ledge_.point.y;
        for (double beyond : {0.04, 0.15, 0.30, 0.45}) {
            double height = 0;
            if (solid::floor_under(things, {ledge_.point.x + over.edge.x / flat * beyond, ledge_.point.y + 0.25, ledge_.point.z + over.edge.z / flat * beyond}, 0.35, height)) top = (std::max)(top, height);
        }
        over.edge.y = top - eyes.y;
    }
    over.now = now;
    over.afloat = floating || wet;
    over.allowed = (floating || posture == Posture::FREE) && !in.menu && !climbing;
    over.leave = in.leave;
    over.body = relative;
    const Aboard::Output boarding = aboard_.update(over);
    wishes[BodyMotor::ABOARD] = {boarding.on, boarding.speed, boarding.lifts};

    // --- Se tenir, se hisser, longer la coque ---
    Hoist::Input hold;
    hold.now = now;
    hold.free = over.allowed && !boarding.on;
    hold.afloat = swimming || wet;
    if (hold.afloat) hold.drop = over.drop, hold.above = eyes.y - ledge_.point.y;
    hold.slide = in.stick;
    hold.body = relative;
    for (int i = 0; i < 2; ++i) { hold.hanging[i] = aimed.hanging[i] && !climbing; hold.pull[i] = aimed.pull[i]; }
    if (hold.afloat && over.hanging) hold.off = solid::hull_off(things, eyes, over.seen ? minus(ledge_.point, eyes) : Vec3{0, 0, -1});
    const Hoist::Output held = hoist_.update(hold);
    wishes[BodyMotor::HANG] = {held.on, clear(held.speed), held.lifts};

    // --- Sauter ---
    Jump::Input leap;
    leap.now = now;
    leap.pressed = in.jump && !in.menu;
    leap.posture = posture;
    leap.body = relative;
    leap.height = here.at.y;
    leap.lift = base.y;
    leap.walk = in.walking ? game_camera::to_rest(in.walk) : Vec3{};
    const Jump::Output jumping = jump_.update(leap);
    wishes[BodyMotor::JUMP] = {jumping.on, clear(jumping.speed), true};

    // --- Nager ---
    Swim::Input stroke;
    stroke.now = now;
    stroke.in_water = swimming && !in.menu && !boarding.on;
    stroke.look = {-in.head.at(0, 2), -in.head.at(1, 2), -in.head.at(2, 2)};
    stroke.right = {in.head.at(0, 0), in.head.at(1, 0), in.head.at(2, 0)};
    stroke.kick_ahead = in.kick_ahead, stroke.kick_aside = in.kick_aside, stroke.rise = in.rise, stroke.sprint = in.sprint;
    under_ = swimming && in.standing.at.y < (under_ ? 0.20 : 0.05);  // les vagues montent et descendent
    stroke.under = under_;
    stroke.body = body;
    for (int i = 0; i < 2; ++i) { stroke.stroking[i] = in.hands[i].visible && !aimed.held[i]; stroke.at[i] = in.hands[i].at; stroke.palm[i] = in.hands[i].palm; }
    const Swim::Output strokes = swim_.update(stroke);
    for (int i = 0; i < 2; ++i) water_[i] = {strokes.feel[i].push, strokes.feel[i].flow, strokes.feel[i].enters, strokes.feel[i].leaves, strokes.plunge};
    if (const Vec3 add = strokes.add.y < -0.05 || stroke.under ? strokes.add : solid::along_hull(things, eyes, strokes.add); cam::length(add) > 0) wishes[BodyMotor::SWIM] = {true, plus(relative, add), true};

    // --- Marcher : le jeu ne sait que courir a 5 m/s ou marcher a 1, par a-coups. Le corps prend la vitesse exacte de la vue, et la
    // rejoint s'il s'en est ecarte ; a l'arret aussi : c'est lui qui vient sous elle, pas l'inverse ---
    const Vec3 ahead = game_camera::to_rest(in.ahead), pace = in.walking ? game_camera::to_rest(in.walk) : Vec3{};
    if (in.walking) walked_at_ = now;
    // A l'arret, un instant seulement : coince sur un boudin a 1 cm de la vue, le corps recevait 0,6 m/s sans fin. Ensuite, la vue vient a lui.
    if (posture == Posture::FREE && !in.menu && !climbing && (in.walking || (std::hypot(ahead.x, ahead.z) > JOINED && now - walked_at_ < SETTLES))) {
        const double joins = in.walking ? JOINS : (std::max)(JOINS, SHOVES / std::hypot(ahead.x, ahead.z));
        Vec3 joined{ahead.x * joins, 0, ahead.z * joins};
        if (const double size = cam::length(joined); in.walking && size > HURRIES) joined = cam::scale(joined, HURRIES / size);
        wishes[BodyMotor::WALK] = {true, clear(plus(pace, joined)), false};
    }

    // --- Se relever : le jeu refuse s'il est passe sous un banc, une console. Noter le chemin vers la ou il tenait debout : voir homeward ---
    unsigned keys = 0;
    bool low = false;
    const bool told = game_body::obeys(keys, low);
    if (!told || low) low_at_ = now;  // sous un obstacle, le jeu essaie de le relever et le rabaisse aussitot : ce n'est pas etre debout
    if (now - low_at_ > 0.4 || posture == Posture::SEATED || posture == Posture::SWIMMING || posture == Posture::LADDER) strayed_ = {}, jammed_since_ = 0;
    else if (told) {  // un instant sans savoir ce qui le porte n'efface pas le chemin
        const Vec3 gone = ride_.known ? on_deck(relative) : Vec3{};
        const double dt = (std::min)(0.1, (std::max)(0.0, now - before_)) * beat::FAST;
        strayed_ = {strayed_.x + gone.x * dt, 0, strayed_.z + gone.z * dt};
        jammed_since_ = in.low || in.menu ? 0 : jammed_since_ > 0 ? jammed_since_ : now;
    }

    // --- Rester ou l'on est : sans rien demander, le jeu laisse le corps glisser sur le pont ---
    const bool quiet = posture == Posture::FREE && in.standing.posture == Posture::FREE && !in.menu && !climbing && !over.hanging && !in.jump && ride_.known && now - moved_at_ > 0.35 && std::hypot(relative.x, relative.z) < 2;
    // Le point du pont, vu du corps (la vue revient peut-etre encore sur lui) et dans le repere du pont : vu des yeux, tourner sur soi-meme le
    // deplacait, et le corps etait pousse a 2,2 m/s pour rien.
    const Vec3 neck = cam::eyes_from_neck({0, 0, -1}), spot = on_deck({ride_.point.x + in.standing.lead.x + neck.x, ride_.point.y, ride_.point.z + in.standing.lead.z + neck.z});
    if (const Vec3 add = off_deck(stance_.update(quiet, spot, ride_.same, now)); quiet) wishes[BodyMotor::STAND] = {true, plus(relative, clear(add)), false};

    const BodyMotor::Output out = motor_.update(wishes, base, body, now - before_);
    before_ = now;
    const BodyMotor::Author was = author_;
    author_ = out.author;
    if (author_ != BodyMotor::NOBODY && !in.idle) {
        const Vec3 v = game_camera::from_rest(out.speed);
        // Le jeu retire un pas de pesanteur apres nous ; sauf dans l'eau, qui porte, et pendant un saut, ou elle est deja comptee.
        // Sur quoi il s'appuie : ses pieds, ou la prise. Rien dans l'eau. En l'air, un saut qui bute contre une cabine la pousserait aussi.
        game_body::Lean lean;
        lean.speed = base_;
        lean.feet = author_ < BodyMotor::HANG;
        if (!lean.feet) { const Vec3 held_at = plus(in.standing.at, game_camera::from_rest(plus(ledge_.point, in.standing.lead))); lean.from = {std::remainder(held_at.x - in.standing.body.x, 1000), held_at.y - in.standing.body.y, std::remainder(held_at.z - in.standing.body.z, 1000)}; }
        const bool leans = in.recoils && (lean.feet ? author_ != BodyMotor::SWIM : ledge_.known);
        game_body::push({v.x, v.y + (author_ != BodyMotor::SWIM && author_ != BodyMotor::JUMP ? CarryForce::WEIGHT : 0), v.z}, !out.lifts, leans ? &lean : nullptr);
    }
    if (author_ != was && (author_ >= BodyMotor::JUMP || was >= BodyMotor::JUMP)) {
        static const char* const names[] = {"personne", "tient sa place", "marche", "nage", "saut", "se tient", "monte a bord"};
        log((std::string("corps : ") + names[author_]).c_str());
    }
    if (swimming != wet_) log(swimming ? "corps : dans l'eau" : "corps : hors de l'eau");
    wet_ = swimming;
    drop_ = over.drop;
    tell(in, aimed, log);
}

// Ce que les exigences demandent de mesurer : chaque saut, et chaque prise dans l'eau.
void BodyMoves::tell(const Input& in, const Aiming::Output& aimed, Log log) {
    static const char* const postures[] = {"inconnue", "debout", "en l'air", "a la nage", "a l'echelle", "assis"};
    const double now = in.standing.when;
    char line[260];
    const auto here = [&] { return Vec3{std::remainder(in.standing.body.x - ride_.world.x, 1000), in.standing.body.y - ride_.world.y, std::remainder(in.standing.body.z - ride_.world.z, 1000)}; };
    if (in.jump && asked_ < 0 && !in.menu) { asked_ = now; leap_ = {false, now, in.standing.body.y, in.standing.body.y, ride_.point, ride_.local}; }
    if (asked_ > 0) {
        leap_.top = (std::max)(leap_.top, in.standing.body.y);
        leap_.on |= in.standing.posture == Posture::AIRBORNE;
        const bool landed = leap_.on && in.standing.posture != Posture::AIRBORNE;
        if (landed || now - asked_ > 1.6) {
            const Vec3 way = minus(ride_.point, leap_.start);
            const bool same = ride_.known && cam::length(minus(ride_.local, leap_.local)) < 1e-6;
            unsigned keys = 0;
            bool crouched = false;
            game_body::obeys(keys, crouched);
            std::snprintf(line, sizeof(line), "saut : %.2f m de haut, %.2f s, %.2f m a plat sur ce qui nous porte (%.1f m/s), posture %s%s, touches vues par le jeu %x", leap_.top - leap_.from, now - asked_, same ? std::hypot(way.x, way.z) : -1.0,
                          std::hypot(base_.x, base_.z), postures[int(in.standing.posture)], crouched ? ", accroupi" : "", keys);
            log(line);
            asked_ = in.jump ? 0 : -1;  // le bouton doit etre relache
        }
    } else if (!in.jump) asked_ = -1;
    // Vue du pont, sans rien demander : ce qui bouge est un defaut. Le corps, ou le calcul de la vue ?
    const bool quiet = in.standing.posture == Posture::FREE && now - moved_at_ > 0.5 && !in.jump && ride_.known && !aimed.hanging[0] && !aimed.hanging[1];
    const Vec3 trunk = on_deck(game_camera::to_rest(here())), neck = cam::eyes_from_neck({0, 0, -1}), spot = on_deck({ride_.point.x + neck.x, 0, ride_.point.z + neck.z});  // tourner sur soi-meme n'est pas glisser
    if (!quiet || !quiet_.on || cam::length(minus(quiet_.local, ride_.local)) > 1e-6) quiet_ = {quiet, false, now, spot, trunk, ride_.local};
    else if (const double gone = std::hypot(spot.x - quiet_.view.x, spot.z - quiet_.view.z); gone > 0.05 && !quiet_.told) {
        quiet_.told = true;
        std::snprintf(line, sizeof(line), "vue : a glisse seule de %.0f cm en %.1f s, dont le corps %.0f cm", gone * 100, now - quiet_.since, 100 * std::hypot(trunk.x - quiet_.body.x, trunk.z - quiet_.body.z));
        log(line);
    }
    if ((author_ == BodyMotor::HANG || author_ == BodyMotor::ABOARD) && now - traced_ > 0.25) {
        traced_ = now;
        const Vec3 v = game_camera::to_rest(minus(body_, base_)), b = game_camera::to_rest(base_);
        std::snprintf(line, sizeof(line), "corps : %s, vitesse (%.1f %.1f %.1f) sur un bateau a (%.1f %.1f %.1f), mains %d%d, tire (%.2f %.2f %.2f) (%.2f %.2f %.2f), mains descendues de %.2f m, yeux a %.2f m", author_ == BodyMotor::HANG ? "se tient" : "monte", v.x, v.y, v.z, b.x, b.y, b.z, aimed.hanging[0], aimed.hanging[1],
                      aimed.pull[0].x, aimed.pull[0].y, aimed.pull[0].z, aimed.pull[1].x, aimed.pull[1].y, aimed.pull[1].z, drop_, in.standing.at.y);
        log(line);
    }
}
