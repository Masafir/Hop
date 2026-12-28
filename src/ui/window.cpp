// La fenêtre : ouverture, saisie, sélection, lancement.
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>

#include <algorithm>
#include <thread>
#include <utility>

#include "ui/app.h"

namespace hop::ui {

App* app;

namespace {

constexpr ULONGLONG kStale = 5 * 60 * 1000;  // l'index est refait à l'ouverture, au plus toutes les 5 minutes
constexpr size_t kMaxIcons = 400;
constexpr UINT_PTR kBlink = 1;
UINT taskbarCreated;

void Redraw() {
    InvalidateRect(app->hwnd, nullptr, FALSE);
}

void Resize() {
    SetWindowPos(app->hwnd, nullptr, 0, 0, Px(kWidth), Px(BarHeight()), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    Redraw();
}

void KeepSelectionVisible() {
    int last = std::max(0, static_cast<int>(app->results.size()) - kVisible);
    app->first = std::clamp(app->first, std::max(0, app->selected - kVisible + 1), app->selected);
    app->first = std::min(app->first, last);
}

// Nouvelle recherche : on repart du premier résultat.
void Search() {
    app->results = hop::Search(*app->catalog, app->usage, app->query);
    app->selected = app->first = 0;
    Resize();
}

// Même recherche, index plus récent : la ligne choisie reste la même, où qu'elle soit passée.
void UpdateResults() {
    std::wstring target;
    if (app->selected > 0 && app->selected < static_cast<int>(app->results.size()))
        target = app->results[app->selected].target;
    app->results = hop::Search(*app->catalog, app->usage, app->query);
    app->selected = 0;
    for (size_t i = 0; !target.empty() && i < app->results.size(); ++i)
        if (app->results[i].target == target)
            app->selected = static_cast<int>(i);
    KeepSelectionVisible();
    Resize();
}

void Select(int index) {
    int n = static_cast<int>(app->results.size());
    if (!n)
        return;
    app->selected = (index % n + n) % n;
    KeepSelectionVisible();
    Redraw();
}

void Hide() {
    KillTimer(app->hwnd, kBlink);
    if (GetCapture() == app->hwnd)
        ReleaseCapture();
    if (IsWindowVisible(app->hwnd))
        ShowWindow(app->hwnd, SW_HIDE);
}

void ResetCaret() {
    app->caretOn = true;
    UINT blink = GetCaretBlinkTime();
    if (IsWindowVisible(app->hwnd) && blink && blink != INFINITE)
        SetTimer(app->hwnd, kBlink, blink, nullptr);
    Redraw();
}

void Copy(const std::wstring& text) {
    if (!OpenClipboard(app->hwnd))
        return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        void* p = GlobalLock(mem);
        if (p) {
            memcpy(p, text.c_str(), bytes);
            GlobalUnlock(mem);
        }
        if (!p || !SetClipboardData(CF_UNICODETEXT, mem))
            GlobalFree(mem);
    }
    CloseClipboard();
}

// Ajoute ou retire le favori choisi ; la barre reste ouverte.
void Pin() {
    if (app->selected >= static_cast<int>(app->results.size()))
        return;
    auto& e = app->results[app->selected];
    if (e.kind == Kind::Calc || e.kind == Kind::Web)
        return;
    e.favorite = ToggleFavorite(e);
    Redraw();
    Reindex();
}

void Activate(Act how) {
    if (how == Act::Settings) {
        Hide();
        OpenSettings();
        return;
    }
    if (how == Act::Pin) {
        Pin();
        return;
    }
    if (app->selected >= static_cast<int>(app->results.size()))
        return;
    Entry e = app->results[app->selected];
    if ((how == Act::Reveal && PathOf(e).empty()) || (how == Act::Admin && !CanElevate(e)))
        return;  // sans objet pour cet élément : la barre reste ouverte
    if (e.kind == Kind::Calc)
        Copy(e.target);
    else if (e.target == L"hop:settings" && how == Act::Open) {
        Hide();
        OpenSettings();
        return;
    } else {
        if (how != Act::Reveal)
            app->usage.Record(app->query, e);
        AllowSetForegroundWindow(ASFW_ANY);
        std::thread([e = std::move(e), how] {
            bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
            Launch(e, how == Act::Admin ? How::Admin : how == Act::Reveal ? How::Reveal : How::Open);
            if (com)
                CoUninitialize();
        }).detach();
    }
    Hide();
}

void DeletePreviousWord(HWND edit) {
    DWORD a = 0, b = 0;
    SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&a), reinterpret_cast<LPARAM>(&b));
    a = std::min<DWORD>(a, static_cast<DWORD>(app->query.size()));
    if (a == b) {
        while (a && app->query[a - 1] == L' ')
            --a;
        while (a && app->query[a - 1] != L' ')
            --a;
        SendMessageW(edit, EM_SETSEL, a, b);
    }
    SendMessageW(edit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L""));
}

LRESULT CALLBACK EditProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    int n = static_cast<int>(app->results.size());
    if (m == WM_KEYDOWN) {
        bool ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
        switch (w) {
        case VK_DOWN: Select(app->selected + 1); return 0;
        case VK_UP: Select(app->selected - 1); return 0;
        case VK_TAB: Select(app->selected + (shift ? -1 : 1)); return 0;
        case VK_NEXT: Select(std::min(app->selected + kVisible, n - 1)); return 0;
        case VK_PRIOR: Select(std::max(app->selected - kVisible, 0)); return 0;
        case VK_RETURN:
            if (!(l & (1 << 30)))  // pas de lancements en rafale si la touche reste enfoncée
                Activate(ctrl && shift ? Act::Admin : ctrl ? Act::Reveal : Act::Open);
            return 0;
        case VK_ESCAPE: Hide(); return 0;
        case 'D':
            if (ctrl && !(l & (1 << 30)))
                Pin();
            break;
        case VK_OEM_COMMA:
            if (ctrl)
                Activate(Act::Settings);
            break;
        }
    }
    if (m == WM_CHAR) {
        if (w == VK_RETURN || w == VK_ESCAPE || w == VK_TAB || w == L'\n' || w == 4 /* Ctrl+D */)
            return 0;
        if (w == 127) {  // Ctrl+Retour arrière
            DeletePreviousWord(h);
            return 0;
        }
    }
    if (m == WM_SYSKEYDOWN && w == VK_F4) {
        Hide();
        return 0;
    }
    LRESULT r = DefSubclassProc(h, m, w, l);
    if (m == WM_KEYDOWN || m == WM_CHAR || m == EM_SETSEL)
        ResetCaret();
    return r;
}

int RowAt(LPARAM l) {
    float y = Dip(GET_Y_LPARAM(l)) - kBar - kPad;
    int row = y < 0 ? -1 : static_cast<int>(y / kRow);
    return row >= 0 && row < Shown() ? app->first + row : -1;
}

std::optional<Act> ButtonAt(LPARAM l) {
    float x = Dip(GET_X_LPARAM(l)), y = Dip(GET_Y_LPARAM(l));
    for (auto& b : app->buttons)
        if (x >= b.area.left && x < b.area.right && y >= b.area.top && y < b.area.bottom)
            return b.how;
    return {};
}

void SetHot(std::optional<Act> hot) {
    if (app->hot != hot) {
        app->hot = hot;
        Redraw();
    }
}

void MouseMove(LPARAM l) {
    if (app->dragAnchor >= 0) {
        SendMessageW(app->edit, EM_SETSEL, app->dragAnchor, TextIndexAt(Dip(GET_X_LPARAM(l))));
        return;
    }
    POINT p;
    GetCursorPos(&p);  // ignore le faux mouvement envoyé quand la fenêtre apparaît sous le curseur
    if (p.x == app->lastMouse.x && p.y == app->lastMouse.y)
        return;
    app->lastMouse = p;
    if (int row = RowAt(l); row >= 0 && row != app->selected) {
        app->selected = row;
        Redraw();
        UpdateWindow(app->hwnd);  // les boutons passent sur la nouvelle ligne avant d'être cherchés
    }
    SetHot(ButtonAt(l));
    TRACKMOUSEEVENT leave{sizeof(leave), TME_LEAVE, app->hwnd, 0};
    TrackMouseEvent(&leave);
}

LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (taskbarCreated && m == taskbarCreated) {
        AddTray();
        return 0;
    }
    switch (m) {
    case WM_HOTKEY: {
        QUERY_USER_NOTIFICATION_STATE state;
        if (SUCCEEDED(SHQueryUserNotificationState(&state)) && state == QUNS_RUNNING_D3D_FULL_SCREEN)
            return 0;  // jeu en plein écran exclusif : ne pas le minimiser
        IsWindowVisible(h) ? Hide() : Show();
        return 0;
    }
    case kShow: Show(); return 0;
    case kNewVersion:
        Redraw();
        RefreshSettings(false);
        return 0;
    case kSettings: OpenSettings(); return 0;
    case kTray:
        if (l == WM_LBUTTONUP)
            Show();
        else if (l == WM_RBUTTONUP)
            TrayMenu();
        return 0;
    case kScanned:
        if (w == 2) {
            app->scanning = false;
            if (std::exchange(app->rescan, false))
                Scan();
            Reindex();
        } else {
            app->scanPermille = std::min<int>(LOWORD(l), 1000);
            app->scanDrive = static_cast<wchar_t>(HIWORD(l));
            if (w && IsWindowVisible(h))
                Reindex();  // les nouveaux programmes apparaissent au fur et à mesure
        }
        if (IsWindowVisible(h))
            Redraw();
        RefreshSettings(w != 0);
        return 0;
    case kCatalogReady:
        if (auto c = TakeCatalog()) {
            app->catalog = std::move(c);
            app->indexed = GetTickCount64();
            if (IsWindowVisible(h))
                UpdateResults();
            RefreshSettings(true);
        }
        return 0;
    case kIconReady: {
        std::wstring path;
        std::vector<uint32_t> square;
        while (TakeIcon(path, square))
            AddIcon(path, square), AddSettingsIcon(path, square);
        Redraw();
        return 0;
    }
    case WM_TIMER:
        app->caretOn = !app->caretOn;
        Redraw();
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE)
            Hide();
        else
            SetFocus(app->edit);
        return 0;
    case WM_COMMAND:
        if (HIWORD(w) == EN_CHANGE && reinterpret_cast<HWND>(l) == app->edit) {
            std::wstring s(GetWindowTextLengthW(app->edit) + 1, 0);
            s.resize(GetWindowTextW(app->edit, s.data(), static_cast<int>(s.size())));
            app->query = std::move(s);
            Search();
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            LPARAM at = MAKELPARAM(p.x, p.y);
            SetCursor(LoadCursorW(nullptr, ButtonAt(at) ? IDC_HAND : Dip(p.y) < kBar ? IDC_IBEAM : RowAt(at) >= 0 ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE: MouseMove(l); return 0;
    case WM_MOUSELEAVE: SetHot({}); return 0;
    case WM_LBUTTONDOWN:
        if (Dip(GET_Y_LPARAM(l)) < kBar && !ButtonAt(l)) {
            app->dragAnchor = TextIndexAt(Dip(GET_X_LPARAM(l)));
            SendMessageW(app->edit, EM_SETSEL, app->dragAnchor, app->dragAnchor);
            SetCapture(h);
        }
        return 0;
    case WM_LBUTTONDBLCLK:
        if (Dip(GET_Y_LPARAM(l)) < kBar)
            SendMessageW(app->edit, EM_SETSEL, 0, -1);
        return 0;
    case WM_CAPTURECHANGED: app->dragAnchor = -1; return 0;
    case WM_LBUTTONUP:
        if (app->dragAnchor >= 0)
            ReleaseCapture();
        else if (auto how = ButtonAt(l))
            Activate(*how);
        else if (int row = RowAt(l); row >= 0) {
            app->selected = row;
            Activate(GetKeyState(VK_CONTROL) < 0 ? Act::Reveal : Act::Open);
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (int n = static_cast<int>(app->results.size()))
            Select(std::clamp(app->selected + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? -1 : 1), 0, n - 1));
        return 0;
    case WM_SIZE:
        if (app->target)
            app->target->Resize(D2D1::SizeU(LOWORD(l), HIWORD(l)));
        return 0;
    case WM_DPICHANGED: return 0;  // Show() calcule taille et position pour l'écran visé
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: Paint(); return 0;
    case WM_CLOSE: Hide(); return 0;
    case WM_DESTROY:
        RemoveTray();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

}  // namespace

void Show() {
    if (IsWindowVisible(app->hwnd)) {
        SetForegroundWindow(app->hwnd);
        return;
    }
    POINT p;
    GetCursorPos(&p);
    HMONITOR monitor = MonitorFromPoint(p, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    UINT dpi = 96, same = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &same);
    if (dpi != app->dpi) {
        app->dpi = dpi;
        SetTargetDpi();
    }
    if (app->icons.size() > kMaxIcons)
        app->icons.clear();
    RECT w = mi.rcWork;
    int x = w.left + (w.right - w.left - Px(kWidth)) / 2, y = w.top + (w.bottom - w.top) / 5;
    ApplyTheme({x, y, x + Px(kWidth), std::min<LONG>(w.bottom, y + Px(kBar + kVisible * kRow))});
    SetWindowPos(app->hwnd, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowTextW(app->edit, L"");
    app->query.clear();
    app->textScroll = 0;
    app->hot.reset();
    app->lastMouse = p;
    Search();
    // Masquée par DWM le temps du premier dessin : on ne voit jamais l'ancien contenu.
    BOOL cloak = TRUE;
    DwmSetWindowAttribute(app->hwnd, DWMWA_CLOAK, &cloak, sizeof(cloak));
    ShowWindow(app->hwnd, SW_SHOW);
    UpdateWindow(app->hwnd);
    cloak = FALSE;
    DwmSetWindowAttribute(app->hwnd, DWMWA_CLOAK, &cloak, sizeof(cloak));
    SetForegroundWindow(app->hwnd);
    SetFocus(app->edit);
    ResetCaret();
    if (GetTickCount64() - app->indexed > kStale)
        Reindex();
}

int Run(bool show, bool settings) {
    static App state;
    app = &state;
    if (!InitRender())
        return 1;
    state.usage.Load();

    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{sizeof(wc)};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = Proc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    HWND h = state.hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClass, L"Hop", WS_POPUP, 0, 0, 720, 68,
                                          nullptr, nullptr, inst, nullptr);
    if (!h)
        return 1;
    DWORD round = 2;
    DwmSetWindowAttribute(h, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof(round));
    // Hors champ : un EDIT ne sait pas se dessiner sur du verre, mais gère saisie, accents et presse-papiers.
    state.edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, -200, 600, 30, h, nullptr,
                                 inst, nullptr);
    if (!state.edit)
        return 1;
    SendMessageW(state.edit, EM_LIMITTEXT, 256, 0);
    SetWindowSubclass(state.edit, EditProc, 1, 0);

    if (RegisterHotKey(h, 1, MOD_ALT | MOD_NOREPEAT, VK_SPACE))
        state.hotkey = L"Alt+Espace";
    else if (RegisterHotKey(h, 1, MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, VK_SPACE))
        state.hotkey = L"Ctrl+Maj+Espace";
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    AddTray();
    StartIconWorker();
    Reindex();
    Scan();
    if (show)
        Show();
    if (settings)
        OpenSettings();
    WatchUpdates();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    ExitProcess(0);  // les fils de travail sont détachés
}

}  // namespace hop::ui
