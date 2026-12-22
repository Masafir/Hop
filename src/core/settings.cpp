// Ce que l'utilisateur règle : favoris (raccourcis.txt), disques et dossiers ignorés (reglages.txt).
// Fichiers texte lisibles, dans %LOCALAPPDATA%\Hop.
#include <windows.h>

#include <algorithm>

#include "core/hop.h"
#include "core/util.h"

namespace hop {
namespace {

std::wstring Trim(std::wstring_view s) {
    size_t a = s.find_first_not_of(L" \t\r\"\uFEFF"), b = s.find_last_not_of(L" \t\r\"");
    return a == s.npos ? std::wstring() : std::wstring(s.substr(a, b - a + 1));
}

// Appelle f(ligne entière, clé, valeur) ; clé vide pour un commentaire ou une ligne sans « = ».
template <class F>
void EachLine(std::wstring_view text, F f) {
    for (size_t i = 0; i < text.size();) {
        size_t end = std::min(text.find(L'\n', i), text.size());
        auto raw = text.substr(i, end - i);
        i = end + 1;
        std::wstring line = Trim(raw);
        size_t eq = line.find(L'=');
        if (line.starts_with(L"#") || eq == line.npos)
            f(raw, std::wstring(), std::wstring());
        else
            f(raw, Trim(line.substr(0, eq)), Trim(line.substr(eq + 1)));
    }
}

// Une valeur tient sur une ligne ; un nom ne contient ni « = » ni « # » en tête.
std::wstring OneLine(std::wstring s, bool name) {
    for (auto& c : s)
        if (c < 32 || (name && c == L'='))
            c = L' ';
    if (name)
        s.erase(0, s.find_first_not_of(L"# "));
    return Trim(s);
}

}  // namespace

std::vector<Favorite> ParseFavorites(std::wstring_view text) {
    std::vector<Favorite> out;
    EachLine(text, [&](auto, std::wstring name, std::wstring target) {
        Favorite f;
        f.game = Lower(name).starts_with(L"jeu:");
        f.name = f.game ? Trim(name.substr(4)) : name;
        f.target = target;
        if (!f.name.empty() && !f.target.empty())
            out.push_back(std::move(f));
    });
    return out;
}

std::wstring FormatFavorites(std::wstring_view old, const std::vector<Favorite>& favorites) {
    std::wstring out;
    EachLine(old, [&](std::wstring_view raw, const std::wstring& name, auto) {
        auto line = Trim(raw);
        if (name.empty() && !line.empty())
            out += line + L"\r\n";  // les commentaires de l'utilisateur sont gardés
    });
    for (auto& f : favorites) {
        auto name = OneLine(f.name, true), target = OneLine(f.target, false);
        if (!name.empty() && !target.empty())
            out += (f.game ? L"jeu: " : L"") + name + L" = " + target + L"\r\n";
    }
    return out;
}

std::vector<Favorite> LoadFavorites() {
    return ParseFavorites(Widen(ReadFile(DataFile(L"raccourcis.txt"))));
}

bool SaveFavorites(const std::vector<Favorite>& favorites) {
    auto file = DataFile(L"raccourcis.txt");
    std::error_code ec;
    std::wstring old = std::filesystem::exists(file, ec)
                           ? Widen(ReadFile(file))
                           : L"# Favoris de Hop, un par ligne : nom = cible. « jeu: » en tête range parmi les jeux.\n";
    return WriteFile(file, Narrow(FormatFavorites(old, favorites)));
}

bool ToggleFavorite(const Entry& e) {
    auto all = LoadFavorites();
    bool removed = std::erase_if(all, [&](auto& f) { return Fold(f.name) == e.key; });
    // Un élément de l'inventaire est désigné par son nom : il garde icône et type, et survit à une mise à jour.
    if (!removed)
        all.push_back({e.name, e.scanned || e.kind == Kind::File ? e.target : e.name, false});
    SaveFavorites(all);
    return !removed;
}

bool Options::Skips(std::wstring_view path) const {
    if (path.empty())
        return false;
    if (drives.find(static_cast<wchar_t>(towupper(path[0]))) != drives.npos)
        return true;
    if (folders.empty())
        return false;
    auto low = Lower(std::wstring(path));
    return std::any_of(folders.begin(), folders.end(), [&](auto& f) { return low.starts_with(Lower(f)); });
}

Options ParseOptions(std::wstring_view text) {
    Options o;
    EachLine(text, [&](auto, const std::wstring& key, std::wstring value) {
        if (key == L"disque ignoré" && !value.empty()) {
            auto c = static_cast<wchar_t>(towupper(value[0]));
            if (c >= L'A' && c <= L'Z' && o.drives.find(c) == o.drives.npos)
                o.drives += c;
        } else if (key == L"dossier ignoré" && IsLocalPath(value))
            o.folders.push_back(value.ends_with(L'\\') ? value : value + L'\\');
    });
    return o;
}

std::wstring FormatOptions(const Options& o) {
    std::wstring out = L"# Réglages de Hop\r\n";
    for (wchar_t c : o.drives)
        out += std::wstring(L"disque ignoré = ") + c + L"\r\n";
    for (auto& f : o.folders)
        out += L"dossier ignoré = " + OneLine(f, false) + L"\r\n";
    return out;
}

Options LoadOptions() {
    return ParseOptions(Widen(ReadFile(DataFile(L"reglages.txt"))));
}

bool SaveOptions(const Options& o) {
    return WriteFile(DataFile(L"reglages.txt"), Narrow(FormatOptions(o)));
}

std::vector<std::wstring> FixedDrives() {
    std::vector<std::wstring> out;
    for (wchar_t c = L'A'; c <= L'Z'; ++c)
        if (std::wstring root{c, L':', L'\\'}; GetDriveTypeW(root.c_str()) == DRIVE_FIXED)
            out.push_back(root);
    return out;
}

std::wstring Expand(const std::wstring& s) {
    wchar_t full[2048];
    DWORD n = ExpandEnvironmentStringsW(s.c_str(), full, ARRAYSIZE(full));
    return n && n <= ARRAYSIZE(full) ? full : s;
}

}  // namespace hop
