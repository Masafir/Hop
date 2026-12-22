// Programmes de tout le PC : parcours des disques fixes à la recherche de .exe, hors dossiers système
// et techniques. Le résultat est gardé dans %LOCALAPPDATA%\Hop\programmes.txt.
#include <windows.h>

#include <algorithm>
#include <unordered_set>

#include "core/hop.h"
#include "core/util.h"

#include <shlobj.h>

namespace hop {
namespace {

std::filesystem::path CacheFile() {
    return DataFile(L"programmes.txt");
}

bool SkipFolder(const std::wstring& name) {
    static const std::unordered_set<std::wstring> skip = {
        L"system volume information", L"windows.old", L"windowsapps", L"node_modules", L"__pycache__", L"site-packages",
        L"venv", L"package cache", L"windows kits", L"temp", L"_commonredist", L"redist", L"commonredist", L"_redist",
        L"redistributables", L"winsxs"};
    return name.starts_with(L"$") || name.starts_with(L".") || skip.contains(name);
}

bool SkipProgram(const std::wstring& name) {
    for (auto* p : {L"unins", L"vcredist", L"vc_redist", L"dxsetup", L"crashpad", L"crashreport"})
        if (name.starts_with(p))
            return true;
    return name.find(L"crashhandler") != name.npos || name.find(L"crash_handler") != name.npos;
}

// Avancement : chaque dossier vaut une part, partagée à égalité entre ses sous-dossiers.
bool Walk(const std::wstring& root, const std::wstring& windows, const Options& options,
          std::vector<std::wstring>& out, const std::function<bool(double)>& progress) {
    std::vector<std::pair<std::wstring, double>> stack{{root, 1.0}};
    double done = 0;
    while (!stack.empty()) {
        auto [dir, share] = std::move(stack.back());
        stack.pop_back();
        size_t before = stack.size();
        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileExW((dir + L"*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr,
                                    FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) {
            done += share;
            continue;
        }
        do {
            // Liens (boucles possibles) et fichiers restés dans le nuage : ne pas suivre ni télécharger.
            if (f.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_OFFLINE))
                continue;
            std::wstring name = Lower(f.cFileName);
            if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!SkipFolder(name) && (dir.size() > 3 || Lower(dir) + name != windows) &&
                    (options.folders.empty() || !options.Skips(dir + name + L"\\")))
                    stack.push_back({dir + f.cFileName + L"\\", 0});
            } else if (name.ends_with(L".exe") && !SkipProgram(name))
                out.push_back(dir + f.cFileName);
        } while (FindNextFileW(h, &f));
        FindClose(h);
        if (size_t children = stack.size() - before)
            for (size_t k = before; k < stack.size(); ++k)
                stack[k].second = share / children;
        else
            done += share;
        if (!progress(done))
            return false;
    }
    return true;
}

bool Save(const std::vector<std::wstring>& paths) {
    std::string out;
    for (auto& p : paths)
        out += Narrow(p) + '\n';
    return WriteFile(CacheFile(), out);
}

}  // namespace

std::vector<std::wstring> LoadPrograms() {
    std::string text = ReadFile(CacheFile());
    Options options = LoadOptions();
    std::vector<std::wstring> out;
    for (size_t i = 0; i < text.size();) {
        size_t end = std::min(text.find('\n', i), text.size());
        auto path = Widen(std::string_view(text).substr(i, end - i));
        if (IsLocalPath(path) && !options.Skips(path))
            out.push_back(std::move(path));
        i = end + 1;
    }
    return out;
}

void ScanPrograms(const std::function<bool(const ScanStep&)>& step) {
    Options options = LoadOptions();
    std::wstring windir = Lower(KnownFolder(FOLDERID_Windows).wstring());
    auto drives = FixedDrives();
    std::erase_if(drives, [&](auto& d) { return options.Skips(d); });
    // Le disque de Windows d'abord : c'est le plus utile, et souvent le plus rapide.
    std::stable_partition(drives.begin(), drives.end(),
                          [&](auto& d) { return Lower(d.substr(0, 1)) == windir.substr(0, 1); });
    auto old = LoadPrograms();
    std::vector<std::wstring> found;
    for (size_t i = 0; i < drives.size(); ++i) {
        // L'ancienne liste reste valable pour ce qui n'a pas encore été reparcouru.
        auto save = [&](size_t from) {
            auto all = found;
            std::unordered_set<std::wstring> known(found.begin(), found.end());
            for (auto& p : old)
                for (size_t k = from; k < drives.size(); ++k)
                    if (p.starts_with(drives[k]) && !known.contains(p))
                        all.push_back(p);
            return Save(all);
        };
        ULONGLONG shown = 0, saved = GetTickCount64();
        size_t savedCount = found.size();
        bool finished = Walk(drives[i], windir, options, found, [&](double part) {
            ULONGLONG now = GetTickCount64();
            if (now - shown < 150)
                return true;
            shown = now;
            bool write = now - saved > 5000 && found.size() > savedCount;
            if (write) {
                saved = now, savedCount = found.size();
                write = save(i);
            }
            return step({(i + part) / drives.size(), drives[i][0], write});
        });
        if (!finished || !step({(i + 1.0) / drives.size(), drives[i][0], save(i + 1)}))
            return;
    }
}

}  // namespace hop
