// StormworkVR.exe : le lanceur du joueur. Une petite fenetre avec le logo et l'etape en cours, qui se ferme seule. Rien a choisir : Ctrl+Tab, dans le
// jeu, passe de l'ecran a la VR. --apercu : voir la fenetre sans rien lancer.
#include "loader.hpp"
#include <windows.h>
#include <shlobj.h>
#include <wrl/client.h>
#include <string>
#include <thread>

namespace {
constexpr UINT STEP = WM_APP + 1, FINISHED = WM_APP + 2;
constexpr COLORREF TOP = RGB(10, 22, 38), BOTTOM = RGB(18, 62, 96), WHITE = RGB(255, 255, 255), ORANGE = RGB(255, 154, 46), SOFT = RGB(169, 196, 216), RED = RGB(255, 140, 120);
HICON logo = nullptr;
bool english = false;
const wchar_t* tell(const wchar_t* french, const wchar_t* other) { return english ? other : french; }
std::wstring step, advice;
constexpr int WORKING = -1;
int state = WORKING;  // ensuite : loader::Result
bool has_shortcut = false;
double scale = 1;
int px(double v) { return int(v * scale + 0.5); }

void write(HDC dc, const std::wstring& text, RECT area, int size, COLORREF color, int weight, UINT align, int* width = nullptr) {
    const HFONT font = CreateFontW(-px(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    const HGDIOBJ old = SelectObject(dc, font);
    SetTextColor(dc, color);
    if (width) { SIZE s{}; GetTextExtentPoint32W(dc, text.c_str(), int(text.size()), &s); *width = s.cx; }
    else DrawTextW(dc, text.c_str(), -1, &area, align | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(font);
}

RECT shortcut_box() { return {px(40), px(424), px(400), px(452)}; }
bool offers_shortcut(POINT p) { const RECT b = shortcut_box(); return !has_shortcut && state <= loader::LOADED && PtInRect(&b, p); }

std::wstring shortcut_file() {
    PWSTR desk = nullptr;
    std::wstring file;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desk))) file = std::wstring(desk) + L"\\StormworkVR.lnk";
    CoTaskMemFree(desk);
    return file;
}
bool make_shortcut() {
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    Microsoft::WRL::ComPtr<IShellLinkW> link;
    Microsoft::WRL::ComPtr<IPersistFile> file;
    const std::wstring at = shortcut_file();
    return !at.empty() && SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) && SUCCEEDED(link->SetPath(self)) &&
           SUCCEEDED(link->SetWorkingDirectory(loader::folder().c_str())) && SUCCEEDED(link.As(&file)) && SUCCEEDED(file->Save(at.c_str(), TRUE));
}

void paint(HWND window, HDC screen) {
    RECT all{};
    GetClientRect(window, &all);
    const HDC dc = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateCompatibleBitmap(screen, all.right, all.bottom);
    const HGDIOBJ old = SelectObject(dc, bitmap);
    const auto corner = [](LONG x, LONG y, COLORREF c) { return TRIVERTEX{x, y, COLOR16(GetRValue(c) * 256), COLOR16(GetGValue(c) * 256), COLOR16(GetBValue(c) * 256), 0}; };
    TRIVERTEX corners[2] = {corner(0, 0, TOP), corner(all.right, all.bottom, BOTTOM)};
    GRADIENT_RECT whole{0, 1};
    GradientFill(dc, corners, 2, &whole, 1, GRADIENT_FILL_RECT_V);
    SetBkMode(dc, TRANSPARENT);
    const int side = px(168), middle = all.right / 2;
    DrawIconEx(dc, middle - side / 2, px(34), logo, side, side, 0, nullptr, DI_NORMAL);
    int first = 0, second = 0;
    write(dc, L"Stormwork", {}, 38, WHITE, FW_BOLD, 0, &first);
    write(dc, L"VR", {}, 38, WHITE, FW_BOLD, 0, &second);
    const int left = middle - (first + second) / 2;
    write(dc, L"Stormwork", {left, px(216), left + first, px(268)}, 38, WHITE, FW_BOLD, DT_SINGLELINE);
    write(dc, L"VR", {left + first, px(216), left + first + second, px(268)}, 38, ORANGE, FW_BOLD, DT_SINGLELINE);
    POINT mouse{};
    GetCursorPos(&mouse);
    ScreenToClient(window, &mouse);
    write(dc, step, {px(24), px(282), all.right - px(24), px(330)}, 18, state > 0 ? RED : WHITE, FW_NORMAL, DT_CENTER | DT_WORDBREAK);
    write(dc, state > 0 ? tell(L"Cliquez pour fermer.", L"Click to close.") : advice, {px(24), px(338), all.right - px(24), px(386)}, 15, SOFT, FW_NORMAL, DT_CENTER | DT_WORDBREAK);
    if (!has_shortcut && state <= loader::LOADED) write(dc, tell(L"Mettre un raccourci sur le bureau", L"Put a shortcut on the desktop"), shortcut_box(), 14, offers_shortcut(mouse) ? WHITE : SOFT, FW_NORMAL, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (state == WORKING) {  // barre qui va et vient : le lancement par Steam n'a pas de pourcentage
        const int track = px(220), piece = px(64), t = int(GetTickCount64() / 6 % ULONGLONG(2 * (track - piece))), at = t < track - piece ? t : 2 * (track - piece) - t;
        const HBRUSH dark = CreateSolidBrush(RGB(30, 74, 108)), light = CreateSolidBrush(ORANGE);
        RECT bar{middle - track / 2, px(400), middle + track / 2, px(404)};
        FillRect(dc, &bar, dark);
        bar.left += at;
        bar.right = bar.left + piece;
        FillRect(dc, &bar, light);
        DeleteObject(dark);
        DeleteObject(light);
    }
    BitBlt(screen, 0, 0, all.right, all.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

LRESULT CALLBACK react(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_PAINT: { PAINTSTRUCT p; paint(window, BeginPaint(window, &p)); EndPaint(window, &p); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER: if (w == 2) DestroyWindow(window); else InvalidateRect(window, nullptr, FALSE); return 0;
    case STEP: { const auto* text = reinterpret_cast<std::wstring*>(l); step = *text; delete text; InvalidateRect(window, nullptr, FALSE); return 0; }
    case FINISHED:
        state = int(w);
        if (state == loader::LOADED) { advice = tell(L"La VR s'active seule d\u00e8s que SteamVR est pr\u00eat. Ctrl+Tab : \u00e9cran ou VR.", L"VR starts by itself once SteamVR is ready. Ctrl+Tab: screen or VR."); SetTimer(window, 2, 7000, nullptr); }
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        if (offers_shortcut({short(LOWORD(l)), short(HIWORD(l))})) has_shortcut = make_shortcut();
        else if (state >= 0) DestroyWindow(window);
        else { ReleaseCapture(); SendMessageW(window, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
        return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE) DestroyWindow(window); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window, message, w, l);
}
}  // namespace

int WINAPI wWinMain(HINSTANCE self, HINSTANCE, PWSTR arguments, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    scale = GetDpiForSystem() / 96.0;
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    english = loader::english();
    has_shortcut = GetFileAttributesW(shortcut_file().c_str()) != INVALID_FILE_ATTRIBUTES;
    logo = static_cast<HICON>(LoadImageW(self, MAKEINTRESOURCEW(1), IMAGE_ICON, 256, 256, 0));
    WNDCLASSEXW type{sizeof(type)};
    type.style = CS_DROPSHADOW;
    type.lpfnWndProc = react;
    type.hInstance = self;
    type.hIcon = static_cast<HICON>(LoadImageW(self, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    type.hIconSm = static_cast<HICON>(LoadImageW(self, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    type.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512) /* fleche */);
    type.lpszClassName = L"StormworkVR";
    RegisterClassExW(&type);
    const int width = px(440), height = px(462);
    const HWND window = CreateWindowExW(WS_EX_APPWINDOW, type.lpszClassName, L"StormworkVR", WS_POPUP, (GetSystemMetrics(SM_CXSCREEN) - width) / 2, (GetSystemMetrics(SM_CYSCREEN) - height) / 2, width, height, nullptr, nullptr, self, nullptr);
    SetWindowRgn(window, CreateRoundRectRgn(0, 0, width + 1, height + 1, px(36), px(36)), FALSE);
    const std::wstring asked = arguments;
    if (asked.find(L"--anglais") != std::wstring::npos) english = true;
    step = tell(L"Pr\u00e9paration\u2026", L"Getting ready\u2026");
    advice = tell(L"Mettez le casque et ouvrez SteamVR.", L"Put on your headset and open SteamVR.");
    if (asked.find(L"--apercu") != std::wstring::npos) SetWindowPos(window, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);  // controle visuel : rester derriere
    else {
        ShowWindow(window, SW_SHOWNORMAL);
        std::thread([window] {
            const auto result = loader::load(L"stormworks64.exe", L"swvr_hook.dll", true, [window](const wchar_t* text) { PostMessageW(window, STEP, 0, reinterpret_cast<LPARAM>(new std::wstring(text))); });
            PostMessageW(window, FINISHED, result, 0);
        }).detach();
    }
    SetTimer(window, 1, 30, nullptr);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
    return 0;
}
