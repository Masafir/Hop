// Dessin Direct2D, en rendu logiciel : aucune mémoire vidéo prise aux jeux. Windows floute ce qui est
// derrière la fenêtre ; le voile, les couleurs ravivées et les reflets sont peints ici.
#include "ui/app.h"
#include "ui/update.h"

#include <dwmapi.h>

#include <algorithm>

namespace hop::ui {
namespace {

constexpr uint32_t kBlue = 0x3B82F6, kTeal = 0x1FC7B6;

D2D1_COLOR_F Color(uint32_t rgb, float a = 1) {
    return D2D1::ColorF(rgb, a);
}
D2D1_RECT_F Rect(float l, float t, float r, float b) {
    return D2D1::RectF(l, t, r, b);
}
ID2D1SolidColorBrush* Brush(D2D1_COLOR_F c) {
    app->brush->SetColor(c);
    return app->brush.Get();
}
ID2D1LinearGradientBrush* Accent(float left, float right, float opacity = 1) {
    app->accent->SetStartPoint({left, 0});
    app->accent->SetEndPoint({right, 0});
    app->accent->SetOpacity(opacity);
    return app->accent.Get();
}
void Text(std::wstring_view s, IDWriteTextFormat* f, D2D1_RECT_F r, ID2D1Brush* b) {
    app->target->DrawText(s.data(), static_cast<UINT32>(s.size()), f, r, b, D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
ComPtr<IDWriteTextLayout> Layout(std::wstring_view s, IDWriteTextFormat* f, float height) {
    ComPtr<IDWriteTextLayout> l;
    app->dwrite->CreateTextLayout(s.data(), static_cast<UINT32>(s.size()), f, 10000, height, &l);
    return l;
}
float Width(IDWriteTextLayout* l) {
    DWRITE_TEXT_METRICS m{};
    if (l)
        l->GetMetrics(&m);
    return m.widthIncludingTrailingWhitespace;
}
float CaretX(IDWriteTextLayout* l, UINT32 index) {
    float x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS m{};
    if (l)
        l->HitTestTextPosition(index, FALSE, &x, &y, &m);
    return x;
}

const wchar_t* Label(const Entry& e, std::wstring& storage) {
    switch (e.kind) {
    case Kind::Game:
        storage = e.source.empty() ? L"Jeu" : L"Jeu · " + e.source;
        return storage.c_str();
    case Kind::Command: return L"Commande";
    case Kind::Setting: return L"Paramètre";
    case Kind::File: return L"Bureau";
    case Kind::Calc: return L"Calcul";
    case Kind::Web: return L"Web";
    default: return e.scanned ? L"Programme" : e.source.empty() ? L"Application" : e.source.c_str();
    }
}

wchar_t Glyph(const Entry& e) {
    if (e.target == L"hop:shutdown") return 0xE7E8;
    if (e.target == L"hop:reboot") return 0xE72C;
    if (e.target == L"hop:sleep") return 0xE708;
    if (e.target == L"hop:lock") return 0xE72E;
    if (e.target == L"hop:empty") return 0xE74D;
    if (e.target == L"hop:settings") return 0xE713;
    switch (e.kind) {
    case Kind::Game: return 0xE7FC;
    case Kind::Command: return 0xE756;
    case Kind::Setting: return 0xE713;
    case Kind::File: return 0xE8A5;
    case Kind::Calc: return 0xE8EF;
    case Kind::Web: return 0xE774;
    default: return e.target.find(L"://") != e.target.npos ? 0xE774 : 0xECAA;
    }
}

ID2D1Bitmap* IconFor(const Entry& e) {
    if (e.icon.empty())
        return nullptr;
    auto [it, fresh] = app->icons.try_emplace(e.icon);
    if (fresh)
        RequestIcon(e.icon);
    return it->second.Get();
}

// Flou sans teinte. L'acrylique documenté (DWMWA_SYSTEMBACKDROP_TYPE) impose un voile gris ; cette fonction
// d'user32, non documentée mais stable depuis Windows 10, laisse choisir la couleur. Absente : faux.
bool SetBlur(bool on) {
    struct Policy {
        int state, flags;
        DWORD color;
        int animation;
    };
    struct Data {
        int attribute;
        void* data;
        SIZE_T size;
    };
    using Set = BOOL(WINAPI*)(HWND, Data*);
    static auto set = reinterpret_cast<Set>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute")));
    if (!set)
        return false;
    Policy policy{on ? 4 /* ACCENT_ENABLE_ACRYLICBLURBEHIND */ : 0, 0, 0x01000000, 0};
    Data data{19 /* WCA_ACCENT_POLICY */, &policy, sizeof(policy)};
    return set(app->hwnd, &data);
}

ComPtr<ID2D1GradientStopCollection> Fade(D2D1_COLOR_F from, float to = 0) {
    D2D1_COLOR_F end = from;
    end.a = to;
    D2D1_GRADIENT_STOP stops[] = {{0, from}, {1, end}};
    ComPtr<ID2D1GradientStopCollection> c;
    app->target->CreateGradientStopCollection(stops, 2, &c);
    return c;
}

ComPtr<ID2D1RadialGradientBrush> Glow(uint32_t rgb) {
    ComPtr<ID2D1RadialGradientBrush> b;
    if (auto c = Fade(Color(rgb)))
        app->target->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties({0, 0}, {0, 0}, 1, 1), c.Get(), &b);
    return b;
}

// Le corps du verre : un voile neutre, les couleurs de l'arrière-plan ravivées, un reflet et une tranche
// brillante. Le verre n'a pas de couleur propre.
void DrawGlass() {
    auto& t = app->theme;
    float h = BarHeight();
    app->target->Clear(t.veil);
    if (!t.glass)
        return;
    if (!app->glowLeft)
        app->glowLeft = Glow(t.left), app->glowRight = Glow(t.right);
    auto light = [&](ID2D1RadialGradientBrush* b, float x, float y) {
        if (!b)
            return;
        b->SetCenter({x, y});
        b->SetRadiusX(kWidth * 0.7f);
        b->SetRadiusY(std::max(h * 0.9f, 150.f));
        b->SetOpacity(0.42f);
        app->target->FillRectangle(Rect(0, 0, kWidth, h), b);
    };
    light(app->glowLeft.Get(), kWidth * 0.08f, 0);
    light(app->glowRight.Get(), kWidth * 0.95f, h);
    app->sheen->SetStartPoint({0, 0});
    app->sheen->SetEndPoint({0, kBar * 0.62f});
    app->sheen->SetOpacity(t.dark ? 0.15f : 0.55f);
    app->target->FillRectangle(Rect(0, 0, kWidth, kBar * 0.62f), app->sheen.Get());
    // Tranche : vive en haut, éteinte vers le bas.
    app->sheen->SetEndPoint({0, h * 1.3f});
    app->sheen->SetOpacity(t.dark ? 0.60f : 0.95f);
    app->target->DrawRoundedRectangle(D2D1::RoundedRect(Rect(1.2f, 1.2f, kWidth - 1.2f, h - 1.2f), 7, 7), app->sheen.Get(), 1.2f);
}

// Ce que l'écran montre sous la barre, réduit à quelques cases. Reste en mémoire le temps du calcul.
struct Backdrop {
    float mean = 0, dim = 0, bright = 0;  // luminosité moyenne, des zones sombres, des zones claires (0 à 1)
    uint32_t left = 0, right = 0;
    bool ok = false;
};

uint32_t Vivid(float r, float g, float b) {
    float grey = r * 0.299f + g * 0.587f + b * 0.114f;
    auto boost = [&](float c) { return static_cast<uint32_t>(std::clamp(grey + (c - grey) * 1.7f, 0.f, 255.f)); };
    return boost(r) << 16 | boost(g) << 8 | boost(b);
}

Backdrop Look(const RECT& area) {
    constexpr int W = 16, H = 12;
    Backdrop out;
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB}};
    uint32_t* px = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, reinterpret_cast<void**>(&px), nullptr, 0);
    if (dc && bmp && px) {
        HGDIOBJ old = SelectObject(dc, bmp);
        SetStretchBltMode(dc, HALFTONE);  // moyenne des pixels, comme le flou
        SetBrushOrgEx(dc, 0, 0, nullptr);
        out.ok = StretchBlt(dc, 0, 0, W, H, screen, area.left, area.top, area.right - area.left,
                            area.bottom - area.top, SRCCOPY);
        GdiFlush();
        float lum[W * H], sum[2][3]{};
        for (int i = 0; i < W * H; ++i) {
            float r = static_cast<float>(px[i] >> 16 & 255), g = static_cast<float>(px[i] >> 8 & 255),
                  b = static_cast<float>(px[i] & 255);
            lum[i] = (r * 0.299f + g * 0.587f + b * 0.114f) / 255;
            out.mean += lum[i] / (W * H);
            auto& side = sum[i % W >= W / 2];
            side[0] += r, side[1] += g, side[2] += b;
        }
        std::sort(lum, lum + W * H);
        out.dim = lum[W * H / 10], out.bright = lum[W * H * 9 / 10];
        constexpr float n = W * H / 2;
        out.left = Vivid(sum[0][0] / n, sum[0][1] / n, sum[0][2] / n);
        out.right = Vivid(sum[1][0] / n, sum[1][1] / n, sum[1][2] / n);
        SelectObject(dc, old);
    }
    if (bmp)
        DeleteObject(bmp);
    if (dc)
        DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return out;
}

bool EnsureTarget() {
    if (app->target)
        return true;
    RECT r;
    GetClientRect(app->hwnd, &r);
    float dpi = static_cast<float>(app->dpi);
    auto props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi);
    if (FAILED(app->d2d->CreateHwndRenderTarget(
            props, D2D1::HwndRenderTargetProperties(app->hwnd, D2D1::SizeU(r.right, r.bottom)), &app->target)))
        return false;
    // ClearType suppose un fond opaque : niveaux de gris sur le verre.
    app->target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    D2D1_GRADIENT_STOP stops[] = {{0, Color(kBlue)}, {1, Color(kTeal)}};
    ComPtr<ID2D1GradientStopCollection> collection;
    if (FAILED(app->target->CreateSolidColorBrush(Color(0), &app->brush)) ||
        FAILED(app->target->CreateGradientStopCollection(stops, 2, &collection)) ||
        FAILED(app->target->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {1, 0}),
                                                      collection.Get(), &app->accent))) {
        app->target.Reset();
        return false;
    }
    if (auto white = Fade(Color(0xFFFFFF)))
        app->target->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {0, 1}), white.Get(), &app->sheen);
    if (!app->sheen) {
        app->target.Reset();
        return false;
    }
    return true;
}

float TextRight() {
    return app->scanning ? kWidth - 212 : kWidth - 60;
}

void DrawInput() {
    auto& t = app->theme;
    constexpr wchar_t loupe = 0xE721;
    Text({&loupe, 1}, app->glyph.Get(), Rect(18, 0, 50, kBar), Accent(18, 50));

    constexpr wchar_t gear = 0xE713;
    auto box = Rect(kWidth - 50, kBar / 2 - 17, kWidth - 16, kBar / 2 + 17);
    if (app->hot == Act::Settings)
        app->target->FillRoundedRectangle(D2D1::RoundedRect(box, 9, 9), Brush(t.chip));
    Text({&gear, 1}, app->smallGlyph.Get(), box, Brush(app->hot == Act::Settings ? t.ink : t.muted));
    if (!update::Available().empty())  // une nouvelle version attend dans les réglages
        app->target->FillEllipse(D2D1::Ellipse({box.right - 8, box.top + 8}, 4, 4), Accent(box.right - 12, box.right - 4));
    app->buttons.push_back({box, Act::Settings});

    float right = TextRight();
    app->target->PushAxisAlignedClip(Rect(kTextLeft - 1, 0, right, kBar), D2D1_ANTIALIAS_MODE_ALIASED);
    float x = kTextLeft - app->textScroll;
    if (app->query.empty()) {
        Text(L"Applis, jeux, réglages, calculs…", app->input.Get(), Rect(kTextLeft, 0, right, kBar), Brush(t.muted));
        x = kTextLeft, app->textScroll = 0;
    }
    auto layout = Layout(app->query, app->input.Get(), kBar);
    DWORD a = 0, b = 0;
    SendMessageW(app->edit, EM_GETSEL, reinterpret_cast<WPARAM>(&a), reinterpret_cast<LPARAM>(&b));
    float caret = CaretX(layout.Get(), b), room = right - kTextLeft - 4;
    app->textScroll = std::clamp(app->textScroll, std::max(0.f, caret - room), caret);
    x = kTextLeft - app->textScroll;
    if (a != b)
        app->target->FillRectangle(Rect(x + CaretX(layout.Get(), a), kBar / 2 - 15, x + caret, kBar / 2 + 15),
                                   Accent(x, x + caret, 0.4f));
    if (layout && !app->query.empty())
        app->target->DrawTextLayout({x, 0}, layout.Get(), Brush(t.ink), D2D1_DRAW_TEXT_OPTIONS_NONE);
    if (a == b && app->caretOn)
        app->target->FillRectangle(Rect(x + caret, kBar / 2 - 13, x + caret + 1.6f, kBar / 2 + 13), Brush(t.ink));
    app->target->PopAxisAlignedClip();

    if (Shown())
        app->target->FillRectangle(Rect(0, kBar - 1, kWidth, kBar), Brush(t.line));
    if (app->scanning) {
        std::wstring label = L"Analyse";
        if (app->scanDrive)
            label += std::wstring(L" ") + app->scanDrive + L": · " + std::to_wstring(app->scanPermille / 10) + L" %";
        app->hint->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
        Text(label, app->hint.Get(), Rect(right, 0, kWidth - 60, kBar), Brush(t.muted));
        app->hint->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        app->target->FillRectangle(Rect(0, kBar - 2, kWidth * app->scanPermille / 1000.f, kBar), Accent(0, kWidth));
    }
}

// Bouton rond d'une ligne ; `right` est son bord droit, renvoie celui du suivant.
float RowButton(float right, float y, wchar_t glyph, Act how) {
    auto& t = app->theme;
    auto r = Rect(right - 32, y + kRow / 2 - 16, right, y + kRow / 2 + 16);
    bool hot = app->hot == how;
    auto shape = D2D1::RoundedRect(r, 8, 8);
    app->target->FillRoundedRectangle(shape, Brush(t.chip));
    if (hot)
        app->target->FillRoundedRectangle(shape, Accent(r.left, r.right, 0.85f));
    Text({&glyph, 1}, app->smallGlyph.Get(), r, Brush(hot ? Color(0xFFFFFF) : t.ink));
    app->buttons.push_back({r, how});
    return r.left - 6;
}

void DrawRow(const Entry& e, float y, bool on) {
    auto& t = app->theme;
    if (on) {
        auto r = D2D1::RoundedRect(Rect(kPad, y + 1, kWidth - kPad, y + kRow - 1), 9, 9);
        app->target->FillRoundedRectangle(r, Brush(t.select));
        app->target->FillRoundedRectangle(r, Accent(kPad, kWidth - kPad, 0.16f));
        auto edge = D2D1::RoundedRect(Rect(kPad + .5f, y + 1.5f, kWidth - kPad - .5f, y + kRow - 1.5f), 8.5f, 8.5f);
        app->target->DrawRoundedRectangle(edge, Accent(kPad, kWidth - kPad, 0.45f), 1);
    }
    if (auto* icon = IconFor(e))
        app->target->DrawBitmap(icon, Rect(21, y + 11, 53, y + 43));
    else {
        wchar_t g = Glyph(e);
        Text({&g, 1}, app->glyph.Get(), Rect(21, y, 53, y + kRow), on ? static_cast<ID2D1Brush*>(Accent(21, 53)) : Brush(t.muted));
    }

    // Pastille à droite, à la taille de son texte.
    std::wstring storage;
    std::wstring_view label = Label(e, storage);
    auto chip = Layout(label, app->chip.Get(), 22);
    float w = std::min(Width(chip.Get()) + 18, 170.f), left = kWidth - 20 - w;
    auto box = Rect(left, y + kRow / 2 - 11, left + w, y + kRow / 2 + 11);
    app->target->FillRoundedRectangle(D2D1::RoundedRect(box, 11, 11), Brush(t.chip));
    Text(label, app->chip.Get(), Rect(left + 9, box.top, left + w - 8, box.bottom), Brush(t.muted));

    auto path = PathOf(e);
    float right = left - 14;
    if (on) {
        right = left - 10;
        if (CanElevate(e))
            right = RowButton(right, y, 0xE7EF, Act::Admin);
        if (!path.empty())
            right = RowButton(right, y, 0xE838, Act::Reveal);
        if (e.kind != Kind::Calc && e.kind != Kind::Web)
            right = RowButton(right, y, e.favorite ? 0xE735 : 0xE734, Act::Pin);
        right -= 8;
    }
    if (path.empty())
        Text(e.name, app->name.Get(), Rect(66, y, right, y + kRow), Brush(t.ink));
    else {
        Text(e.name, app->name.Get(), Rect(66, y + 6, right, y + 30), Brush(t.ink));
        Text(path, app->path.Get(), Rect(66, y + 29, right, y + 48), Brush(t.muted));
    }
}

// Une touche dessinée puis ce qu'elle fait ; `x` est le bord droit, renvoie le nouveau.
float Hint(float x, float y, std::wstring_view keys, std::wstring_view label, Act how) {
    auto& t = app->theme;
    auto text = Layout(label, app->hint.Get(), kFooter), cap = Layout(keys, app->hint.Get(), 20);
    float right = x;
    x -= Width(text.Get());
    app->target->DrawTextLayout({x, y}, text.Get(), Brush(app->hot == how ? t.ink : t.muted));
    float w = Width(cap.Get()) + 12;
    x -= w + 6;
    app->target->FillRoundedRectangle(D2D1::RoundedRect(Rect(x, y + 8, x + w, y + 28), 5, 5), Brush(t.chip));
    app->target->DrawTextLayout({x + 6, y + 8}, cap.Get(), Brush(t.ink));
    app->buttons.push_back({Rect(x - 4, y, right + 4, y + kFooter), how});
    return x - 16;
}

void DrawFooter(float y) {
    auto& t = app->theme;
    app->target->FillRectangle(Rect(0, y, kWidth, y + 1), Brush(t.line));
    size_t n = app->results.size();
    std::wstring count = app->query.empty() ? app->results[0].favorite ? L"Favoris et récents" : L"Lancés récemment" : std::to_wstring(n) + (n > 1 ? L" résultats" : L" résultat");
    if (app->hot == Act::Reveal)
        count = L"Ouvrir l'emplacement du fichier";
    else if (app->hot == Act::Admin)
        count = L"Exécuter en administrateur";
    auto& e = app->results[app->selected];
    if (app->hot == Act::Pin)
        count = e.favorite ? L"Retirer des favoris (Ctrl+D)" : L"Ajouter aux favoris (Ctrl+D)";
    Text(count, app->hint.Get(), Rect(22, y, 220, y + kFooter), Brush(t.muted));
    float x = kWidth - 20;
    if (CanElevate(e))
        x = Hint(x, y, L"Ctrl Maj Entrée", L"Admin", Act::Admin);
    if (!PathOf(e).empty())
        x = Hint(x, y, L"Ctrl Entrée", L"Emplacement", Act::Reveal);
    Hint(x, y, L"Entrée", e.kind == Kind::Calc ? L"Copier" : e.kind == Kind::Web ? L"Chercher" : L"Ouvrir", Act::Open);
}

}  // namespace

ComPtr<IDWriteTextFormat> MakeFormat(const wchar_t* family, float size, DWRITE_FONT_WEIGHT weight, wchar_t delimiter) {
    ComPtr<IDWriteTextFormat> f;
    if (FAILED(app->dwrite->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                             DWRITE_FONT_STRETCH_NORMAL, size, L"fr-fr", &f)))
        return nullptr;
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    // Avec un délimiteur, la coupure garde les deux derniers morceaux : « D:\Dossier…\bin\app.exe ».
    DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, delimiter, delimiter ? 2u : 0u};
    ComPtr<IDWriteInlineObject> dots;
    app->dwrite->CreateEllipsisTrimmingSign(f.Get(), &dots);
    f->SetTrimming(&trim, dots.Get());
    return f;
}

ComPtr<ID2D1Bitmap> MakeBitmap(ID2D1RenderTarget* target, const std::vector<uint32_t>& square) {
    UINT32 side = 1;
    while (side * side < square.size())
        ++side;
    ComPtr<ID2D1Bitmap> bitmap;
    target->CreateBitmap(
        D2D1::SizeU(side, side), square.data(), side * 4,
        D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &bitmap);
    return bitmap;
}

bool InitRender() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, app->d2d.GetAddressOf())) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(app->dwrite.GetAddressOf()))))
        return false;
    app->input = MakeFormat(L"Segoe UI Variable Display", kTextSize);
    app->name = MakeFormat(L"Segoe UI Variable Text", 15, DWRITE_FONT_WEIGHT_MEDIUM);
    app->path = MakeFormat(L"Segoe UI Variable Text", 12, DWRITE_FONT_WEIGHT_NORMAL, L'\\');
    app->chip = MakeFormat(L"Segoe UI Variable Small", 11.5f);
    app->hint = MakeFormat(L"Segoe UI Variable Small", 12);
    app->glyph = MakeFormat(L"Segoe Fluent Icons", 20);
    app->smallGlyph = MakeFormat(L"Segoe Fluent Icons", 15);
    if (!app->smallGlyph || !app->input || !app->name || !app->path || !app->chip || !app->hint || !app->glyph)
        return false;
    app->glyph->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    app->smallGlyph->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    return true;
}

void ApplyTheme(const RECT& behind) {
    auto setting = [](const wchar_t* name, DWORD fallback) {
        DWORD v = fallback, size = sizeof(v);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", name,
                     RRF_RT_REG_DWORD, nullptr, &v, &size);
        return v != 0;
    };
    HIGHCONTRASTW hc{sizeof(hc)};
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
    auto& t = app->theme;
    t.dark = !setting(L"AppsUseLightTheme", 1);
    // Verre seulement si Windows l'autorise : « Effets de transparence » actifs, pas de contraste élevé.
    t.glass = setting(L"EnableTransparency", 1) && !(hc.dwFlags & HCF_HIGHCONTRASTON);
    t.glass = SetBlur(t.glass) && t.glass;
    // Verre clair sur fond clair, sombre sur fond sombre. Le voile n'est épaissi que si le texte l'exige.
    float veil = 1;
    app->glowLeft.Reset();
    app->glowRight.Reset();
    if (t.glass) {
        Backdrop b = Look(behind);
        if (b.ok) {
            t.dark = b.mean < 0.55f;
            t.left = b.left, t.right = b.right;
            veil = t.dark ? std::clamp(1 - 0.36f / std::max(b.bright, 0.01f), 0.24f, 0.75f)
                          : std::clamp((0.68f - b.dim) / std::max(1 - b.dim, 0.01f), 0.26f, 0.78f);
        } else {
            veil = 0.7f;
            t.left = t.right = t.dark ? 0x202020 : 0xF0F0F0;
        }
    }
    if (t.dark) {
        t.veil = Color(t.glass ? 0x000000 : 0x17181A, veil);
        t.ink = Color(0xFFFFFF), t.muted = Color(0xD2D5DB);
        t.select = Color(0xFFFFFF, 0.10f), t.line = Color(0xFFFFFF, 0.12f), t.chip = Color(0xFFFFFF, 0.12f);
    } else {
        t.veil = Color(t.glass ? 0xFFFFFF : 0xFAFBFD, veil);
        t.ink = Color(0x101215), t.muted = Color(0x3A3F48);
        t.select = Color(0xFFFFFF, 0.50f), t.line = Color(0x000000, 0.10f), t.chip = Color(0x000000, 0.07f);
    }
    COLORREF border = t.dark ? RGB(84, 86, 92) : RGB(208, 210, 215);
    DwmSetWindowAttribute(app->hwnd, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof(border));
}

void SetTargetDpi() {
    if (app->target)
        app->target->SetDpi(static_cast<float>(app->dpi), static_cast<float>(app->dpi));
}

float BarHeight() {
    return kBar + (Shown() ? 2 * kPad + Shown() * kRow + kFooter : 0);
}

int TextIndexAt(float x) {
    auto layout = Layout(app->query, app->input.Get(), kBar);
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    if (!layout || FAILED(layout->HitTestPoint(x - kTextLeft + app->textScroll, kBar / 2, &trailing, &inside, &m)))
        return 0;
    return static_cast<int>(m.textPosition + (trailing ? m.length : 0));
}

void AddIcon(const std::wstring& path, const std::vector<uint32_t>& square) {
    if (EnsureTarget())
        app->icons[path] = MakeBitmap(app->target.Get(), square);
}

void Paint() {
    PAINTSTRUCT ps;
    BeginPaint(app->hwnd, &ps);
    if (EnsureTarget()) {
        app->target->BeginDraw();
        app->buttons.clear();
        DrawGlass();
        DrawInput();
        for (int i = 0; i < Shown(); ++i)
            DrawRow(app->results[app->first + i], kBar + kPad + i * kRow, app->first + i == app->selected);
        // Repère de défilement.
        if (int n = static_cast<int>(app->results.size()); n > kVisible) {
            float track = kVisible * kRow, h = track * kVisible / n, y = kBar + kPad + track * app->first / n;
            app->target->FillRoundedRectangle(D2D1::RoundedRect(Rect(kWidth - 5, y, kWidth - 2, y + h), 1.5f, 1.5f),
                                              Brush(app->theme.chip));
        }
        if (Shown())
            DrawFooter(kBar + 2 * kPad + Shown() * kRow);
        if (app->target->EndDraw() == D2DERR_RECREATE_TARGET) {
            app->icons.clear();
            app->brush.Reset();
            app->accent.Reset();
            app->sheen.Reset();
            app->glowLeft.Reset();
            app->glowRight.Reset();
            app->target.Reset();
        }
    }
    EndPaint(app->hwnd, &ps);
}

}  // namespace hop::ui
