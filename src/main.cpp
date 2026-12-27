#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include "core/hop.h"
#include "core/util.h"
#include "ui/app.h"
#include "ui/update.h"

// Mode test : Hop.exe --query "corbeille" "p5r" écrit les résultats sur la sortie standard.
static int Query(int argc, wchar_t** argv) {
    LARGE_INTEGER f, a, b;
    QueryPerformanceFrequency(&f);
    auto ms = [&] { return static_cast<double>(b.QuadPart - a.QuadPart) * 1000 / f.QuadPart; };
    auto print = [](const std::wstring& s) {
        std::string out = hop::Narrow(s);
        DWORD done;
        ::WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), out.data(), static_cast<DWORD>(out.size()), &done, nullptr);
    };
    QueryPerformanceCounter(&a);
    auto catalog = hop::BuildCatalog();
    QueryPerformanceCounter(&b);
    print(std::to_wstring(catalog->size()) + L" éléments, index en " + std::to_wstring(ms()) + L" ms\n");
    hop::Usage usage;  // vide : résultats sans historique
    for (int i = 2; i < argc; ++i) {
        QueryPerformanceCounter(&a);
        auto hits = hop::Search(*catalog, usage, argv[i]);
        QueryPerformanceCounter(&b);
        print(std::wstring(L"\n> ") + argv[i] + L"  (" + std::to_wstring(ms()) + L" ms)\n");
        static const wchar_t* kinds[] = {L"appli", L"jeu", L"commande", L"réglage", L"fichier", L"calcul", L"web"};
        for (size_t k = 0; k < hits.size() && k < 5; ++k)
            print(std::wstring(L"  [") + kinds[static_cast<int>(hits[k].kind)] + L" " + hits[k].source + L"] " +
                  hits[k].name + L"  ->  " + hits[k].target + L"\n");
    }
    return 0;
}

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ PWSTR, _In_ int) {
    HeapSetInformation(nullptr, HeapEnableTerminationOnCorruption, nullptr, 0);
    SetDllDirectoryW(L"");  // jamais de DLL prise dans le dossier courant
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)))
        return 1;
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc > 1 && !wcscmp(argv[1], L"--query"))
        return Query(argc, argv);
    bool background = argc > 1 && !wcscmp(argv[1], L"--background");
    bool settings = argc > 1 && !wcscmp(argv[1], L"--settings");
    CreateMutexW(nullptr, TRUE, L"HopSingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND other = FindWindowW(hop::ui::kClass, nullptr); other && !background) {
            DWORD pid;
            GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(other, settings ? hop::ui::kSettings : hop::ui::kShow, 0, 0);
        }
        return 0;
    }
    int code = hop::ui::Run(!background && !settings, settings);
    update::LaunchInstaller();
    return code;
}
