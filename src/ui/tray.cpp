// Icône près de l'horloge, son menu et l'ajout de raccourci.
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include "core/util.h"
#include "ui/app.h"

namespace hop::ui {
namespace {

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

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

}  // namespace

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

void AddShortcutDialog() {
    ComPtr<IFileOpenDialog> dialog;
    ComPtr<IShellItem> item;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        return;
    dialog->SetTitle(L"Hop — choisir la cible du raccourci");
    dialog->SetOkButtonLabel(L"Ajouter");
    dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_NODEREFERENCELINKS);
    PWSTR raw = nullptr;
    if (FAILED(dialog->Show(nullptr)) || FAILED(dialog->GetResult(&item)) ||
        FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw)))
        return;
    std::filesystem::path target = raw;
    CoTaskMemFree(raw);
    if (AppendShortcut(target.stem().wstring(), target.wstring()))
        Reindex();
    else
        MessageBoxW(nullptr, L"Impossible d'enregistrer le raccourci.", L"Hop", MB_ICONERROR);
}

void TrayMenu() {
    enum { Open = 1, Refresh, Add, Edit, Forget, Startup, Quit };
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, 0, Open, app->hotkey.empty() ? L"Ouvrir" : (L"Ouvrir\t" + app->hotkey).c_str());
    AppendMenuW(menu, app->scanning ? MF_GRAYED : 0, Refresh, L"Actualiser l'index");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, 0, Add, L"Ajouter un raccourci…");
    AppendMenuW(menu, 0, Edit, L"Modifier mes raccourcis");
    AppendMenuW(menu, 0, Forget, L"Effacer l'historique…");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, StartsWithWindows() ? MF_CHECKED : 0, Startup, L"Lancer avec Windows");
    AppendMenuW(menu, MF_GRAYED, 0, L"Hop " HOP_VERSION);
    AppendMenuW(menu, 0, Quit, L"Quitter");
    SetMenuDefaultItem(menu, Open, FALSE);
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(app->hwnd);
    int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, app->hwnd, nullptr);
    DestroyMenu(menu);
    switch (cmd) {
    case Open: Show(); break;
    case Refresh:
        Reindex();
        Scan();
        break;
    case Add: PostMessageW(app->hwnd, kAdd, 0, 0); break;
    case Edit: {
        std::wstring file = L"\"" + ShortcutFile() + L"\"";
        ShellExecuteW(nullptr, L"open", SystemProgram(L"notepad.exe").c_str(), file.c_str(), nullptr, SW_SHOWNORMAL);
        break;
    }
    case Forget:
        if (Confirm(L"Effacer l'historique des lancements ?\nHop oubliera l'ordre appris et les jeux lancés depuis la barre."))
            app->usage.Clear();
        break;
    case Startup: ToggleStartup(); break;
    case Quit: DestroyWindow(app->hwnd); break;
    }
}

}  // namespace hop::ui
