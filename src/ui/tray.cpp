// Icône près de l'horloge et son menu ; lancement avec Windows.
#include <windows.h>
#include <shellapi.h>

#include "ui/app.h"
#include "ui/update.h"

namespace hop::ui {
namespace {

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

}  // namespace

bool StartsWithWindows() {
    return !RegGetValueW(HKEY_CURRENT_USER, kRunKey, L"Hop", RRF_RT_REG_SZ, nullptr, nullptr, nullptr);
}

void ToggleStartup() {
    if (StartsWithWindows()) {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, L"Hop");
        return;
    }
    std::wstring exe(32768, 0);
    exe.resize(GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size())));
    std::wstring line = L"\"" + exe + L"\" --background";
    RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, L"Hop", REG_SZ, line.c_str(),
                    static_cast<DWORD>((line.size() + 1) * sizeof(wchar_t)));
}

void AddTray() {
    NOTIFYICONDATAW n{sizeof(n)};
    n.hWnd = app->hwnd;
    n.uID = 1;
    n.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    n.uCallbackMessage = kTray;
    n.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
                                            GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    wcscpy_s(n.szTip, (L"Hop — " + (app->hotkey.empty() ? L"clic pour ouvrir" : app->hotkey)).c_str());
    Shell_NotifyIconW(NIM_ADD, &n);
}

void RemoveTray() {
    NOTIFYICONDATAW n{sizeof(n)};
    n.hWnd = app->hwnd;
    n.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &n);
}

constexpr update::Product kProduct{L"Hop", L"Hop", HOP_VERSION};

void WatchUpdates() {
    update::Watch(app->hwnd, kNewVersion, kProduct);
}

bool DailyUpdates() {
    return update::Daily(kProduct);
}

void ToggleDailyUpdates() {
    update::SetDaily(kProduct, !update::Daily(kProduct));
}

void SearchUpdate(HWND owner) {
    if (update::Check(owner, kProduct)) {
        update::InstallOnExit();
        DestroyWindow(app->hwnd);
    }
}

void TrayMenu() {
    enum { Open = 1, Settings, Refresh, Startup, Update, Daily, Quit };
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, 0, Open, app->hotkey.empty() ? L"Ouvrir" : (L"Ouvrir\t" + app->hotkey).c_str());
    AppendMenuW(menu, 0, Settings, L"Réglages…");
    AppendMenuW(menu, app->scanning ? MF_GRAYED : 0, Refresh, L"Actualiser l'index");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, StartsWithWindows() ? MF_CHECKED : 0, Startup, L"Lancer avec Windows");
    AppendMenuW(menu, MF_GRAYED, 0, L"Hop " HOP_VERSION);
    update::AddToMenu(menu, Update, Daily, kProduct);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, 0, Quit, L"Quitter");
    SetMenuDefaultItem(menu, Open, FALSE);
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(app->hwnd);
    int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, app->hwnd, nullptr);
    DestroyMenu(menu);
    switch (cmd) {
    case Open: Show(); break;
    case Settings: PostMessageW(app->hwnd, kSettings, 0, 0); break;
    case Refresh:
        Reindex();
        Scan();
        break;
    case Startup:
        ToggleStartup();
        RefreshSettings(false);
        break;
    case Update: SearchUpdate(nullptr); break;
    case Daily: ToggleDailyUpdates(); break;
    case Quit: DestroyWindow(app->hwnd); break;
    }
}

}  // namespace hop::ui
