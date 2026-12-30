// Casque imaginaire : verifie les images sans materiel, sur le faux jeu comme dans Stormworks.
#include "core/gestures.hpp"
#include "headset/headset.hpp"
#include "own_context.hpp"
#include <cmath>

namespace {
class SimulatedHeadset final : public Headset {
    std::wstring prefix_, picture_;
    SimulatedPose& pose_;
    OwnContext own_;
    unsigned frame_ = 0;

public:
    SimulatedHeadset(const std::wstring& prefix, SimulatedPose& pose) : prefix_(prefix), pose_(pose) {}
    void prepare(HDC dc, int width, int height) override { own_.create(dc, width, height); }
    ImageSize image() const override { return pose_.fits ? ImageSize::of(pose_.fits - 1, 0.925) : ImageSize{}; }
    void connect(HDC, int, Log) override {}
    void disconnect(HDC) override {}
    bool connected() const override { return true; }
    void slow_down(double, Log) override {}
    double refresh_rate() override { return 0; }

    bool begin(HDC, bool, Frame& frame, Log) override {
        // Tour a tour : de face, 30 degres a gauche, 20 vers le haut, 30 cm a droite ; ou pose demandee.
        const unsigned step = pose_.driven ? 4 : frame_ / 120 % 4;
        const double yaw = pose_.driven ? pose_.yaw : step == 1 ? 0.5236 : 0, pitch = pose_.driven ? pose_.pitch : step == 2 ? 0.349 : 0, shift = step == 3 ? 0.3 : 0;
        const cam::Mat4 head = cam::pose(0, std::sin(yaw / 2), 0, std::cos(yaw / 2), {shift + pose_.place.x, pose_.place.y, pose_.place.z}) * cam::pose(std::sin(pitch / 2), 0, 0, std::cos(pitch / 2), {});
        for (int i = 0; i < 2; ++i) {
            frame.eyes[i].fov = i ? cam::Fov{-0.839, 1.376, -1.428, 0.966} : cam::Fov{-1.376, 0.839, -1.428, 0.966};
            frame.eyes[i].pose = head * cam::pose(0, 0, 0, 1, {i ? 0.032 : -0.032, 0, 0});
            // Mains devant soi, manettes tenues normalement ; la droite vise l'interface.
            hand::Hand& hand = frame.hands[i];
            hand.visible = true;
            hand.grip = cam::pose(0.5, 0, 0, 0.866, {i ? 0.18 : -0.18, -0.22, -0.42});
            hand.aim = cam::pose(0.08, i ? 0.05 : -0.05, 0, 1, {i ? 0.18 : -0.18, -0.2, -0.47});
            hand.trigger = i ? 0.0f : 0.9f;
            hand.squeeze = i ? 0.9f : 0.1f;
            if (pose_.driven) {
                const SimulatedPose::Hand& p = pose_.hands[i];
                hand.trigger = p.trigger;
                hand.squeeze = p.squeeze;
                hand.stick_x = p.stick_x; hand.stick_y = p.stick_y;
                hand.menu = p.menu; hand.high = p.high; hand.low = p.low; hand.stick_click = p.stick_click;
                hand.aim = cam::pose(0, std::sin(p.yaw / 2), 0, std::cos(p.yaw / 2), {p.at.x + pose_.place.x, p.at.y + pose_.place.y, p.at.z + pose_.place.z}) *
                           cam::pose(std::sin(p.pitch / 2), 0, 0, std::cos(p.pitch / 2), {}) * cam::pose(0, 0, std::sin(p.wrist / 2), std::cos(p.wrist / 2), {});
                hand.grip = hand.aim * cam::pose(0.5, 0, 0, 0.866, {0, -0.02, 0.05});  // la main suit la direction visee
            }
            gestures::imagine_joints(hand, i == 0);
            if (pose_.driven && pose_.hands[i].lost) hand.visible = hand.has_joints = false;
        }
        ++frame_;
        picture_.clear();
        if (!pose_.photo.empty()) picture_ = pose_.photo;
        else if (!pose_.driven && frame_ % 120 == 60 && frame_ < 480 * 4) picture_ = std::to_wstring(frame_ / 120);
        pose_.photo.clear();
        return true;
    }
    void take(HDC dc, int eye, Layer layer, const Overlay& overlay) override {
        OwnContext::Use use(dc, own_);  // a chaque image, comme un vrai casque : sinon ce que les surcouches gardent manquerait
        own_.bind(OwnContext::DRAW, 0);
        const SIZE size = OwnContext::window_size(dc);
        glViewport(0, 0, size.cx, size.cy);
        overlay();
        if (!picture_.empty()) own_.save(prefix_ + L"-" + picture_ + (layer == SCREEN ? L"-ecran" : eye ? L"-droite" : L"-gauche") + L".bmp", size, false);
    }
    void over_window(HDC dc, const Overlay& overlay) override {
        OwnContext::Use use(dc, own_);
        own_.bind(OwnContext::DRAW, 0);
        const SIZE size = OwnContext::window_size(dc);
        glViewport(0, 0, size.cx, size.cy);
        overlay();
    }
    void finish(HDC, Layer, const Board&) override {}
};
}  // namespace

std::unique_ptr<Headset> make_simulated_headset(const std::wstring& prefix, SimulatedPose& pose) { return std::make_unique<SimulatedHeadset>(prefix, pose); }
