// Casque reel, par OpenXR et SteamVR.
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_OPENGL
#define XR_NO_PROTOTYPES
#include "core/aside.hpp"
#include "headset/headset.hpp"
#include "openxr_hands.hpp"
#include "own_context.hpp"
#include <unknwn.h>
#include <tlhelp32.h>
#include <openxr/openxr_platform.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <future>
#include <stdexcept>
#include <string>
#include <vector>

#define XR_FUNCS(X) \
    X(xrDestroyInstance) X(xrGetSystem) X(xrGetOpenGLGraphicsRequirementsKHR) X(xrCreateSession) \
    X(xrDestroySession) X(xrPollEvent) X(xrBeginSession) X(xrEndSession) X(xrCreateReferenceSpace) \
    X(xrEnumerateSwapchainFormats) X(xrCreateSwapchain) X(xrEnumerateSwapchainImages) \
    X(xrAcquireSwapchainImage) X(xrWaitSwapchainImage) X(xrReleaseSwapchainImage) X(xrWaitFrame) \
    X(xrBeginFrame) X(xrEndFrame) X(xrLocateViews) X(xrLocateSpace) X(xrEnumerateViewConfigurationViews)


namespace {
#define DECLARE(name) PFN_##name name;
XR_FUNCS(DECLARE)
PFN_xrEnumerateDisplayRefreshRatesFB xrEnumerateDisplayRefreshRatesFB;
PFN_xrGetDisplayRefreshRateFB xrGetDisplayRefreshRateFB;
PFN_xrRequestDisplayRefreshRateFB xrRequestDisplayRefreshRateFB;
constexpr GLenum SRGB8_ALPHA8 = 0x8C43;

void check(XrResult result, const char* what) {
    if (XR_FAILED(result)) throw std::runtime_error(std::string(what) + " : erreur OpenXR " + std::to_string(result));
}

std::wstring steamvr_folder() {
    wchar_t steam[MAX_PATH]{};
    DWORD size = sizeof(steam);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, steam, &size))
        throw std::runtime_error("Steam introuvable");
    return std::wstring(steam) + L"/steamapps/common/SteamVR";
}

class OpenXrHeadset final : public Headset {
    struct Chain { XrSwapchain handle{}; std::vector<XrSwapchainImageOpenGLKHR> images; SIZE size{}; };
    OwnContext own_;
    XrInstance instance_{};
    XrSession session_{};
    XrSpace space_{}, room_{};    // room_ : son origine est au sol, si la zone de jeu est connue
    int left_ = 2;                // celle ou l'oeil gauche vient d'etre copie
    Chain chains_[4];             // un oeil en relief, l'autre ; puis l'ecran virtuel, large, pour l'un et l'autre
    XrFrameState frame_state_{XR_TYPE_FRAME_STATE}, waited_{XR_TYPE_FRAME_STATE};
    XrView eye_views_[2]{{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
    int width_ = 0, height_ = 0;
    int game_interval_ = 1;       // synchro verticale voulue par le jeu
    int paced_ = -1;
    bool connected_ = false, running_ = false;
    bool idle_ = false;           // casque pose : ne pas freiner le jeu
    std::future<XrResult> idle_wait_;
    int idle_failures_ = 0;       // erreurs de suite pendant la veille
    XrTime recentres_at_ = 0;     // des cet instant, l'espace du casque a une nouvelle origine
    ULONGLONG retry_at_ = 0;
    Aside closing_;               // fin de session precedente
    std::vector<float> refresh_rates_;  // vide : reglage indisponible

    // Le casque donne la cadence : la synchro verticale de l'ecran ne doit pas s'y ajouter.
    void pace(bool by_headset) {
        if (paced_ == int(by_headset)) return;
        paced_ = by_headset;
        if (auto set = reinterpret_cast<BOOL(APIENTRY*)(int)>(wglGetProcAddress("wglSwapIntervalEXT"))) set(by_headset ? 0 : game_interval_);
    }
    void end_empty() {
        const XrFrameEndInfo nothing{XR_TYPE_FRAME_END_INFO, nullptr, frame_state_.predictedDisplayTime, XR_ENVIRONMENT_BLEND_MODE_OPAQUE, 0, nullptr};
        check(xrEndFrame(session_, &nothing), "xrEndFrame");
    }

    void poll(Log log) {
        XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
        while (xrPollEvent(instance_, &event) == XR_SUCCESS) {
            if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                const auto state = reinterpret_cast<XrEventDataSessionStateChanged*>(&event)->state;
                if (state == XR_SESSION_STATE_READY) {
                    XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO, nullptr, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO};
                    check(xrBeginSession(session_, &begin), "xrBeginSession");
                    running_ = true;
                    log("session VR demarree");
                } else if (state == XR_SESSION_STATE_STOPPING) {
                    if (idle_wait_.valid() && idle_wait_.wait_for(std::chrono::seconds(2)) != std::future_status::ready) throw std::runtime_error("SteamVR ne repond plus");
                    check(xrEndSession(session_), "xrEndSession");
                    running_ = false;
                    log("session VR arretee");
                } else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) {
                    throw std::runtime_error("session VR perdue");
                }
            }
            if (event.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
                const auto& change = *reinterpret_cast<const XrEventDataReferenceSpaceChangePending*>(&event);
                if (change.referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL) recentres_at_ = change.changeTime;
            }
            event = {XR_TYPE_EVENT_DATA_BUFFER};
        }
    }

public:
    void prepare(HDC dc, int width, int height) override {
        width_ = width;
        height_ = height;
        if (auto read = reinterpret_cast<int(APIENTRY*)()>(wglGetProcAddress("wglGetSwapIntervalEXT"))) game_interval_ = read();
        own_.create(dc, width, height);
    }

    bool connected() const override { return connected_; }
    bool available() override {
        HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        PROCESSENTRY32W entry{sizeof(entry)};
        bool found = false;
        for (BOOL more = Process32FirstW(list, &entry); more && !found; more = Process32NextW(list, &entry)) found = !_wcsicmp(entry.szExeFile, L"vrcompositor.exe");
        CloseHandle(list);
        return found;
    }

    ImageSize image() const override { return connected_ ? ImageSize{width_, height_} : ImageSize{}; }
    void connect(HDC dc, int sharp, Log log) override {
        if (closing_.busy()) throw std::runtime_error("SteamVR ne repond plus a la session precedente ; relancez SteamVR, puis Ctrl+Tab");
        const std::wstring steamvr = steamvr_folder();
        // Pour ce processus seulement : utiliser SteamVR, sans toucher aux reglages Windows.
        SetEnvironmentVariableW(L"XR_RUNTIME_JSON", (steamvr + L"/steamxr_win64.json").c_str());
        HMODULE loader = LoadLibraryW((steamvr + L"/bin/win64/openxr_loader.dll").c_str());
        if (!loader) throw std::runtime_error("openxr_loader.dll introuvable");
        auto get = reinterpret_cast<PFN_xrGetInstanceProcAddr>(GetProcAddress(loader, "xrGetInstanceProcAddr"));
        if (!get) throw std::runtime_error("loader OpenXR invalide");
        PFN_xrCreateInstance create_instance{};
        check(get(XR_NULL_HANDLE, "xrCreateInstance", reinterpret_cast<PFN_xrVoidFunction*>(&create_instance)), "loader");
        PFN_xrEnumerateInstanceExtensionProperties list_extensions{};
        check(get(XR_NULL_HANDLE, "xrEnumerateInstanceExtensionProperties", reinterpret_cast<PFN_xrVoidFunction*>(&list_extensions)), "loader");
        uint32_t available_count = 0;
        list_extensions(nullptr, 0, &available_count, nullptr);
        std::vector<XrExtensionProperties> available(available_count, {XR_TYPE_EXTENSION_PROPERTIES});
        list_extensions(nullptr, available_count, &available_count, available.data());
        const auto offered = [&](const char* name) { for (const auto& e : available) if (!std::strcmp(e.extensionName, name)) return true; return false; };
        std::vector<const char*> extensions{XR_KHR_OPENGL_ENABLE_EXTENSION_NAME};
        const bool hand_tracking = offered(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
        if (hand_tracking) extensions.push_back(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
        const bool refresh = offered(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
        if (refresh) extensions.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
        XrInstanceCreateInfo instance_info{XR_TYPE_INSTANCE_CREATE_INFO};
        strcpy_s(instance_info.applicationInfo.applicationName, "StormworkVR");
        instance_info.applicationInfo.apiVersion = XR_API_VERSION_1_0;
        instance_info.enabledExtensionCount = uint32_t(extensions.size());
        instance_info.enabledExtensionNames = extensions.data();
        check(create_instance(&instance_info, &instance_), "xrCreateInstance");
    #define LOAD_XR(name) check(get(instance_, #name, reinterpret_cast<PFN_xrVoidFunction*>(&name)), #name);
        XR_FUNCS(LOAD_XR)
        refresh_rates_.clear();
        if (refresh) { LOAD_XR(xrEnumerateDisplayRefreshRatesFB) LOAD_XR(xrGetDisplayRefreshRateFB) LOAD_XR(xrRequestDisplayRefreshRateFB) }

        XrSystemGetInfo system_info{XR_TYPE_SYSTEM_GET_INFO, nullptr, XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY};
        XrSystemId system{};
        check(xrGetSystem(instance_, &system_info, &system), "xrGetSystem (casque relie a SteamVR ?)");
        XrGraphicsRequirementsOpenGLKHR requirements{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR};
        check(xrGetOpenGLGraphicsRequirementsKHR(instance_, system, &requirements), "exigences OpenGL");
        // La forme que ce casque recommande pour un oeil ; la finesse, elle, est celle du joueur.
        XrViewConfigurationView shapes[2] = {{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
        uint32_t eyes = 0;
        const bool shaped = XR_SUCCEEDED(xrEnumerateViewConfigurationViews(instance_, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &eyes, shapes)) && shapes[0].recommendedImageRectHeight;
        const ImageSize size = ImageSize::of(sharp, shaped ? double(shapes[0].recommendedImageRectWidth) / shapes[0].recommendedImageRectHeight : 0);
        width_ = size.width;
        height_ = size.height;
        const ImageSize flat = size.screen();
        own_.resize(dc, (std::max)(width_, flat.width), (std::max)(height_, flat.height));  // la profondeur sert aux deux formes
        OwnContext::Use use(dc, own_);
        XrGraphicsBindingOpenGLWin32KHR binding{XR_TYPE_GRAPHICS_BINDING_OPENGL_WIN32_KHR, nullptr, dc, own_.handle()};
        XrSessionCreateInfo session_info{XR_TYPE_SESSION_CREATE_INFO, &binding, 0, system};
        check(xrCreateSession(instance_, &session_info, &session_), "xrCreateSession");
        XrReferenceSpaceCreateInfo space_info{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        space_info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
        space_info.poseInReferenceSpace.orientation.w = 1;
        check(xrCreateReferenceSpace(session_, &space_info, &space_), "espace de reference");
        space_info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
        if (XR_FAILED(xrCreateReferenceSpace(session_, &space_info, &room_))) room_ = {};
        openxr_hands::create(get, instance_, session_, hand_tracking);
        if (refresh) {
            uint32_t rates = 0;
            xrEnumerateDisplayRefreshRatesFB(session_, 0, &rates, nullptr);
            refresh_rates_.resize(rates);
            if (XR_FAILED(xrEnumerateDisplayRefreshRatesFB(session_, rates, &rates, refresh_rates_.data()))) refresh_rates_.clear();
        }

        uint32_t count = 0;
        check(xrEnumerateSwapchainFormats(session_, 0, &count, nullptr), "formats");
        std::vector<int64_t> formats(count);
        check(xrEnumerateSwapchainFormats(session_, count, &count, formats.data()), "formats");
        int64_t chosen = formats.at(0);
        for (auto format : formats) if (format == SRGB8_ALPHA8) chosen = format;
        for (int i = 0; i < 4; ++i) {
            Chain& chain = chains_[i];
            chain.size = i < 2 ? SIZE{width_, height_} : SIZE{flat.width, flat.height};
            XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
            info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
            info.format = chosen;
            info.sampleCount = info.faceCount = info.arraySize = info.mipCount = 1;
            info.width = chain.size.cx;
            info.height = chain.size.cy;
            check(xrCreateSwapchain(session_, &info, &chain.handle), "xrCreateSwapchain");
            check(xrEnumerateSwapchainImages(chain.handle, 0, &count, nullptr), "images");
            chain.images.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR});
            check(xrEnumerateSwapchainImages(chain.handle, count, &count,
                  reinterpret_cast<XrSwapchainImageBaseHeader*>(chain.images.data())), "images");
        }
        connected_ = true;
        std::string line = "casque connecte, " + std::to_string(width_) + "x" + std::to_string(height_) + " par oeil ; frequences proposees :";
        for (float rate : refresh_rates_) line += " " + std::to_string(int(rate + 0.5f));
        log(line.c_str());
    }

    // Fait a part : SteamVR peut ne jamais repondre, par exemple casque endormi. Le jeu, lui, doit continuer.
    void disconnect(HDC dc) override {
        const bool something = session_ || instance_ || idle_wait_.valid();
        running_ = idle_ = connected_ = false;
        if (something && !closing_.busy()) {
            auto waiting = std::make_shared<std::future<XrResult>>(std::move(idle_wait_));
            closing_.run([waiting, dc, context = own_.handle(), session = session_, instance = instance_] {
                if (waiting->valid()) waiting->wait();
                wglMakeCurrent(dc, context);
                if (session) { openxr_hands::destroy(); xrDestroySession(session); }
                if (instance && xrDestroyInstance) xrDestroyInstance(instance);
                wglMakeCurrent(nullptr, nullptr);
            }, 2000);
        }
        idle_wait_ = {};
        session_ = {};
        instance_ = {};
        idle_failures_ = 0;
        for (Chain& chain : chains_) chain = {};
        pace(false);
    }

    bool begin(HDC dc, bool in_menu, Frame& frame, Log log) override {
        poll(log);
        if (!running_) return false;
        if (idle_) {
            // Casque pose : SteamVR ne rend la main que quelques fois par seconde, a chaque etape. Tout
            // faire a part, avec notre contexte OpenGL, pendant que le jeu continue a pleine vitesse.
            if (!idle_wait_.valid()) {
                if (GetTickCount64() < retry_at_) return false;
                waited_ = {XR_TYPE_FRAME_STATE};
                idle_wait_ = std::async(std::launch::async, [this, dc] {
                    wglMakeCurrent(dc, own_.handle());
                    XrResult result = xrWaitFrame(session_, nullptr, &waited_);
                    if (XR_SUCCEEDED(result)) result = xrBeginFrame(session_, nullptr);
                    const XrFrameEndInfo nothing{XR_TYPE_FRAME_END_INFO, nullptr, waited_.predictedDisplayTime, XR_ENVIRONMENT_BLEND_MODE_OPAQUE, 0, nullptr};
                    if (XR_SUCCEEDED(result)) result = xrEndFrame(session_, &nothing);
                    wglMakeCurrent(nullptr, nullptr);
                    return result;
                });
            }
            if (idle_wait_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
            const XrResult result = idle_wait_.get();
            if (XR_FAILED(result)) {  // casque endormi : SteamVR se trompe parfois ; reessayer pendant une minute
                if (++idle_failures_ == 1) log(("veille du casque : erreur OpenXR " + std::to_string(result) + ", nouvel essai chaque seconde").c_str());
                if (idle_failures_ > 60) check(result, "veille du casque");
                retry_at_ = GetTickCount64() + 1000;
                return false;
            }
            idle_failures_ = 0;
            if (!waited_.shouldRender) return false;
        }
        frame_state_ = {XR_TYPE_FRAME_STATE};
        check(xrWaitFrame(session_, nullptr, &frame_state_), "xrWaitFrame");
        check(xrBeginFrame(session_, nullptr), "xrBeginFrame");
        XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO, nullptr, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, frame_state_.predictedDisplayTime, space_};
        XrViewState state{XR_TYPE_VIEW_STATE};
        uint32_t count = 0;
        eye_views_[0] = eye_views_[1] = {XR_TYPE_VIEW};
        check(xrLocateViews(session_, &locate, &state, 2, &count, eye_views_), "xrLocateViews");
        const auto valid = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
        if ((state.viewStateFlags & valid) != valid) frame_state_.shouldRender = XR_FALSE;
        if (idle_ != !frame_state_.shouldRender) {
            idle_ = !frame_state_.shouldRender;
            log(idle_ ? "casque pose : jeu a l'ecran" : "casque porte : jeu en VR");
        }
        pace(!idle_);
        if (idle_) { end_empty(); return false; }
        for (int i = 0; i < 2; ++i) {
            const auto& q = eye_views_[i].pose.orientation;
            const auto& p = eye_views_[i].pose.position;
            const auto& f = eye_views_[i].fov;
            frame.eyes[i] = {{std::tan(f.angleLeft), std::tan(f.angleRight), std::tan(f.angleDown), std::tan(f.angleUp)}, cam::pose(q.x, q.y, q.z, q.w, {p.x, p.y, p.z})};
        }
        frame.recentred = recentres_at_ && frame_state_.predictedDisplayTime >= recentres_at_;
        if (frame.recentred) recentres_at_ = 0;
        XrSpaceLocation ground{XR_TYPE_SPACE_LOCATION};
        frame.floor_known = room_ && XR_SUCCEEDED(xrLocateSpace(room_, space_, frame_state_.predictedDisplayTime, &ground)) && (ground.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT);
        frame.floor = ground.pose.position.y;
        frame.hands = openxr_hands::read(session_, space_, frame_state_.predictedDisplayTime, frame.eyes[0].pose, in_menu, tracked_fingers);
        return true;
    }

    void over_window(HDC dc, const Overlay& overlay) override {
        if (closing_.busy()) return;  // la fin de session tient encore notre contexte
        OwnContext::Use use(dc, own_);
        own_.bind(OwnContext::DRAW, 0);
        const SIZE size = OwnContext::window_size(dc);
        glViewport(0, 0, size.cx, size.cy);
        overlay();
    }
    void take(HDC dc, int eye, Layer layer, const Overlay& overlay) override {
        OwnContext::Use use(dc, own_);
        Chain& chain = chains_[layer == SCENE ? eye : 2 + eye];
        if (!eye) left_ = int(&chain - chains_);
        uint32_t index = 0;
        check(xrAcquireSwapchainImage(chain.handle, nullptr, &index), "acquire");
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO, nullptr, XR_INFINITE_DURATION};
        check(xrWaitSwapchainImage(chain.handle, &wait), "wait");
        own_.copy_window_to(chain.images[index].image, OwnContext::window_size(dc), chain.size);
        overlay();
        if (!photo.empty()) own_.save(photo + (eye ? L"-droite.bmp" : L"-gauche.bmp"), chain.size, true);
        own_.bind(OwnContext::DRAW, 0);
        check(xrReleaseSwapchainImage(chain.handle, nullptr), "release");
    }

    void finish(HDC dc, Layer layer, const Board& board) override {
        photo.clear();
        OwnContext::Use use(dc, own_);
        XrCompositionLayerProjectionView projected[2]{};
        XrCompositionLayerProjection world{XR_TYPE_COMPOSITION_LAYER_PROJECTION, nullptr, 0, space_, 2, projected};
        XrCompositionLayerQuad screens[2] = {{XR_TYPE_COMPOSITION_LAYER_QUAD}, {XR_TYPE_COMPOSITION_LAYER_QUAD}};
        const XrCompositionLayerBaseHeader* shown[2] = {reinterpret_cast<const XrCompositionLayerBaseHeader*>(&screens[0]), reinterpret_cast<const XrCompositionLayerBaseHeader*>(&screens[1])};
        if (layer == SCENE) {
            for (int i = 0; i < 2; ++i)
                projected[i] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW, nullptr, eye_views_[i].pose, eye_views_[i].fov, {chains_[i].handle, {{0, 0}, {width_, height_}}, 0}};
            shown[0] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&world);
        } else for (int i = 0; i < 2; ++i) {  // menus, etabli, chargements
            const cam::Mat4& place = board.place;
            const double yaw = std::atan2(place.at(0, 2), place.at(2, 2));
            XrCompositionLayerQuad& screen = screens[i];
            screen.space = space_;
            screen.eyeVisibility = layer == SCREEN ? XR_EYE_VISIBILITY_BOTH : i ? XR_EYE_VISIBILITY_RIGHT : XR_EYE_VISIBILITY_LEFT;
            const Chain& from = chains_[layer == SCREEN ? left_ : 2 + i];  // l'oeil droit n'a pas pu etre dessine : la seule image de cette fois, jamais une surface vide
            screen.subImage = {from.handle, {{0, 0}, {from.size.cx, from.size.cy}}, 0};
            screen.pose.orientation = {0, float(std::sin(yaw / 2)), 0, float(std::cos(yaw / 2))};
            screen.pose.position = {float(place.at(0, 3)), float(place.at(1, 3)), float(place.at(2, 3))};
            screen.size = {float(SCREEN_WIDTH), float(SCREEN_WIDTH / board.shape)};
        }
        const XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO, nullptr, frame_state_.predictedDisplayTime, XR_ENVIRONMENT_BLEND_MODE_OPAQUE, layer == WINDOW ? 2u : 1u, shown};
        check(xrEndFrame(session_, &end), "xrEndFrame");
    }

    void vibrate(int hand, float strength, float hertz, float lasts) override { if (session_) openxr_hands::vibrate(session_, hand, strength, hertz, lasts); }
    double refresh_rate() override {
        float current = 0;
        return !refresh_rates_.empty() && XR_SUCCEEDED(xrGetDisplayRefreshRateFB(session_, &current)) ? current : 0;
    }
    void slow_down(double measured, Log log) override {
        const double current_rate = refresh_rate();
        float next = 0;
        for (float rate : refresh_rates_) if (rate < current_rate - 1 && rate >= 71 && rate > next) next = rate;
        if (!next) return;
        const XrResult result = xrRequestDisplayRefreshRateFB(session_, next);
        char line[120];
        std::snprintf(line, sizeof(line), "casque : %.0f Hz trop rapide (%.0f images/s), demande %.0f Hz : %s", current_rate, measured, next, XR_SUCCEEDED(result) ? "accepte" : "refuse");
        log(line);
    }
};
}  // namespace

std::unique_ptr<Headset> make_openxr_headset() { return std::make_unique<OpenXrHeadset>(); }
