// Inventaire : commandes, réglages, jeux Steam et Epic, applications du menu Démarrer, Bureau.
// Tout vient de fichiers locaux ; aucun accès réseau.
#include <windows.h>
#include <powrprof.h>
#include <shellapi.h>
#include <shlobj.h>
#include <propkey.h>
#include <wrl/client.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <unordered_set>

#include "core/hop.h"
#include "core/util.h"

namespace hop {
namespace {

namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

struct Fixed {
    const wchar_t *name, *target, *keywords;
};

constexpr Fixed kCommands[] = {
    {L"Corbeille", L"shell:RecycleBinFolder", L"poubelle recycle bin trash supprimés"},
    {L"Vider la corbeille", L"hop:empty", L"poubelle recycle bin trash"},
    {L"Éteindre", L"hop:shutdown", L"arrêter shutdown pc ordinateur"},
    {L"Redémarrer", L"hop:reboot", L"reboot restart pc ordinateur"},
    {L"Mettre en veille", L"hop:sleep", L"sleep suspendre"},
    {L"Verrouiller", L"hop:lock", L"lock session"},
    {L"Fermer la session", L"hop:logoff", L"déconnexion logoff"},
    {L"Gestionnaire des tâches", L"sys:taskmgr.exe", L"task manager processus"},
    {L"Explorateur de fichiers", L"sys:explorer.exe", L"dossiers file explorer"},
    {L"Panneau de configuration", L"sys:control.exe", L"control panel"},
    {L"Ce PC", L"shell:MyComputerFolder", L"disques ordinateur poste de travail"},
    {L"Téléchargements", L"shell:Downloads", L"downloads"},
    {L"Documents", L"shell:Personal", L"mes documents"},
    {L"Images", L"shell:My Pictures", L"photos pictures"},
    {L"Vidéos", L"shell:My Video", L"videos"},
    {L"Bureau", L"shell:Desktop", L"desktop"},
    {L"Dossier de démarrage", L"shell:Startup", L"startup"},
};

constexpr Fixed kSettings[] = {
    {L"Affichage", L"ms-settings:display", L"écran résolution luminosité hdr"},
    {L"Son", L"ms-settings:sound", L"audio volume micro casque haut parleur"},
    {L"Bluetooth et appareils", L"ms-settings:bluetooth", L"manette casque"},
    {L"Wi-Fi", L"ms-settings:network-wifi", L"internet réseau"},
    {L"Réseau et Internet", L"ms-settings:network", L"ethernet ip dns"},
    {L"VPN", L"ms-settings:network-vpn", L"réseau"},
    {L"Applications installées", L"ms-settings:appsfeatures", L"désinstaller programme supprimer"},
    {L"Applications par défaut", L"ms-settings:defaultapps", L"navigateur"},
    {L"Applications au démarrage", L"ms-settings:startupapps", L"startup"},
    {L"Windows Update", L"ms-settings:windowsupdate", L"mise à jour maj"},
    {L"Stockage", L"ms-settings:storagesense", L"espace disque nettoyage"},
    {L"Alimentation", L"ms-settings:powersleep", L"veille batterie énergie"},
    {L"Souris", L"ms-settings:mousetouchpad", L"curseur sensibilité pointeur"},
    {L"Clavier", L"ms-settings:typing", L"saisie"},
    {L"Langue et région", L"ms-settings:regionlanguage", L"clavier azerty"},
    {L"Date et heure", L"ms-settings:dateandtime", L"horloge"},
    {L"Arrière-plan", L"ms-settings:personalization-background", L"fond d'écran wallpaper"},
    {L"Couleurs", L"ms-settings:colors", L"mode sombre clair thème"},
    {L"Thèmes", L"ms-settings:themes", L"personnalisation"},
    {L"Barre des tâches", L"ms-settings:taskbar", L"taskbar"},
    {L"Écran de verrouillage", L"ms-settings:lockscreen", L"lock"},
    {L"Notifications", L"ms-settings:notifications", L"ne pas déranger"},
    {L"Multitâche", L"ms-settings:multitasking", L"ancrage fenêtres bureaux virtuels"},
    {L"Mode Jeu", L"ms-settings:gaming-gamemode", L"game mode"},
    {L"Graphiques", L"ms-settings:display-advancedgraphics", L"gpu carte graphique"},
    {L"Imprimantes et scanners", L"ms-settings:printers", L"imprimer"},
    {L"Webcam", L"ms-settings:camera", L"caméra"},
    {L"Comptes", L"ms-settings:yourinfo", L"utilisateur profil"},
    {L"Options de connexion", L"ms-settings:signinoptions", L"mot de passe pin"},
    {L"Confidentialité", L"ms-settings:privacy", L"autorisations"},
    {L"Sécurité Windows", L"windowsdefender:", L"antivirus defender pare-feu"},
    {L"Informations système", L"ms-settings:about", L"à propos version windows ram processeur nom du pc"},
    {L"Résolution des problèmes", L"ms-settings:troubleshoot", L"dépannage"},
    {L"Récupération", L"ms-settings:recovery", L"réinitialiser"},
};

// Valeur entre guillemets qui suit "clé" à partir de `from` ; convient au VDF comme au JSON simple.
std::string Quoted(const std::string& text, const std::string& key, size_t& from) {
    std::string wanted = '"' + key + '"';
    size_t k = text.find(wanted, from);
    if (k == text.npos)
        return from = text.npos, std::string();
    size_t i = text.find_first_not_of(" \t\r\n:", k + wanted.size());
    from = k + wanted.size();
    if (i == text.npos || text[i] != '"')
        return {};
    std::string out;
    for (++i; i < text.size() && text[i] != '"'; ++i) {
        if (text[i] == '\\' && i + 1 < text.size())
            ++i;
        out += text[i];
    }
    from = i;
    return out;
}
std::string Value(const std::string& text, const std::string& key) {
    size_t from = 0;
    return Quoted(text, key, from);
}

class Builder {
public:
    std::shared_ptr<Catalog> list = std::make_shared<Catalog>();
    std::unordered_set<std::wstring> targets;  // programmes déjà couverts, en minuscules

    const Entry* Find(const std::wstring& name) const {
        auto it = index_.find(Fold(name));
        return it == index_.end() ? nullptr : &(*list)[it->second];
    }

    // `replace` : un raccourci de l'utilisateur l'emporte sur ce qui a été détecté.
    void Add(Entry e, bool replace = false) {
        Prepare(e);
        if (e.key.empty())
            return;
        if (e.key.starts_with(L"desinstaller") || e.key.starts_with(L"uninstall"))
            e.kind = Kind::App, e.source.clear();
        auto [it, fresh] = index_.try_emplace(e.key, list->size());
        if (fresh) {
            list->push_back(std::move(e));
            return;
        }
        if (replace) {
            (*list)[it->second] = std::move(e);
            return;
        }
        // Même nom : on garde la première source et on complète ce qui lui manque.
        auto& old = (*list)[it->second];
        if (old.icon.empty())
            old.icon = e.icon;
        if (old.path.empty())
            old.path = e.path;
        if (e.kind == Kind::Game && old.kind == Kind::App) {
            old.kind = Kind::Game;
            old.source = e.source;
        }
    }

private:
    std::unordered_map<std::wstring, size_t> index_;
};

void AddFixed(Builder& b) {
    for (auto& c : kCommands) {
        Entry e;
        e.name = c.name, e.target = c.target, e.keywords = c.keywords, e.kind = Kind::Command;
        if (e.target.starts_with(L"sys:"))
            e.target = SystemProgram(c.target + 4), b.targets.insert(Lower(e.target));
        if (!e.target.starts_with(L"hop:"))
            e.icon = e.target;
        b.Add(std::move(e));
    }
    for (auto& c : kSettings) {
        Entry e;
        e.name = c.name, e.target = c.target, e.keywords = std::wstring(c.keywords) + L" paramètres réglages";
        e.kind = Kind::Setting;
        b.Add(std::move(e));
    }
}

void AddSteam(Builder& b) {
    wchar_t root[MAX_PATH]{};
    DWORD size = sizeof(root);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, root, &size))
        return;
    std::string libs = ReadFile(fs::path(root) / L"steamapps" / L"libraryfolders.vdf");
    for (size_t from = 0;;) {
        std::string lib = Quoted(libs, "path", from);
        if (from == libs.npos)
            break;
        std::error_code ec;
        for (fs::directory_iterator it(fs::path(Widen(lib)) / L"steamapps", ec), end; !ec && it != end;
             it.increment(ec)) {
            auto file = it->path().filename().wstring();
            if (!file.starts_with(L"appmanifest_") || !file.ends_with(L".acf"))
                continue;
            std::string acf = ReadFile(it->path());
            std::string id = Value(acf, "appid");
            // L'identifiant finit dans une URI : rien d'autre que des chiffres.
            if (id.empty() || id.find_first_not_of("0123456789") != id.npos || id == "228980" || !(std::atoi(Value(acf, "StateFlags").c_str()) & 4))
                continue;
            Entry e;
            e.name = Widen(Value(acf, "name"));
            e.target = L"steam://rungameid/" + Widen(id);
            e.kind = Kind::Game, e.source = L"Steam";
            if (auto dir = Value(acf, "installdir"); !dir.empty())
                e.path = (fs::path(Widen(lib)) / L"steamapps" / L"common" / Widen(dir)).make_preferred().wstring();
            e.lastPlayed = std::atoll(Value(acf, "LastPlayed").c_str());
            // Icône du jeu dans le cache de Steam : un .jpg nommé par son empreinte SHA-1.
            std::error_code ec2;
            for (fs::directory_iterator c(fs::path(root) / L"appcache" / L"librarycache" / Widen(id), ec2), cend;
                 !ec2 && c != cend; c.increment(ec2))
                if (c->path().extension() == L".jpg" && c->path().stem().wstring().size() == 40)
                    e.icon = fs::path(c->path()).make_preferred().wstring();
            b.Add(std::move(e));
        }
    }
}

// Identifiant sans caractère spécial, sûr dans une URI.
bool Plain(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return c < 128 && (isalnum(c) || c == '-' || c == '_' || c == '.');
    });
}

void AddEpic(Builder& b) {
    fs::path dir = KnownFolder(FOLDERID_ProgramData) / L"Epic" / L"EpicGamesLauncher" / L"Data" / L"Manifests";
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != L".item")
            continue;
        std::string json = ReadFile(it->path());
        std::string app = Value(json, "AppName"), main = Value(json, "MainGameAppName");
        if (app.empty() || (!main.empty() && main != app))
            continue;  // extension d'un autre jeu
        std::string space = Value(json, "CatalogNamespace"), item = Value(json, "CatalogItemId");
        if (!Plain(space) || !Plain(item) || !Plain(app))
            continue;
        Entry e;
        e.name = Widen(Value(json, "DisplayName"));
        e.target = L"com.epicgames.launcher://apps/" + Widen(space + "%3A" + item + "%3A" + app) +
                   L"?action=launch&silent=true";
        e.kind = Kind::Game, e.source = L"Epic";
        auto exe = fs::path(Widen(Value(json, "InstallLocation"))) / Widen(Value(json, "LaunchExecutable"));
        e.icon = e.path = exe.make_preferred().wstring();
        b.Add(std::move(e));
    }
}

// Un raccourci mène-t-il à un jeu ? D'après son URI ou le dossier de sa cible.
bool IsGame(const std::wstring& target, std::wstring& source) {
    static constexpr std::pair<const wchar_t*, const wchar_t*> kMarks[] = {
        {L"steam://rungameid", L"Steam"}, {L"com.epicgames.launcher://apps", L"Epic"}, {L"uplay://launch", L"Ubisoft"},
        {L"\\riot games\\", L"Riot"},     {L"\\gog games\\", L"GOG"},                  {L"\\ea games\\", L"EA"},
        {L"\\ea\\", L"EA"},               {L"\\xboxgames\\", L"Xbox"},                 {L"\\games\\", L""},
        {L"\\jeux\\", L""}};
    std::wstring t = Lower(target);
    for (auto& [mark, name] : kMarks)
        if (t.find(mark) != t.npos) {
            source = name;
            return true;
        }
    return false;
}

std::wstring LinkTarget(const fs::path& p) {
    wchar_t buf[2048]{};
    if (Lower(p.extension()) == L".url") {
        GetPrivateProfileStringW(L"InternetShortcut", L"URL", L"", buf, ARRAYSIZE(buf), p.c_str());
        return buf;
    }
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) &&
        SUCCEEDED(link.As(&file)) && SUCCEEDED(file->Load(p.c_str(), STGM_READ)))
        link->GetPath(buf, MAX_PATH, nullptr, SLGP_RAWPATH);  // lecture seule : la cible n'est pas touchée
    return buf;
}

void AddShortcut(Builder& b, const fs::path& p) {
    Entry e;
    e.name = p.stem().wstring();
    e.target = e.icon = p.wstring();
    std::wstring target = LinkTarget(p);
    b.targets.insert(Lower(target));
    if (IsLocalPath(target))
        e.path = target;
    e.kind = IsGame(target, e.source) ? Kind::Game : Kind::App;
    b.Add(std::move(e));
}

// Les raccourcis du menu Démarrer servent à reconnaître les jeux parmi les applications.
void AddStartMenuGames(Builder& b, REFKNOWNFOLDERID id) {
    auto dir = KnownFolder(id);
    if (dir.empty())
        return;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        auto ext = Lower(it->path().extension());
        std::wstring source;
        if ((ext == L".lnk" || ext == L".url") && IsGame(LinkTarget(it->path()), source))
            AddShortcut(b, it->path());
    }
}

void AddApps(Builder& b) {
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> items;
    if (FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder))) ||
        FAILED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&items))))
        return;
    for (ComPtr<IShellItem> item; items->Next(1, item.ReleaseAndGetAddressOf(), nullptr) == S_OK;) {
        PWSTR name = nullptr, id = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &name)) &&
            SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &id))) {
            Entry e;
            e.name = name;
            e.target = e.icon = std::wstring(L"shell:AppsFolder\\") + id;
            ComPtr<IShellItem2> item2;
            PWSTR exe = nullptr;
            if (SUCCEEDED(item.As(&item2)) && SUCCEEDED(item2->GetString(PKEY_Link_TargetParsingPath, &exe)) && exe)
                b.targets.insert(Lower(exe)), e.path = exe;
            CoTaskMemFree(exe);
            if (!Lower(e.target).ends_with(L".txt"))
                b.Add(std::move(e));
        }
        CoTaskMemFree(name);
        CoTaskMemFree(id);
    }
}

void AddDesktop(Builder& b, REFKNOWNFOLDERID id) {
    auto dir = KnownFolder(id);
    if (dir.empty())
        return;
    std::error_code ec;
    auto shortcut = [](const fs::path& p) {
        auto ext = Lower(p.extension());
        return ext == L".lnk" || ext == L".url";
    };
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        DWORD attr = GetFileAttributesW(it->path().c_str());
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_HIDDEN))
            continue;
        if (shortcut(it->path())) {
            AddShortcut(b, it->path());
            continue;
        }
        Entry e;
        e.name = it->path().filename().wstring();
        e.target = e.icon = it->path().wstring();
        e.kind = Kind::File;
        b.Add(std::move(e));
        // Un niveau de sous-dossiers : on peut y ranger ses raccourcis sans les perdre.
        std::error_code ec2;
        if (attr & FILE_ATTRIBUTE_DIRECTORY)
            for (fs::directory_iterator sub(it->path(), ec2), send; !ec2 && sub != send; sub.increment(ec2))
                if (shortcut(sub->path()))
                    AddShortcut(b, sub->path());
    }
}

// Programmes trouvés en parcourant les disques, sauf ceux déjà connus par un raccourci.
void AddScanned(Builder& b) {
    for (auto& path : LoadPrograms()) {
        if (b.targets.contains(Lower(path)))
            continue;
        fs::path p(path);
        Entry e;
        e.name = p.stem().wstring();
        e.keywords = p.parent_path().filename().wstring();
        e.target = e.icon = std::move(path);
        e.scanned = true;
        Prepare(e);
        if (!e.key.empty())
            b.list->push_back(std::move(e));  // homonymes permis : le dossier les distingue
    }
}

std::wstring Trim(std::wstring_view s) {
    size_t a = s.find_first_not_of(L" \t\r\"\uFEFF"), b = s.find_last_not_of(L" \t\r\"");
    return a == s.npos ? std::wstring() : std::wstring(s.substr(a, b - a + 1));
}

// Raccourcis de l'utilisateur : « nom = cible » ou « jeu: nom = cible ».
void AddUserShortcuts(Builder& b) {
    std::wstring text = Widen(ReadFile(ShortcutFile()));
    for (size_t i = 0; i < text.size();) {
        size_t end = std::min(text.find(L'\n', i), text.size());
        std::wstring line = Trim(std::wstring_view(text).substr(i, end - i));
        i = end + 1;
        size_t eq = line.find(L'=');
        if (line.starts_with(L"#") || eq == line.npos)
            continue;
        std::wstring name = Trim(line.substr(0, eq)), target = Trim(line.substr(eq + 1));
        bool game = Lower(name).starts_with(L"jeu:");
        if (game)
            name = Trim(name.substr(4));
        if (name.empty() || target.empty())
            continue;
        Entry e;
        if (const Entry* known = b.Find(target))
            e = *known;  // la cible est le nom d'un élément déjà trouvé
        else {
            wchar_t full[2048];
            DWORD n = ExpandEnvironmentStringsW(target.c_str(), full, ARRAYSIZE(full));
            e.target = n && n <= ARRAYSIZE(full) ? full : target;
            e.source = L"Raccourci";
            if (e.target.find(L"://") == e.target.npos)
                e.icon = e.target;
            b.targets.insert(Lower(e.target));
        }
        e.name = name;
        if (game && e.kind != Kind::Game)
            e.kind = Kind::Game, e.source.clear();
        b.Add(std::move(e), true);
    }
}

void Shell(const std::wstring& target, const wchar_t* verb = nullptr) {
    std::wstring dir;
    if (IsLocalPath(target))
        dir = fs::path(target).parent_path().wstring();
    SHELLEXECUTEINFOW x{sizeof(x)};
    x.fMask = SEE_MASK_NOASYNC;  // Windows affiche lui-même l'erreur éventuelle, et garde ses contrôles SmartScreen
    x.lpVerb = verb;
    x.lpFile = target.c_str();
    x.lpDirectory = dir.empty() ? nullptr : dir.c_str();
    x.nShow = SW_SHOWNORMAL;
    ShellExecuteExW(&x);
}

void Reveal(std::wstring_view path) {
    PIDLIST_ABSOLUTE item = nullptr;
    if (SUCCEEDED(SHParseDisplayName(std::wstring(path).c_str(), nullptr, &item, 0, nullptr)))
        SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
    else
        MessageBoxW(nullptr, L"Cet emplacement n'existe plus.", L"Hop", MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
    CoTaskMemFree(item);
}

void EnableShutdownPrivilege() {
    HANDLE token;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) {
        TOKEN_PRIVILEGES p{1};
        LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &p.Privileges[0].Luid);
        p.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(token, FALSE, &p, 0, nullptr, nullptr);
        CloseHandle(token);
    }
}

void Exit(UINT flags) {
    EnableShutdownPrivilege();
    ExitWindowsEx(flags, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_FLAG_PLANNED);
}

}  // namespace

std::wstring ShortcutFile() {
    auto file = DataFile(L"raccourcis.txt");
    std::error_code ec;
    if (!fs::exists(file, ec)) {
        WriteFile(file,
               "# Mes raccourcis Hop, un par ligne : nom = cible\r\n"
               "# La cible peut être un programme, un fichier, un dossier, un lien,\r\n"
               "# ou le nom d'une application que Hop trouve déjà.\r\n"
               "# Commencer par « jeu: » pour le ranger parmi les jeux.\r\n"
               "#\r\n"
               "# Exemples (enlever le # pour les activer) :\r\n"
               "# notes = %USERPROFILE%\\Documents\\notes.txt\r\n"
               "# calc = Calculatrice\r\n"
               "# jeu: Mon jeu = C:\\Dossier\\MonJeu.exe\r\n");
    }
    return file.wstring();
}

bool AppendShortcut(std::wstring name, const std::wstring& target) {
    std::replace(name.begin(), name.end(), L'=', L' ');
    std::wstring line = L"\r\n" + name + L" = " + target + L"\r\n";
    std::ofstream out(fs::path(ShortcutFile()), std::ios::binary | std::ios::app);
    out << Narrow(line);
    return static_cast<bool>(out.flush());
}

std::shared_ptr<Catalog> BuildCatalog() {
    Builder b;
    AddFixed(b);
    AddSteam(b);
    AddEpic(b);
    AddApps(b);
    AddStartMenuGames(b, FOLDERID_Programs);
    AddStartMenuGames(b, FOLDERID_CommonPrograms);
    AddDesktop(b, FOLDERID_Desktop);
    AddDesktop(b, FOLDERID_PublicDesktop);
    AddUserShortcuts(b);
    AddScanned(b);
    b.list->shrink_to_fit();
    return b.list;
}

// Emplacement sur le disque, vide pour une commande, un lien ou une application du Store.
std::wstring_view PathOf(const Entry& e) {
    if (IsLocalPath(e.path))
        return e.path;
    return IsLocalPath(e.target) ? std::wstring_view(e.target) : std::wstring_view();
}

bool CanElevate(const Entry& e) {
    // Un jeu lancé par une adresse (steam://...) passe par son launcher : l'élever n'aurait pas d'effet.
    if (e.target.find(L"://") != e.target.npos)
        return false;
    auto path = Lower(std::wstring(PathOf(e)));
    return path.ends_with(L".exe") || path.ends_with(L".bat") || path.ends_with(L".cmd");
}

std::wstring WebSearchUrl(std::wstring_view query) {
    std::wstring url = L"https://www.google.com/search?q=";
    for (unsigned char c : Narrow(query)) {
        wchar_t hex[4];
        if (c < 128 && isalnum(c))
            url += static_cast<wchar_t>(c);
        else
            swprintf_s(hex, L"%%%02X", c), url += hex;
    }
    return url;
}

void Launch(const Entry& e, How how) {
    if (how == How::Reveal)
        Reveal(PathOf(e));
    else if (e.kind == Kind::Web)
        Shell(WebSearchUrl(e.target));
    else if (e.target == L"hop:empty")
        SHEmptyRecycleBinW(nullptr, nullptr, 0);  // Windows demande confirmation
    else if (e.target == L"hop:lock")
        LockWorkStation();
    else if (e.target == L"hop:sleep") {
        EnableShutdownPrivilege();
        SetSuspendState(FALSE, FALSE, FALSE);
    } else if (e.target == L"hop:shutdown") {
        if (Confirm(L"Éteindre le PC ?"))
            Exit(EWX_POWEROFF);
    } else if (e.target == L"hop:reboot") {
        if (Confirm(L"Redémarrer le PC ?"))
            Exit(EWX_REBOOT);
    } else if (e.target == L"hop:logoff") {
        if (Confirm(L"Fermer la session ?"))
            Exit(EWX_LOGOFF);
    } else
        Shell(e.target, how == How::Admin && CanElevate(e) ? L"runas" : nullptr);
}

}  // namespace hop
