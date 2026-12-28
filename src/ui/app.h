#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/hop.h"

namespace hop::ui {

using Microsoft::WRL::ComPtr;

inline constexpr wchar_t kClass[] = L"HopBar";

// Mesures en DIP.
inline constexpr float kWidth = 720, kBar = 68, kRow = 54, kPad = 8, kFooter = 36;
inline constexpr float kTextLeft = 64, kTextSize = 21;
inline constexpr int kVisible = 8, kIconPx = 48;

// Messages internes. Aucun ne transporte de pointeur : les données passent par workers.cpp.
inline constexpr UINT kCatalogReady = WM_APP + 1, kIconReady = WM_APP + 2, kShow = WM_APP + 3, kTray = WM_APP + 4,
                      kScanned = WM_APP + 6, kSettings = WM_APP + 7, kNewVersion = WM_APP + 8;

struct Theme {
    bool dark = true, glass = true;
    D2D1_COLOR_F veil, ink, muted, select, line, chip;
    uint32_t left = 0, right = 0;  // couleurs relevées derrière la barre, ravivées
};

enum class Act { Open, Reveal, Admin, Pin, Settings };
struct Button {
    D2D1_RECT_F area;
    Act how;
};

struct App {
    HWND hwnd = nullptr, edit = nullptr;  // `edit` est hors champ : il gère la saisie, render.cpp la dessine
    Theme theme;
    UINT dpi = 96;
    ComPtr<ID2D1Factory> d2d;
    ComPtr<IDWriteFactory> dwrite;
    ComPtr<ID2D1HwndRenderTarget> target;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<ID2D1LinearGradientBrush> accent, sheen;
    ComPtr<ID2D1RadialGradientBrush> glowLeft, glowRight;
    ComPtr<IDWriteTextFormat> input, name, path, chip, hint, glyph, smallGlyph;
    std::unordered_map<std::wstring, ComPtr<ID2D1Bitmap>> icons;  // présent mais nul : demandé ou introuvable

    std::shared_ptr<const Catalog> catalog = std::make_shared<Catalog>();
    Usage usage;
    std::vector<Entry> results;
    std::wstring query;
    int selected = 0, first = 0;

    std::vector<Button> buttons;  // zones cliquables du dernier dessin
    std::optional<Act> hot;       // action sous la souris

    bool scanning = false, rescan = false;  // `rescan` : à refaire dès que l'analyse en cours s'arrête
    int scanPermille = 0;
    wchar_t scanDrive = 0;
    ULONGLONG indexed = 0;

    bool caretOn = true;
    float textScroll = 0;
    int dragAnchor = -1;
    POINT lastMouse{-1, -1};
    std::wstring hotkey;
};
extern App* app;

inline int Px(float dip) {
    return static_cast<int>(dip * app->dpi / 96 + 0.5f);
}
inline float Dip(int px) {
    return px * 96.f / app->dpi;
}
inline int Shown() {
    int n = static_cast<int>(app->results.size());
    return n < kVisible ? n : kVisible;
}

// render.cpp
bool InitRender();
ComPtr<IDWriteTextFormat> MakeFormat(const wchar_t* family, float size,
                                     DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL, wchar_t delimiter = 0);
ComPtr<ID2D1Bitmap> MakeBitmap(ID2D1RenderTarget* target, const std::vector<uint32_t>& square);
void ApplyTheme(const RECT& behind);  // zone de l'écran que la barre va couvrir
void Paint();
void SetTargetDpi();
float BarHeight();
int TextIndexAt(float x);  // position dans le texte saisi, d'après une abscisse
void AddIcon(const std::wstring& path, const std::vector<uint32_t>& square);

// workers.cpp
void StartIconWorker();
void RequestIcon(const std::wstring& path);
bool TakeIcon(std::wstring& path, std::vector<uint32_t>& square);
void Reindex();
std::shared_ptr<const Catalog> TakeCatalog();
void Scan();
void Rescan();  // arrête l'analyse en cours et repart avec les réglages actuels

// tray.cpp
void AddTray();
void RemoveTray();
void TrayMenu();
void WatchUpdates();
bool DailyUpdates();
void ToggleDailyUpdates();
void SearchUpdate(HWND owner); // propose la nouvelle version, puis ferme Hop pour l'installer
bool StartsWithWindows();
void ToggleStartup();

// settings_window.cpp
void OpenSettings();
void RefreshSettings(bool loaded);
void AddSettingsIcon(const std::wstring& path, const std::vector<uint32_t>& square);

// window.cpp
int Run(bool show, bool settings);
void Show();

}  // namespace hop::ui
