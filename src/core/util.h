#pragma once
#include <windows.h>

#include <filesystem>
#include <string>
#include <string_view>

namespace hop {

std::wstring Widen(std::string_view utf8);
std::string Narrow(std::wstring_view s);
std::wstring Lower(std::wstring s);
// « C:\... » : chemin local complet, par opposition à une URI ou à un nom.
bool IsLocalPath(std::wstring_view s);
// Dossier connu de Windows, vide en cas d'échec.
std::filesystem::path KnownFolder(const GUID& id);
// Fichier de données de Hop : %LOCALAPPDATA%\Hop\<name>.
std::filesystem::path DataFile(const wchar_t* name);
std::string ReadFile(const std::filesystem::path& p);
// Écriture atomique : l'ancien fichier reste intact si quelque chose échoue.
bool WriteFile(const std::filesystem::path& p, std::string_view data);
// Programme fourni par Windows, toujours désigné par son chemin complet.
std::wstring SystemProgram(const wchar_t* name);
bool Confirm(const wchar_t* question);

}  // namespace hop
