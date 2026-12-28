// La fenêtre de réglages : favoris, disques, options. Créée à l'ouverture, entièrement libérée à la fermeture.
// Même dessin que la barre (Direct2D logiciel) ; seuls les deux champs de texte sont des contrôles Windows.
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <windowsx.h>

#include <algorithm>
#include <memory>

#include "core/util.h"
#include "ui/app.h"
#include "ui/update.h"

namespace hop::ui {
namespace {

constexpr wchar_t kSettingsClass[] = L"HopReglages";
constexpr float kSide = 200, kMargin = 32, kMaxContent = 720, kCard = 58, kGap = 6;
constexpr uint32_t kBlue = 0x3B82F6, kTeal = 0x1FC7B6, kRed = 0xE5484D;

enum class Page { Favorites, Disks, General };
enum class Do { None, Go, Add, Edit, Remove, Up, Down, File, Folder, Game, Save, Cancel, Drive, Ignore, Restore, Rescan,
                Startup, Forget, Update, Daily };

struct Hit {
    D2D1_RECT_F area{};
    Do what = Do::None;
    int arg = 0;
    bool Same(const Hit& o) const { return what == o.what && arg == o.arg; }
};

struct Disk {
    std::wstring root, name, detail;
};

struct Panel {
    HWND hwnd = nullptr, name = nullptr, target = nullptr;
    HFONT font = nullptr;
    HBRUSH field = nullptr;
    UINT dpi = 96;
    bool dark = true;
    D2D1_COLOR_F back, side, card, ink, muted, line, strong;

    ComPtr<ID2D1HwndRenderTarget> rt;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<ID2D1LinearGradientBrush> accent;
    ComPtr<IDWriteTextFormat> title, head, body, fine, wrap, button, glyph, glyphSmall;
    std::unordered_map<std::wstring, ComPtr<ID2D1Bitmap>> icons;

    Page page = Page::Favorites;
    std::vector<Favorite> favorites;
    std::vector<bool> missing;  // cible introuvable
    Options options;
    std::vector<Disk> disks;

    bool editing = false, game = false;
    int edited = -1;  // -1 : nouveau favori
    std::wstring error;

    std::vector<Hit> hits;
    Hit hot, down, focus;
    bool keyboard = false;  // le cadre de focus n'apparaît qu'au clavier
    float scroll = 0, height = 0;
};
std::unique_ptr<Panel> p;

float D(int px) {
    return px * 96.f / p->dpi;
}
int P(float dip) {
    return static_cast<int>(dip * p->dpi / 96 + 0.5f);
}
D2D1_SIZE_F Size() {
    RECT r;
    GetClientRect(p->hwnd, &r);
    return {D(r.right), D(r.bottom)};
}
D2D1_COLOR_F Rgb(uint32_t c, float a = 1) {
    return D2D1::ColorF(c, a);
}
void Redraw() {
    InvalidateRect(p->hwnd, nullptr, FALSE);
}

// --- Données ---

const Entry* Known(const Favorite& f) {
    auto key = Fold(f.name);
    for (auto& e : *app->catalog)
        if (e.favorite && e.key == key)
            return &e;
    return nullptr;
}

// Adresse ou emplacement du shell : « https:... », « ms-settings:... », « shell:... ».
bool IsUri(const std::wstring& s) {
    size_t colon = s.find(L':');
    return colon != s.npos && colon > 1 && s.find_first_of(L"\\ ") > colon;
}

bool Reachable(const std::wstring& target) {
    auto full = Expand(target);
    if (IsUri(full))
        return true;
    if (IsLocalPath(full)) {
        // Un lecteur réseau débranché ferait attendre la fenêtre : on ne le teste pas.
        return GetDriveTypeW(full.substr(0, 3).c_str()) == DRIVE_REMOTE ||
               GetFileAttributesW(full.c_str()) != INVALID_FILE_ATTRIBUTES;
    }
    if (full.starts_with(L"\\\\"))
        return true;
    auto key = Fold(full);
    return std::any_of(app->catalog->begin(), app->catalog->end(),
                       [&](auto& e) { return !e.scanned && (e.key == key || (e.favorite && Fold(e.name) == key)); });
}

std::wstring Thousands(size_t n) {
    auto s = std::to_wstring(n);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3)
        s.insert(i, L"\u202F");
    return s;
}

void LoadDisks() {
    p->disks.clear();
    auto programs = LoadPrograms();
    for (auto& root : FixedDrives()) {
        Disk d;
        d.root = root;
        wchar_t label[MAX_PATH]{};
        GetVolumeInformationW(root.c_str(), label, MAX_PATH, nullptr, nullptr, nullptr, nullptr, 0);
        d.name = (*label ? std::wstring(label) : L"Disque local") + L" (" + root.substr(0, 2) + L")";
        ULARGE_INTEGER free{}, total{};
        if (p->options.Skips(root))
            d.detail = L"Ignoré";
        else {
            auto n = std::count_if(programs.begin(), programs.end(), [&](auto& s) { return s[0] == root[0]; });
            d.detail = Thousands(n) + (n > 1 ? L" programmes trouvés" : L" programme trouvé");
        }
        if (GetDiskFreeSpaceExW(root.c_str(), nullptr, &total, &free))
            d.detail += L"  ·  " + Thousands(free.QuadPart >> 30) + L" Go libres sur " + Thousands(total.QuadPart >> 30);
        p->disks.push_back(std::move(d));
    }
}

void Load() {
    p->favorites = LoadFavorites();
    p->options = LoadOptions();
    p->missing.clear();
    for (auto& f : p->favorites)
        p->missing.push_back(!app->catalog->empty() && !Reachable(f.target));
    LoadDisks();
}

void FavoritesChanged() {
    if (!SaveFavorites(p->favorites))
        MessageBoxW(p->hwnd, L"Impossible d'enregistrer les favoris.", L"Hop", MB_ICONERROR);
    Load();
    Reindex();
}

// `rescan` : il y a du nouveau à parcourir ; sinon il suffit de masquer ce qui est ignoré.
void OptionsChanged(bool rescan) {
    if (!SaveOptions(p->options))
        MessageBoxW(p->hwnd, L"Impossible d'enregistrer les réglages.", L"Hop", MB_ICONERROR);
    Load();
    Reindex();
    if (rescan || app->scanning)
        Rescan();
}

// --- Dessin ---

ID2D1SolidColorBrush* Brush(D2D1_COLOR_F c) {
    p->brush->SetColor(c);
    return p->brush.Get();
}
ID2D1LinearGradientBrush* Accent(float left, float right, float opacity = 1) {
    p->accent->SetStartPoint({left, 0});
    p->accent->SetEndPoint({right, 0});
    p->accent->SetOpacity(opacity);
    return p->accent.Get();
}
void Text(std::wstring_view s, IDWriteTextFormat* f, D2D1_RECT_F r, D2D1_COLOR_F c) {
    p->rt->DrawText(s.data(), static_cast<UINT32>(s.size()), f, r, Brush(c), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
void Glyph(wchar_t g, IDWriteTextFormat* f, D2D1_RECT_F r, D2D1_COLOR_F c) {
    Text({&g, 1}, f, r, c);
}
void Fill(D2D1_RECT_F r, float radius, ID2D1Brush* b) {
    p->rt->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), b);
}
D2D1_SIZE_F Measure(std::wstring_view s, IDWriteTextFormat* f, float width) {
    ComPtr<IDWriteTextLayout> l;
    DWRITE_TEXT_METRICS m{};
    if (SUCCEEDED(app->dwrite->CreateTextLayout(s.data(), static_cast<UINT32>(s.size()), f, width, 1000, &l)))
        l->GetMetrics(&m);
    return {m.widthIncludingTrailingWhitespace, m.height};
}

// Déclare une zone active et dit si la souris est dessus.
bool Zone(D2D1_RECT_F r, Do what, int arg, float radius = 8) {
    Hit h{r, what, arg};
    p->hits.push_back(h);
    if (p->keyboard && GetFocus() == p->hwnd && h.Same(p->focus)) {
        auto o = D2D1::RectF(r.left - 2, r.top - 2, r.right + 2, r.bottom + 2);
        p->rt->DrawRoundedRectangle(D2D1::RoundedRect(o, radius + 2, radius + 2), Accent(o.left, o.right), 2);
    }
    return h.Same(p->hot);
}

// Bouton avec texte ; `x` est son bord gauche, renvoie son bord droit.
float Button(float x, float y, std::wstring_view label, Do what, bool primary = false, int arg = 0) {
    float w = Measure(label, p->button.Get(), 1000).width + 32;
    auto r = D2D1::RectF(x, y, x + w, y + 34);
    bool hot = Zone(r, what, arg);
    if (primary)
        Fill(r, 8, Accent(x, x + w, hot ? 0.86f : 1));
    else
        Fill(r, 8, Brush(hot ? p->strong : p->line));
    Text(label, p->button.Get(), r, primary ? Rgb(0xFFFFFF) : p->ink);
    return r.right;
}

// Petit bouton d'une carte ; `right` est son bord droit, renvoie celui du suivant.
float Icon(float right, float y, wchar_t glyph, Do what, int arg, bool enabled = true) {
    auto r = D2D1::RectF(right - 32, y + kCard / 2 - 16, right, y + kCard / 2 + 16);
    bool hot = enabled && Zone(r, what, arg);
    if (hot)
        Fill(r, 8, Brush(what == Do::Remove || what == Do::Restore ? Rgb(kRed, 0.9f) : p->strong));
    auto c = hot && (what == Do::Remove || what == Do::Restore) ? Rgb(0xFFFFFF) : p->ink;
    c.a = enabled ? 1 : 0.25f;
    Glyph(glyph, p->glyphSmall.Get(), r, c);
    return r.left - 2;
}

void Toggle(float right, float middle, bool on, Do what, int arg) {
    auto r = D2D1::RectF(right - 42, middle - 11, right, middle + 11);
    bool hot = Zone(r, what, arg, 11);
    if (on)
        Fill(r, 11, Accent(r.left, r.right, hot ? 0.86f : 1));
    else {
        Fill(r, 11, Brush(hot ? p->strong : p->line));
        p->rt->DrawRoundedRectangle(D2D1::RoundedRect(r, 11, 11), Brush(p->muted), 1);
    }
    float x = on ? r.right - 11 : r.left + 11;
    p->rt->FillEllipse(D2D1::Ellipse({x, middle}, 7, 7), Brush(on ? Rgb(0xFFFFFF) : p->muted));
}

struct Area {
    float left, right, y;
    float Width() const { return right - left; }
};

void Heading(Area& a, std::wstring_view title, std::wstring_view about) {
    Text(title, p->title.Get(), D2D1::RectF(a.left, a.y, a.right, a.y + 36), p->ink);
    a.y += 42;
    if (!about.empty()) {
        float h = Measure(about, p->wrap.Get(), a.Width()).height;
        Text(about, p->wrap.Get(), D2D1::RectF(a.left, a.y, a.right, a.y + h + 2), p->muted);
        a.y += h + 18;
    }
}

void Section(Area& a, std::wstring_view title) {
    a.y += 20;
    Text(title, p->head.Get(), D2D1::RectF(a.left, a.y, a.right, a.y + 24), p->ink);
    a.y += 32;
}

void Card(const Area& a) {
    Fill(D2D1::RectF(a.left, a.y, a.right, a.y + kCard), 9, Brush(p->card));
}

void Lines(const Area& a, float left, float right, std::wstring_view name, std::wstring_view detail, bool bad = false) {
    Text(name, app->name.Get(), D2D1::RectF(left, a.y + 8, right, a.y + 31), p->ink);
    Text(detail, bad ? p->fine.Get() : app->path.Get(), D2D1::RectF(left, a.y + 30, right, a.y + 50),
         bad ? Rgb(p->dark ? 0xFF8A8D : 0xC4262B) : p->muted);
}

void DrawFavorites(Area& a) {
    Heading(a, L"Favoris", L"Ils s'affichent dès l'ouverture de la barre, dans cet ordre. Pour en ajouter un depuis la barre : "
                           L"l'étoile du résultat, ou Ctrl+D.");
    Button(a.left, a.y, L"Ajouter un favori", Do::Add, true);
    a.y += 34 + 18;
    int n = static_cast<int>(p->favorites.size());
    for (int i = 0; i < n; ++i) {
        auto& f = p->favorites[i];
        Card(a);
        auto box = D2D1::RectF(a.left + 14, a.y + 13, a.left + 46, a.y + 45);
        const Entry* e = Known(f);
        ID2D1Bitmap* bitmap = nullptr;
        if (e && !e->icon.empty()) {
            auto [it, fresh] = p->icons.try_emplace(e->icon);
            if (fresh)
                RequestIcon(e->icon);
            bitmap = it->second.Get();
        }
        if (bitmap)
            p->rt->DrawBitmap(bitmap, box);
        else
            Glyph(f.game ? 0xE7FC : f.target.find(L"://") != f.target.npos ? 0xE774 : 0xE734, p->glyph.Get(), box, p->muted);
        float right = a.right - 10;
        right = Icon(right, a.y, 0xE74D, Do::Remove, i);
        right = Icon(right, a.y, 0xE70F, Do::Edit, i);
        right = Icon(right, a.y, 0xE70D, Do::Down, i, i + 1 < n);
        right = Icon(right, a.y, 0xE70E, Do::Up, i, i > 0);
        bool bad = p->missing[i];
        std::wstring detail = bad ? L"Introuvable : " + f.target : f.target;
        if (!bad && e && Fold(f.target) == Fold(f.name))
            detail = PathOf(*e).empty() ? L"Trouvé par Hop" : std::wstring(PathOf(*e));
        if (!bad && f.game)
            detail = L"Jeu  ·  " + detail;
        Lines(a, a.left + 60, right - 8, f.name, detail, bad);
        a.y += kCard + kGap;
    }
    if (!n) {
        Card(a);
        Text(L"Aucun favori pour l'instant.", p->body.Get(), D2D1::RectF(a.left + 18, a.y, a.right, a.y + kCard), p->muted);
        a.y += kCard;
    }
}

// Champ de texte : le cadre est dessiné ici, le contrôle Windows est posé dedans.
void Field(HWND edit, D2D1_RECT_F r) {
    bool on = GetFocus() == edit;
    Fill(r, 8, Brush(p->card));
    auto edge = D2D1::RoundedRect(D2D1::RectF(r.left + .5f, r.top + .5f, r.right - .5f, r.bottom - .5f), 8, 8);
    if (on)
        p->rt->DrawRoundedRectangle(edge, Accent(r.left, r.right), 2);
    else
        p->rt->DrawRoundedRectangle(edge, Brush(p->strong), 1);
    RECT want{P(r.left + 12), P(r.top + 9), P(r.right - 12), P(r.bottom - 7)}, now;
    GetWindowRect(edit, &now);
    MapWindowPoints(nullptr, p->hwnd, reinterpret_cast<POINT*>(&now), 2);
    if (!EqualRect(&want, &now))
        SetWindowPos(edit, nullptr, want.left, want.top, want.right - want.left, want.bottom - want.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
}

void DrawEditor(Area& a) {
    Heading(a, p->edited < 0 ? L"Nouveau favori" : L"Modifier le favori", L"");
    a.y += 6;
    Text(L"Nom", p->head.Get(), D2D1::RectF(a.left, a.y, a.right, a.y + 22), p->ink);
    a.y += 28;
    Field(p->name, D2D1::RectF(a.left, a.y, a.right, a.y + 40));
    a.y += 40 + 20;
    Text(L"Cible", p->head.Get(), D2D1::RectF(a.left, a.y, a.right, a.y + 22), p->ink);
    a.y += 28;
    Field(p->target, D2D1::RectF(a.left, a.y, a.right, a.y + 40));
    a.y += 40 + 10;
    float x = Button(a.left, a.y, L"Choisir un fichier…", Do::File);
    Button(x + 8, a.y, L"Choisir un dossier…", Do::Folder);
    a.y += 34 + 12;
    std::wstring_view help = L"Un programme, un fichier, un dossier, une adresse (https://…) ou le nom d'une appli que Hop trouve déjà.";
    float h = Measure(help, p->wrap.Get(), a.Width()).height;
    Text(help, p->wrap.Get(), D2D1::RectF(a.left, a.y, a.right, a.y + h + 2), p->muted);
    a.y += h + 18;
    Card(a);
    Lines(a, a.left + 18, a.right - 70, L"Ranger parmi les jeux", L"Il sort quand tu tapes « jeux »");
    Toggle(a.right - 18, a.y + kCard / 2, p->game, Do::Game, 0);
    a.y += kCard + 18;
    if (!p->error.empty()) {
        Text(p->error, p->body.Get(), D2D1::RectF(a.left, a.y, a.right, a.y + 22), Rgb(p->dark ? 0xFF8A8D : 0xC4262B));
        a.y += 32;
    }
    x = Button(a.left, a.y, L"Enregistrer", Do::Save, true);
    Button(x + 8, a.y, L"Annuler", Do::Cancel);
    a.y += 34;
}

void DrawDisks(Area& a) {
    Heading(a, L"Disques", L"Hop y cherche les programmes, versions portables comprises. Les applis du menu Démarrer et les jeux "
                           L"installés restent trouvés, même sur un disque ignoré.");
    for (size_t i = 0; i < p->disks.size(); ++i) {
        auto& d = p->disks[i];
        Card(a);
        Glyph(0xEDA2, p->glyph.Get(), D2D1::RectF(a.left + 14, a.y, a.left + 46, a.y + kCard), p->muted);
        Lines(a, a.left + 60, a.right - 76, d.name, d.detail);
        Toggle(a.right - 18, a.y + kCard / 2, p->options.drives.find(d.root[0]) == std::wstring::npos, Do::Drive,
               static_cast<int>(i));
        a.y += kCard + kGap;
    }
    a.y += 8;
    float x = Button(a.left, a.y, app->scanning ? L"Recommencer l'analyse" : L"Analyser maintenant", Do::Rescan);
    std::wstring state = L"Analyse terminée";
    if (app->scanning) {
        state = L"Analyse en cours";
        if (app->scanDrive)
            state = std::wstring(L"Analyse de ") + app->scanDrive + L":  ·  " + std::to_wstring(app->scanPermille / 10) + L" %";
    }
    Text(state, p->body.Get(), D2D1::RectF(x + 14, a.y, a.right, a.y + 34), p->muted);
    a.y += 34;
    if (app->scanning) {
        a.y += 10;
        Fill(D2D1::RectF(a.left, a.y, a.right, a.y + 4), 2, Brush(p->line));
        if (float w = a.Width() * app->scanPermille / 1000.f; w > 4)
            Fill(D2D1::RectF(a.left, a.y, a.left + w, a.y + 4), 2, Accent(a.left, a.right));
    }

    a.y += 8;
    Section(a, L"Dossiers ignorés");
    for (size_t i = 0; i < p->options.folders.size(); ++i) {
        Card(a);
        Glyph(0xE8B7, p->glyph.Get(), D2D1::RectF(a.left + 14, a.y, a.left + 46, a.y + kCard), p->muted);
        float right = Icon(a.right - 10, a.y, 0xE74D, Do::Restore, static_cast<int>(i));
        auto path = std::wstring_view(p->options.folders[i]);
        path.remove_suffix(1);
        Text(path, p->body.Get(), D2D1::RectF(a.left + 60, a.y, right - 8, a.y + kCard), p->ink);
        a.y += kCard + kGap;
    }
    Button(a.left, a.y + 2, L"Ignorer un dossier…", Do::Ignore);
    a.y += 36;
}

void DrawGeneral(Area& a) {
    Heading(a, L"Général", L"");
    a.y += 4;
    Card(a);
    Lines(a, a.left + 18, a.right - 76, L"Lancer avec Windows", L"Hop attend près de l'horloge, prêt à s'ouvrir");
    Toggle(a.right - 18, a.y + kCard / 2, StartsWithWindows(), Do::Startup, 0);
    a.y += kCard + kGap;
    Card(a);
    Lines(a, a.left + 18, a.right - 180, L"Ouvrir la barre",
          app->hotkey == L"Alt+Espace" ? L"Depuis n'importe où" : L"Alt+Espace est déjà pris par un autre programme");
    p->body->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    Text(app->hotkey.empty() ? L"Aucun raccourci" : app->hotkey, p->body.Get(),
         D2D1::RectF(a.right - 180, a.y, a.right - 18, a.y + kCard), p->ink);
    p->body->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    a.y += kCard + kGap;
    Card(a);
    float w = Measure(L"Effacer…", p->button.Get(), 1000).width + 32;
    Lines(a, a.left + 18, a.right - w - 26, L"Historique des lancements", L"Il sert à classer les résultats, et ne quitte pas ce PC");
    Button(a.right - 12 - w, a.y + 12, L"Effacer…", Do::Forget);
    a.y += kCard + kGap;
    Card(a);
    const std::wstring version = update::Available();
    const wchar_t* label = version.empty() ? L"Rechercher…" : L"Installer…";
    w = Measure(label, p->button.Get(), 1000).width + 32;
    Lines(a, a.left + 18, a.right - w - 26, version.empty() ? L"Mises à jour" : L"Hop " + version + L" est disponible",
          L"Vous avez la version " HOP_VERSION);
    Button(a.right - 12 - w, a.y + 12, label, Do::Update, !version.empty());
    a.y += kCard + kGap;
    Card(a);
    Lines(a, a.left + 18, a.right - 76, L"Vérifier une fois par jour", L"Hop demande la dernière version à GitHub, sans rien envoyer sur vous");
    Toggle(a.right - 18, a.y + kCard / 2, DailyUpdates(), Do::Daily, 0);
    a.y += kCard;
}

void DrawSide(float height) {
    p->rt->FillRectangle(D2D1::RectF(0, 0, kSide, height), Brush(p->side));
    p->rt->FillRectangle(D2D1::RectF(kSide - 1, 0, kSide, height), Brush(p->line));
    constexpr struct {
        wchar_t glyph;
        const wchar_t* name;
    } kPages[] = {{0xE734, L"Favoris"}, {0xEDA2, L"Disques"}, {0xE713, L"Général"}};
    for (int i = 0; i < 3; ++i) {
        auto r = D2D1::RectF(12, 24 + i * 44.f, kSide - 12, 24 + i * 44.f + 40);
        bool on = static_cast<int>(p->page) == i, hot = Zone(r, Do::Go, i);
        if (on)
            Fill(r, 8, Accent(r.left, r.right, p->dark ? 0.28f : 0.20f));
        else if (hot)
            Fill(r, 8, Brush(p->line));
        Glyph(kPages[i].glyph, p->glyphSmall.Get(), D2D1::RectF(r.left + 6, r.top, r.left + 38, r.bottom), p->ink);
        if (i == 2 && !update::Available().empty())
            p->rt->FillEllipse(D2D1::Ellipse({r.right - 16, (r.top + r.bottom) / 2}, 4, 4), Accent(r.right - 20, r.right - 12));
        Text(kPages[i].name, app->name.Get(), D2D1::RectF(r.left + 44, r.top, r.right, r.bottom), p->ink);
    }
    Text(L"Hop " HOP_VERSION, p->fine.Get(), D2D1::RectF(24, height - 40, kSide - 12, height - 16), p->muted);
}

bool EnsureTarget() {
    if (p->rt)
        return true;
    RECT r;
    GetClientRect(p->hwnd, &r);
    float dpi = static_cast<float>(p->dpi);
    D2D1_GRADIENT_STOP stops[] = {{0, Rgb(kBlue)}, {1, Rgb(kTeal)}};
    ComPtr<ID2D1GradientStopCollection> c;
    if (FAILED(app->d2d->CreateHwndRenderTarget(
            D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(), dpi, dpi),
            D2D1::HwndRenderTargetProperties(p->hwnd, D2D1::SizeU(r.right, r.bottom)), &p->rt)) ||
        FAILED(p->rt->CreateSolidColorBrush(Rgb(0), &p->brush)) ||
        FAILED(p->rt->CreateGradientStopCollection(stops, 2, &c)) ||
        FAILED(p->rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {1, 0}), c.Get(), &p->accent))) {
        p->rt.Reset();
        return false;
    }
    return true;
}

void ClampScroll() {
    p->scroll = std::clamp(p->scroll, 0.f, std::max(0.f, p->height - Size().height));
}

void PaintPanel() {
    PAINTSTRUCT ps;
    BeginPaint(p->hwnd, &ps);
    if (EnsureTarget()) {
        auto size = Size();
        p->hits.clear();
        p->rt->BeginDraw();
        p->rt->Clear(p->back);
        DrawSide(size.height);
        p->rt->PushAxisAlignedClip(D2D1::RectF(kSide, 0, size.width, size.height), D2D1_ANTIALIAS_MODE_ALIASED);
        Area a{kSide + kMargin, std::min(size.width - kMargin, kSide + kMargin + kMaxContent), 24 - p->scroll};
        if (p->editing)
            DrawEditor(a);
        else if (p->page == Page::Favorites)
            DrawFavorites(a);
        else if (p->page == Page::Disks)
            DrawDisks(a);
        else
            DrawGeneral(a);
        p->height = a.y + p->scroll + 28;
        if (p->height > size.height + 1) {
            float h = size.height * size.height / p->height, y = size.height * p->scroll / p->height;
            Fill(D2D1::RectF(size.width - 8, y + 3, size.width - 4, y + h - 3), 2, Brush(p->strong));
        }
        p->rt->PopAxisAlignedClip();
        if (p->rt->EndDraw() == D2DERR_RECREATE_TARGET) {
            p->icons.clear();
            p->brush.Reset();
            p->accent.Reset();
            p->rt.Reset();
            Redraw();
        }
    }
    EndPaint(p->hwnd, &ps);
    if (float before = p->scroll; ClampScroll(), before != p->scroll)
        Redraw();
}

void ApplyPalette() {
    DWORD light = 1, size = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    p->dark = !light;
    COLORREF caption, field;
    if (p->dark) {
        p->back = Rgb(0x191A1D), p->side = Rgb(0x141517), p->card = Rgb(0x232529), p->ink = Rgb(0xFFFFFF);
        p->muted = Rgb(0xAEB3BD), p->line = Rgb(0xFFFFFF, 0.08f), p->strong = Rgb(0xFFFFFF, 0.17f);
        caption = RGB(0x14, 0x15, 0x17), field = RGB(0x23, 0x25, 0x29);
    } else {
        p->back = Rgb(0xF6F7F9), p->side = Rgb(0xECEEF2), p->card = Rgb(0xFFFFFF), p->ink = Rgb(0x15171A);
        p->muted = Rgb(0x565C67), p->line = Rgb(0x000000, 0.07f), p->strong = Rgb(0x000000, 0.15f);
        caption = RGB(0xEC, 0xEE, 0xF2), field = RGB(0xFF, 0xFF, 0xFF);
    }
    if (p->field)
        DeleteObject(p->field);
    p->field = CreateSolidBrush(field);
    BOOL dark = p->dark;
    DwmSetWindowAttribute(p->hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    DwmSetWindowAttribute(p->hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));
    Redraw();
}

void ApplyDpi() {
    if (p->font)
        DeleteObject(p->font);
    p->font = CreateFontW(-P(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                          L"Segoe UI Variable Text");
    for (HWND e : {p->name, p->target})
        SendMessageW(e, WM_SETFONT, reinterpret_cast<WPARAM>(p->font), TRUE);
    if (p->rt)
        p->rt->SetDpi(static_cast<float>(p->dpi), static_cast<float>(p->dpi));
    Redraw();
}

// --- Actions ---

std::wstring TextOf(HWND h) {
    std::wstring s(GetWindowTextLengthW(h) + 1, 0);
    s.resize(GetWindowTextW(h, s.data(), static_cast<int>(s.size())));
    size_t a = s.find_first_not_of(L" \t\""), b = s.find_last_not_of(L" \t\"");
    return a == s.npos ? std::wstring() : s.substr(a, b - a + 1);
}

void ShowEditor(bool on, int index = -1) {
    p->editing = on;
    p->edited = index;
    p->error.clear();
    p->scroll = 0;
    if (on) {
        Favorite f = index < 0 ? Favorite{} : p->favorites[index];
        SetWindowTextW(p->name, f.name.c_str());
        SetWindowTextW(p->target, f.target.c_str());
        p->game = f.game;
        Redraw();
        UpdateWindow(p->hwnd);  // place les champs avant de les montrer
    }
    for (HWND e : {p->name, p->target})
        ShowWindow(e, on ? SW_SHOW : SW_HIDE);
    SetFocus(on ? p->name : p->hwnd);
    if (on)
        SendMessageW(p->name, EM_SETSEL, 0, -1);
    Redraw();
}

std::wstring Pick(bool folder, const wchar_t* title) {
    ComPtr<IFileOpenDialog> dialog;
    ComPtr<IShellItem> item;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        return {};
    dialog->SetTitle(title);
    dialog->SetOptions(FOS_FORCEFILESYSTEM | FOS_NODEREFERENCELINKS | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
    PWSTR raw = nullptr;
    if (FAILED(dialog->Show(p->hwnd)) || FAILED(dialog->GetResult(&item)) ||
        FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw)))
        return {};
    std::wstring out = raw;
    CoTaskMemFree(raw);
    return out;
}

void PickTarget(bool folder) {
    auto path = Pick(folder, folder ? L"Hop : choisir un dossier" : L"Hop : choisir un fichier");
    if (path.empty())
        return;
    SetWindowTextW(p->target, path.c_str());
    if (TextOf(p->name).empty()) {
        std::filesystem::path f(path);
        SetWindowTextW(p->name, (folder ? f.filename() : f.stem()).c_str());
    }
    p->error.clear();
}

void SaveEditor() {
    Favorite f{TextOf(p->name), TextOf(p->target), p->game};
    auto key = Fold(f.name);
    bool sameTarget = p->edited >= 0 && p->favorites[p->edited].target == f.target;
    p->error.clear();
    if (key.empty())
        p->error = L"Donne un nom au favori.";
    else if (f.target.empty())
        p->error = L"Choisis ce que le favori doit ouvrir.";
    else if (!sameTarget && !Reachable(f.target))
        p->error = L"Hop ne trouve pas cette cible.";
    for (int i = 0; i < static_cast<int>(p->favorites.size()); ++i)
        if (p->error.empty() && i != p->edited && Fold(p->favorites[i].name) == key)
            p->error = L"Un autre favori porte déjà ce nom.";
    if (!p->error.empty()) {
        Redraw();
        return;
    }
    if (p->edited < 0)
        p->favorites.push_back(std::move(f));
    else
        p->favorites[p->edited] = std::move(f);
    FavoritesChanged();
    ShowEditor(false);
}

void Act(const Hit& h) {
    auto i = static_cast<size_t>(h.arg);
    auto& favs = p->favorites;
    switch (h.what) {
    case Do::Go:
        if (p->editing)
            ShowEditor(false);
        p->page = static_cast<Page>(h.arg);
        p->scroll = 0;
        break;
    case Do::Add: ShowEditor(true); break;
    case Do::Edit: ShowEditor(true, h.arg); break;
    case Do::Remove:
        if (i < favs.size() && Confirm((L"Retirer « " + favs[i].name + L" » des favoris ?\nLe programme ou le fichier n'est pas supprimé.").c_str())) {
            favs.erase(favs.begin() + h.arg);
            FavoritesChanged();
        }
        break;
    case Do::Up:
    case Do::Down: {
        size_t j = h.what == Do::Up ? i - 1 : i + 1;
        if (i < favs.size() && j < favs.size()) {
            std::swap(favs[i], favs[j]);
            p->focus.arg = static_cast<int>(j);  // au clavier, le focus suit la ligne déplacée
            FavoritesChanged();
        }
        break;
    }
    case Do::File: PickTarget(false); break;
    case Do::Folder: PickTarget(true); break;
    case Do::Game: p->game = !p->game; break;
    case Do::Save: SaveEditor(); break;
    case Do::Cancel: ShowEditor(false); break;
    case Do::Drive:
        if (i < p->disks.size()) {
            wchar_t c = p->disks[i].root[0];
            size_t at = p->options.drives.find(c);
            if (at == std::wstring::npos)
                p->options.drives += c;
            else
                p->options.drives.erase(at, 1);
            OptionsChanged(at != std::wstring::npos);
        }
        break;
    case Do::Ignore: {
        auto path = Pick(true, L"Hop : dossier à ignorer");
        if (!IsLocalPath(path))
            break;
        if (!path.ends_with(L'\\'))
            path += L'\\';
        if (!p->options.Skips(path)) {
            p->options.folders.push_back(path);
            OptionsChanged(false);
        }
        break;
    }
    case Do::Restore:
        if (i < p->options.folders.size()) {
            p->options.folders.erase(p->options.folders.begin() + h.arg);
            OptionsChanged(true);
        }
        break;
    case Do::Rescan: Rescan(); break;
    case Do::Startup: ToggleStartup(); break;
    case Do::Forget:
        if (Confirm(L"Effacer l'historique des lancements ?\nHop oubliera l'ordre appris et les jeux lancés depuis la barre."))
            app->usage.Clear();
        break;
    case Do::Update: SearchUpdate(p->hwnd); return;
    case Do::Daily: ToggleDailyUpdates(); break;
    case Do::None: break;
    }
    Redraw();
}

const Hit* HitAt(LPARAM l) {
    float x = D(GET_X_LPARAM(l)), y = D(GET_Y_LPARAM(l));
    for (auto& h : p->hits)
        if (x >= h.area.left && x < h.area.right && y >= h.area.top && y < h.area.bottom)
            return &h;
    return nullptr;
}

// Tabulation : zones dessinées, dans l'ordre ; les champs de texte s'intercalent avant le contenu de l'éditeur.
void MoveFocus(int step) {
    if (p->hits.empty())
        return;
    p->keyboard = true;
    constexpr int kPagesCount = 3;
    int n = static_cast<int>(p->hits.size()), at = -1;
    for (int i = 0; i < n; ++i)
        if (p->hits[i].Same(p->focus))
            at = i;
    int next = at < 0 ? (step > 0 ? 0 : n - 1) : at + step;
    if (p->editing && ((step > 0 && at == kPagesCount - 1) || (step < 0 && next == kPagesCount - 1 && at >= 0))) {
        SetFocus(step > 0 ? p->name : p->target);
        Redraw();
        return;
    }
    p->focus = p->hits[(next + n) % n];
    if (p->focus.what != Do::Go) {
        float h = Size().height;
        if (p->focus.area.top < 20)
            p->scroll += p->focus.area.top - 20;
        else if (p->focus.area.bottom > h - 20)
            p->scroll += p->focus.area.bottom - h + 20;
        ClampScroll();
    }
    Redraw();
}

LRESULT CALLBACK FieldProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_KEYDOWN) {
        bool back = GetKeyState(VK_SHIFT) < 0;
        if (w == VK_TAB) {
            if ((h == p->name) != back)
                SetFocus(back ? p->name : p->target);
            else {
                // Sortie des champs : vers le bouton suivant, ou vers le menu de gauche.
                p->focus = back ? Hit{{}, Do::Go, 2} : Hit{{}, Do::File, 0};
                p->keyboard = true;
                SetFocus(p->hwnd);
            }
            return 0;
        }
        if (w == VK_RETURN) {
            SaveEditor();
            return 0;
        }
        if (w == VK_ESCAPE) {
            ShowEditor(false);
            return 0;
        }
    }
    if (m == WM_CHAR && (w == VK_TAB || w == VK_RETURN || w == VK_ESCAPE))
        return 0;
    LRESULT r = DefSubclassProc(h, m, w, l);
    if (m == WM_SETFOCUS || m == WM_KILLFOCUS)
        Redraw();
    return r;
}

LRESULT CALLBACK PanelProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (!p || p->hwnd != h)
        return DefWindowProcW(h, m, w, l);
    switch (m) {
    case WM_PAINT: PaintPanel(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE:
        if (p->rt)
            p->rt->Resize(D2D1::SizeU(LOWORD(l), HIWORD(l)));
        Redraw();
        return 0;
    case WM_GETMINMAXINFO: {
        RECT r{0, 0, P(700), P(460)};
        AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, p->dpi);
        reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize = {r.right - r.left, r.bottom - r.top};
        return 0;
    }
    case WM_DPICHANGED: {
        p->dpi = HIWORD(w);
        auto* r = reinterpret_cast<RECT*>(l);
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        ApplyDpi();
        return 0;
    }
    case WM_SETTINGCHANGE: ApplyPalette(); return 0;
    case WM_ACTIVATE:
        if (LOWORD(w) != WA_INACTIVE && !p->editing) {
            Load();  // un favori a pu être ajouté depuis la barre
            Redraw();
        }
        break;
    case WM_CTLCOLOREDIT:
        SetTextColor(reinterpret_cast<HDC>(w), p->dark ? RGB(255, 255, 255) : RGB(0x15, 0x17, 0x1A));
        SetBkColor(reinterpret_cast<HDC>(w), p->dark ? RGB(0x23, 0x25, 0x29) : RGB(255, 255, 255));
        return reinterpret_cast<LRESULT>(p->field);
    case WM_SETFOCUS:
    case WM_KILLFOCUS: Redraw(); return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT && reinterpret_cast<HWND>(w) == h) {
            SetCursor(LoadCursorW(nullptr, p->hot.what != Do::None ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE: {
        auto* at = HitAt(l);
        Hit now = at ? *at : Hit{};
        if (!now.Same(p->hot)) {
            p->hot = now;
            Redraw();
        }
        TRACKMOUSEEVENT leave{sizeof(leave), TME_LEAVE, h, 0};
        TrackMouseEvent(&leave);
        return 0;
    }
    case WM_MOUSELEAVE:
        p->hot = {};
        Redraw();
        return 0;
    case WM_LBUTTONDOWN: {
        auto* at = HitAt(l);
        p->down = at ? *at : Hit{};
        p->keyboard = false;
        SetFocus(h);
        return 0;
    }
    case WM_LBUTTONUP:
        if (auto* at = HitAt(l); at && at->Same(p->down)) {
            Hit hit = *at;  // l'action peut redessiner et vider la liste
            p->focus = hit;
            p->down = {};
            Act(hit);
        }
        return 0;
    case WM_MOUSEWHEEL:
        p->scroll -= GET_WHEEL_DELTA_WPARAM(w) * 0.7f;
        ClampScroll();
        Redraw();
        return 0;
    case WM_KEYDOWN:
        switch (w) {
        case VK_TAB: MoveFocus(GetKeyState(VK_SHIFT) < 0 ? -1 : 1); return 0;
        case VK_DOWN: MoveFocus(1); return 0;
        case VK_UP: MoveFocus(-1); return 0;
        case VK_RETURN:
        case VK_SPACE:
            if (!(l & (1 << 30)) && p->keyboard)
                for (auto& hit : p->hits)
                    if (hit.Same(p->focus)) {
                        Act(Hit(hit));
                        break;
                    }
            return 0;
        case VK_ESCAPE:
            if (p->editing)
                ShowEditor(false);
            else
                DestroyWindow(h);
            return 0;
        }
        break;
    case WM_DESTROY:
        DeleteObject(p->font);
        DeleteObject(p->field);
        p->hwnd = nullptr;
        p.reset();
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

ComPtr<IDWriteTextFormat> Centered(ComPtr<IDWriteTextFormat> f) {
    if (f)
        f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    return f;
}

}  // namespace

void OpenSettings() {
    if (p) {
        if (IsIconic(p->hwnd))
            ShowWindow(p->hwnd, SW_RESTORE);
        SetForegroundWindow(p->hwnd);
        return;
    }
    HINSTANCE inst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = PanelProc;
        wc.hInstance = inst;
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
        wc.lpszClassName = kSettingsClass;
        registered = RegisterClassExW(&wc) != 0;
    }
    POINT at;
    GetCursorPos(&at);
    HMONITOR monitor = MonitorFromPoint(at, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(monitor, &mi);
    UINT dpi = 96, same = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &same);

    p = std::make_unique<Panel>();
    p->dpi = dpi;
    RECT r{0, 0, P(860), P(620)};
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    int w = std::min<int>(r.right - r.left, mi.rcWork.right - mi.rcWork.left);
    int h = std::min<int>(r.bottom - r.top, mi.rcWork.bottom - mi.rcWork.top);
    p->hwnd = CreateWindowExW(0, kSettingsClass, L"Réglages de Hop", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                              (mi.rcWork.left + mi.rcWork.right - w) / 2, (mi.rcWork.top + mi.rcWork.bottom - h) / 2, w, h,
                              nullptr, nullptr, inst, nullptr);
    if (!p->hwnd) {
        p.reset();
        return;
    }
    for (auto [edit, limit] : {std::pair{&p->name, 100}, std::pair{&p->target, 1000}}) {
        *edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, p->hwnd, nullptr, inst, nullptr);
        SendMessageW(*edit, EM_LIMITTEXT, limit, 0);
        SetWindowSubclass(*edit, FieldProc, 1, 0);
    }
    constexpr const wchar_t *kText = L"Segoe UI Variable Text", *kSmall = L"Segoe UI Variable Small";
    p->title = MakeFormat(L"Segoe UI Variable Display", 25, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    p->head = MakeFormat(kText, 14, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    p->body = MakeFormat(kText, 14);
    p->fine = MakeFormat(kSmall, 12);
    p->wrap = MakeFormat(kText, 13);
    p->button = Centered(MakeFormat(kText, 14, DWRITE_FONT_WEIGHT_MEDIUM));
    p->glyph = Centered(MakeFormat(L"Segoe Fluent Icons", 20));
    p->glyphSmall = Centered(MakeFormat(L"Segoe Fluent Icons", 15));
    if (!p->title || !p->head || !p->body || !p->fine || !p->wrap || !p->button || !p->glyph || !p->glyphSmall) {
        DestroyWindow(p->hwnd);
        return;
    }
    p->wrap->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    p->wrap->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    ApplyPalette();
    ApplyDpi();
    Load();
    ShowWindow(p->hwnd, SW_SHOW);
    SetForegroundWindow(p->hwnd);
}

// Appelée quand l'index ou l'analyse avance ; `loaded` : les listes ont changé, pas seulement l'avancement.
void RefreshSettings(bool loaded) {
    if (!p)
        return;
    if (loaded && !p->editing)
        Load();
    Redraw();
}

void AddSettingsIcon(const std::wstring& path, const std::vector<uint32_t>& square) {
    if (!p || !p->icons.contains(path) || !EnsureTarget())
        return;
    p->icons[path] = MakeBitmap(p->rt.Get(), square);
    Redraw();
}

}  // namespace hop::ui
