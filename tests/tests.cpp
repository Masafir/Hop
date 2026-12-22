// Tests du moteur, sur un inventaire fictif : aucun lien avec le contenu du PC.
#include <cstdio>

#include "core/hop.h"
#include "core/util.h"

using namespace hop;

static int failures = 0;
#define CHECK(x) ((x) ? void() : (++failures, void(std::printf("ECHEC ligne %d : %s\n", __LINE__, #x))))

static Entry Make(const wchar_t* name, const wchar_t* target, Kind kind = Kind::App, const wchar_t* words = L"") {
    Entry e;
    e.name = name, e.target = target, e.kind = kind, e.keywords = words;
    Prepare(e);
    return e;
}

int main() {
    CHECK(Fold(L"  Éléphant™ d'Œuvre: 2 ") == L"elephant doeuvre 2");
    CHECK(Fold(L"") == L"" && Fold(L"---") == L"");

    std::wstring r;
    CHECK(Calculate(L"12*3,5", r) && r == L"42");
    CHECK(Calculate(L"2^10", r) && r == L"1024");
    CHECK(Calculate(L"-(2+3)*2", r) && r == L"-10");
    CHECK(Calculate(L"20% * 50", r) && r == L"10");
    CHECK(!Calculate(L"1/0", r) && !Calculate(L"(1+", r) && !Calculate(L"2048", r) && !Calculate(L"a+1", r));
    CHECK(!Calculate(L"1..2+1", r) && !Calculate(std::wstring(256, L'(') + L"1+1", r));
    CHECK(!Calculate(std::wstring(255, L'-') + L"1", r));

    Catalog c{Make(L"Corbeille", L"shell:RecycleBinFolder", Kind::Command, L"poubelle recycle bin"),
              Make(L"Vider la corbeille", L"hop:empty", Kind::Command),
              Make(L"Visual Studio Code", L"C:\\a\\code.exe"),
              Make(L"League of Legends", L"C:\\b\\lol.exe", Kind::Game),
              Make(L"Google Chrome", L"C:\\c\\chrome.exe"),
              Make(L"Désinstaller Chrome", L"C:\\c\\un.exe")};
    auto portable = Make(L"chrome", L"D:\\x\\chrome.exe");
    portable.scanned = true;
    c.push_back(portable);
    Usage none;
    auto top = [&](const wchar_t* q) { return Search(c, none, q).front().name; };
    CHECK(top(L"corb") == L"Corbeille");
    CHECK(top(L"corbeile") == L"Corbeille");
    CHECK(top(L"cobreille") == L"Corbeille");
    CHECK(top(L"poubelle") == L"Corbeille");
    CHECK(top(L"vider") == L"Vider la corbeille");
    CHECK(top(L"lol") == L"League of Legends");
    CHECK(top(L"vscode") == L"Visual Studio Code");
    CHECK(top(L"chrome") == L"Google Chrome");
    CHECK(top(L"JEUX") == L"League of Legends");
    CHECK(Search(c, none, L"zzzzqq").size() == 1 && Search(c, none, L"zzzzqq")[0].kind == Kind::Web);
    CHECK(Search(c, none, L"").empty() && Search(c, none, L"   ").empty());
    CHECK(!Search(c, none, std::wstring(256, L'a')).empty());
    CHECK(!Search(c, none, L"\\ \" % ' <").empty());

    // Favoris : ordre gardé, commentaires intacts, caractères gênants neutralisés.
    auto favs = ParseFavorites(L"\uFEFF# note\r\nnotes = %USERPROFILE%\\n.txt\r\n\r\njeu: Mon jeu = \"D:\\a=b\\j.exe\"\nvide =\n");
    CHECK(favs.size() == 2 && favs[0].name == L"notes" && !favs[0].game);
    CHECK(favs[1].game && favs[1].name == L"Mon jeu" && favs[1].target == L"D:\\a=b\\j.exe");
    auto text = FormatFavorites(L"# note\nvieux = x\n", {{L"# a=b\n", L"https://x/?q=1", false}, {L"j", L"C:\\j", true}, {L" ", L"x", false}});
    CHECK(text == L"# note\r\na b = https://x/?q=1\r\njeu: j = C:\\j\r\n");
    auto again = ParseFavorites(text);
    CHECK(again.size() == 2 && again[0].target == L"https://x/?q=1" && again[1].game);
    Catalog f = c;
    f[4].favorite = 1, f[2].favorite = 2;
    auto blank = Search(f, none, L"");
    CHECK(blank.size() == 2 && blank[0].name == L"Google Chrome" && blank[1].name == L"Visual Studio Code");

    auto o = ParseOptions(L"disque ignoré = d\ndisque ignoré = D\ndisque ignoré = ?\ndossier ignoré = C:\\Vieux\ndossier ignoré = rien\n");
    CHECK(o.drives == L"D" && o.folders.size() == 1 && o.folders[0] == L"C:\\Vieux\\");
    CHECK(o.Skips(L"D:\\x.exe") && o.Skips(L"d:\\") && o.Skips(L"c:\\vieux\\a\\b.exe"));
    CHECK(!o.Skips(L"C:\\Vieux projets\\b.exe") && !o.Skips(L"C:\\") && !o.Skips(L"") && !Options().Skips(L"C:\\x"));
    auto back = ParseOptions(FormatOptions(o));
    CHECK(back.drives == o.drives && back.folders == o.folders);

    CHECK(WebSearchUrl(L"a b&c=é\"") == L"https://www.google.com/search?q=a%20b%26c%3D%C3%A9%22");
    CHECK(IsLocalPath(L"C:\\x") && !IsLocalPath(L"\\\\serveur\\x") && !IsLocalPath(L"http://x") && !IsLocalPath(L""));
    CHECK(CanElevate(c[2]) && !CanElevate(c[0]) && CanElevate(c[3]));
    CHECK(CanElevate(Make(L"x.bat", L"C:\\x.BAT", Kind::File)) && !CanElevate(Make(L"x.pdf", L"C:\\x.pdf", Kind::File)));
    auto steam = Make(L"Jeu", L"steam://rungameid/1", Kind::Game);
    steam.path = L"C:\\jeu\\jeu.exe";
    CHECK(!CanElevate(steam) && PathOf(steam) == steam.path);
    CHECK(SystemProgram(L"taskmgr.exe").ends_with(L"\\taskmgr.exe") && IsLocalPath(SystemProgram(L"explorer.exe")));
    CHECK(Widen(Narrow(L"é漢😀")) == L"é漢😀");

    std::printf(failures ? "%d echec(s)\n" : "Tous les tests passent\n", failures);
    return failures != 0;
}
