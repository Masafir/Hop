// Travaux en arrière-plan : icônes, index, parcours des disques. La fenêtre est prévenue par un
// message, puis vient chercher le résultat ici.
#include <shlobj.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>

#include "ui/app.h"

namespace hop::ui {
namespace {

struct Com {
    bool ok = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
    ~Com() {
        if (ok)
            CoUninitialize();
    }
};

std::mutex lock;
std::condition_variable wake;
std::deque<std::wstring> wanted;
std::deque<std::pair<std::wstring, std::vector<uint32_t>>> ready;
std::shared_ptr<const Catalog> fresh;
bool indexing = false, again = false;
std::atomic<bool> stopScan;

std::vector<uint32_t> Extract(const std::wstring& path) {
    ComPtr<IShellItemImageFactory> factory;
    HBITMAP bmp = nullptr;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->GetImage({kIconPx, kIconPx}, SIIGBF_RESIZETOFIT, &bmp)))
        return {};
    BITMAP info{};
    GetObjectW(bmp, sizeof(info), &info);
    int w = info.bmWidth, h = std::abs(info.bmHeight);
    std::vector<uint32_t> out;
    if (w > 0 && h > 0 && w <= 512 && h <= 512) {
        std::vector<uint32_t> raw(static_cast<size_t>(w) * h);
        BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};
        HDC dc = GetDC(nullptr);
        GetDIBits(dc, bmp, 0, h, raw.data(), &bi, DIB_RGB_COLORS);
        ReleaseDC(nullptr, dc);
        bool opaque = std::none_of(raw.begin(), raw.end(), [](uint32_t p) { return p >> 24; });
        int side = std::min(kIconPx, std::max(w, h));
        out.assign(static_cast<size_t>(side) * side, 0);
        int ox = std::max(0, (side - w) / 2), oy = std::max(0, (side - h) / 2);
        for (int y = 0; y < std::min(h, side); ++y)
            for (int x = 0; x < std::min(w, side); ++x)
                out[static_cast<size_t>(y + oy) * side + x + ox] =
                    raw[static_cast<size_t>(y) * w + x] | (opaque ? 0xFF000000 : 0);
    }
    DeleteObject(bmp);
    return out;
}

}  // namespace

void StartIconWorker() {
    std::thread([hwnd = app->hwnd] {
        Com com;
        for (;;) {
            std::wstring path;
            {
                std::unique_lock l(lock);
                wake.wait(l, [] { return !wanted.empty(); });
                path = std::move(wanted.back());  // le plus récent est celui qu'on regarde
                wanted.pop_back();
            }
            auto square = Extract(path);
            if (square.empty())
                continue;
            {
                std::lock_guard l(lock);
                ready.emplace_back(std::move(path), std::move(square));
            }
            PostMessageW(hwnd, kIconReady, 0, 0);
        }
    }).detach();
}

void RequestIcon(const std::wstring& path) {
    {
        std::lock_guard l(lock);
        wanted.push_back(path);
    }
    wake.notify_one();
}

bool TakeIcon(std::wstring& path, std::vector<uint32_t>& square) {
    std::lock_guard l(lock);
    if (ready.empty())
        return false;
    path = std::move(ready.front().first);
    square = std::move(ready.front().second);
    ready.pop_front();
    return true;
}

// Un seul index à la fois ; une demande reçue entre-temps en relance un à la fin.
void Reindex() {
    {
        std::lock_guard l(lock);
        if (std::exchange(indexing, true)) {
            again = true;
            return;
        }
    }
    std::thread([hwnd = app->hwnd] {
        Com com;
        for (bool more = true; more;) {
            std::shared_ptr<const Catalog> c = BuildCatalog();
            {
                std::lock_guard l(lock);
                fresh = std::move(c);
                more = std::exchange(again, false);
                indexing = more;
            }
            PostMessageW(hwnd, kCatalogReady, 0, 0);
        }
    }).detach();
}

std::shared_ptr<const Catalog> TakeCatalog() {
    std::lock_guard l(lock);
    return std::exchange(fresh, nullptr);
}

// Parcours des disques, priorité processeur et disque minimale.
// kScanned : wParam 0 avancement, 1 liste mise à jour, 2 fini ; lParam disque et pour mille.
void Scan() {
    if (std::exchange(app->scanning, true))
        return;
    app->scanPermille = 0;
    app->scanDrive = 0;
    stopScan = false;
    std::thread([hwnd = app->hwnd] {
        SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
        ScanPrograms([hwnd](const ScanStep& s) {
            PostMessageW(hwnd, kScanned, s.saved, MAKELPARAM(static_cast<WORD>(s.done * 1000), s.drive));
            return !stopScan;
        });
        PostMessageW(hwnd, kScanned, 2, 0);
    }).detach();
}

void Rescan() {
    if (app->scanning) {
        app->rescan = true;
        stopScan = true;
    } else
        Scan();
}

}  // namespace hop::ui
