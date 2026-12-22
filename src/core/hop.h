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

// scan.cpp
std::vector<std::wstring> LoadPrograms();                 // dernière liste connue
struct ScanStep {
    double done;    // 0 à 1
    wchar_t drive;  // disque en cours
    bool saved;     // la liste sur disque vient d'être mise à jour
};
void ScanPrograms(const std::function<void(const ScanStep&)>& step);  // long, à lancer sur un fil à part

// catalog.cpp
std::shared_ptr<Catalog> BuildCatalog();
enum class How { Open, Reveal, Admin };
void Launch(const Entry& e, How how);
std::wstring_view PathOf(const Entry& e);  // vide si l'élément n'est pas un fichier local
bool CanElevate(const Entry& e);
std::wstring WebSearchUrl(std::wstring_view query);
std::wstring ShortcutFile();  // créé avec un mode d'emploi s'il n'existe pas
bool AppendShortcut(std::wstring name, const std::wstring& target);

}  // namespace hop
