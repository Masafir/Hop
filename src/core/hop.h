#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace hop {

enum class Kind { App, Game, Command, Setting, File, Calc, Web };

struct Entry {
    std::wstring name;
    std::wstring target;  // chemin, URI, ou « hop:... » pour une action interne
    std::wstring icon;    // élément du shell dont on tire l'icône (vide : glyphe)
    Kind kind = Kind::App;
    std::wstring source;  // Steam, Epic...
    std::wstring path;    // emplacement affiché, s'il diffère de la cible
    int64_t lastPlayed = 0;
    int favorite = 0;      // rang parmi les favoris, à partir de 1 ; 0 sinon
    bool scanned = false;  // .exe trouvé en parcourant les disques
    // Formes repliées, calculées une fois à l'indexation.
    std::wstring key;       // minuscules, sans accents ni ponctuation
    std::wstring keywords;  // synonymes repliés
    std::wstring initials;
};
using Catalog = std::vector<Entry>;

// search.cpp
std::wstring Fold(std::wstring_view s);
void Prepare(Entry& e);
bool Calculate(std::wstring_view expr, std::wstring& result);

class Usage {
public:
    void Load();
    void Clear();
    void Record(const std::wstring& query, const Entry& e);
    double Boost(const std::wstring& foldedQuery, const Entry& e) const;
    int64_t Last(const Entry& e) const;

private:
    struct Stat {
        int count = 0;
        int64_t last = 0;
    };
    std::map<std::wstring, Stat> stats_;
    std::map<std::wstring, std::wstring> choices_;  // recherche -> dernière cible choisie
};

std::vector<Entry> Search(const Catalog& catalog, const Usage& usage, const std::wstring& query);

// settings.cpp
struct Favorite {
    std::wstring name, target;  // la cible peut être le nom d'un élément déjà trouvé
    bool game = false;
};
std::vector<Favorite> ParseFavorites(std::wstring_view text);
std::wstring FormatFavorites(std::wstring_view old, const std::vector<Favorite>& favorites);
std::vector<Favorite> LoadFavorites();
bool SaveFavorites(const std::vector<Favorite>& favorites);
bool ToggleFavorite(const Entry& e);  // vrai si l'élément est désormais favori

struct Options {
    std::wstring drives;                // lettres des disques à ne pas parcourir
    std::vector<std::wstring> folders;  // dossiers à ne pas parcourir, « \ » final compris
    bool Skips(std::wstring_view path) const;
};
Options ParseOptions(std::wstring_view text);
std::wstring FormatOptions(const Options& o);
Options LoadOptions();
bool SaveOptions(const Options& o);
std::vector<std::wstring> FixedDrives();  // « C:\ », « D:\ »...
std::wstring Expand(const std::wstring& s);  // remplace %USERPROFILE% et autres variables

// scan.cpp
std::vector<std::wstring> LoadPrograms();                 // dernière liste connue, sans ce qui est ignoré
struct ScanStep {
    double done;    // 0 à 1
    wchar_t drive;  // disque en cours
    bool saved;     // la liste sur disque vient d'être mise à jour
};
// Long, à lancer sur un fil à part. S'arrête sans rien enregistrer de plus dès que `step` renvoie faux.
void ScanPrograms(const std::function<bool(const ScanStep&)>& step);

// catalog.cpp
std::shared_ptr<Catalog> BuildCatalog();
enum class How { Open, Reveal, Admin };
void Launch(const Entry& e, How how);
std::wstring_view PathOf(const Entry& e);  // vide si l'élément n'est pas un fichier local
bool CanElevate(const Entry& e);
std::wstring WebSearchUrl(std::wstring_view query);

}  // namespace hop
