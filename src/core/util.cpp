#include "core/util.h"

#include <shlobj.h>

#include <fstream>
#include <iterator>

namespace hop {

namespace fs = std::filesystem;

std::wstring Widen(std::string_view s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::string Narrow(std::wstring_view s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring Lower(std::wstring s) {
    CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
    return s;
}

bool IsLocalPath(std::wstring_view s) {
    return s.size() > 2 && s[1] == L':' && s[2] == L'\\' && ((s[0] | 32) >= L'a' && (s[0] | 32) <= L'z');
}

fs::path KnownFolder(const GUID& id) {
    PWSTR p = nullptr;
    fs::path out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)))
        out = p;
    CoTaskMemFree(p);
    return out;
}

fs::path DataFile(const wchar_t* name) {
    auto dir = KnownFolder(FOLDERID_LocalAppData);
    return dir.empty() ? fs::path() : dir / L"Hop" / name;
}

std::string ReadFile(const fs::path& p) {
    std::error_code ec;
    auto size = fs::file_size(p, ec);
    if (ec || size > 64 * 1024 * 1024)
        return {};
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

bool WriteFile(const fs::path& p, std::string_view data) {
    if (p.empty())
        return false;
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    auto temp = p;
    temp += L".tmp";
    {
        std::ofstream out(temp, std::ios::binary);
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        if (!out.flush())
            return false;
    }
    return MoveFileExW(temp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING);
}

std::wstring SystemProgram(const wchar_t* name) {
    wchar_t dir[MAX_PATH];
    // explorer.exe est dans le dossier Windows, le reste dans System32.
    bool shell = !_wcsicmp(name, L"explorer.exe");
    UINT n = shell ? GetWindowsDirectoryW(dir, MAX_PATH) : GetSystemDirectoryW(dir, MAX_PATH);
    return n && n < MAX_PATH ? std::wstring(dir) + L"\\" + name : std::wstring();
}

bool Confirm(const wchar_t* question) {
    return MessageBoxW(nullptr, question, L"Hop", MB_OKCANCEL | MB_ICONQUESTION | MB_TOPMOST | MB_SETFOREGROUND) == IDOK;
}

}  // namespace hop
