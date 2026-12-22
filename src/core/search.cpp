// Recherche : repli des accents, score par mot, tolérance aux fautes, calculatrice.
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cwctype>

#include "core/hop.h"

namespace hop {
namespace {

std::vector<std::wstring_view> Words(std::wstring_view s) {
    std::vector<std::wstring_view> out;
    size_t i = 0;
    while (i < s.size()) {
        size_t j = s.find(L' ', i);
        if (j == s.npos)
            j = s.size();
        if (j > i)
            out.push_back(s.substr(i, j - i));
        i = j + 1;
    }
    return out;
}

// Distance de Damerau-Levenshtein entre `a` et le meilleur préfixe de `b`.
int PrefixDistance(std::wstring_view a, std::wstring_view b) {
    constexpr size_t kMax = 32;
    if (a.size() > kMax)
        return 99;
    b = b.substr(0, std::min(b.size(), a.size() + 2));
    int d[kMax + 1][kMax + 3];
    for (size_t i = 0; i <= a.size(); ++i)
        d[i][0] = static_cast<int>(i);
    for (size_t j = 0; j <= b.size(); ++j)
        d[0][j] = static_cast<int>(j);
    for (size_t i = 1; i <= a.size(); ++i)
        for (size_t j = 1; j <= b.size(); ++j) {
            int cost = a[i - 1] == b[j - 1] ? 0 : 1;
            int v = std::min({d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + cost});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1])
                v = std::min(v, d[i - 2][j - 2] + 1);
            d[i][j] = v;
        }
    int best = 99;
    for (size_t j = 0; j <= b.size(); ++j)
        best = std::min(best, d[a.size()][j]);
    return best;
}

double TokenScore(std::wstring_view token, const std::vector<std::wstring_view>& words, std::wstring_view text) {
    double best = 0;
    for (auto w : words) {
        if (w == token)
            return 640;
        if (w.starts_with(token))
            best = std::max(best, 600.0);
    }
    if (best == 0 && token.size() >= 2 && text.find(token) != text.npos)
        best = token.size() >= 4 ? 400 : 250;
    if (best == 0 && token.size() >= 4) {
        int allowed = token.size() >= 7 ? 2 : 1;
        for (auto w : words) {
            if (w.size() + 1 < token.size())
                continue;
            int dist = PrefixDistance(token, w);
            if (dist <= allowed)
                best = std::max(best, 300.0 - 60 * dist);
        }
    }
    return best;
}

// « vscode » -> Visual Studio Code : la recherche se découpe en débuts de mots successifs.
bool Abbreviates(std::wstring_view q, const std::vector<std::wstring_view>& words, size_t from = 0) {
    if (q.empty())
        return true;
    for (size_t i = from; i < std::min<size_t>(words.size(), 10); ++i)
        for (size_t n = 1; n <= std::min(q.size(), words[i].size()) && q[n - 1] == words[i][n - 1]; ++n)
            if (Abbreviates(q.substr(n), words, i + 1))
                return true;
    return false;
}

double Score(const Entry& e, const std::wstring& q, const std::vector<std::wstring_view>& tokens) {
    double score = 0;
    if (e.key == q)
        score = 1000;
    else if (e.key.starts_with(q))
        score = 800;
    else if (q.size() >= 2 && e.initials.starts_with(q))
        score = e.initials == q ? 760 : 610;
    else {
        std::wstring compact = q;
        std::erase(compact, L' ');
        std::wstring name = e.key;
        std::erase(name, L' ');
        if (compact.size() >= 3 && name.starts_with(compact))
            score = 700;
        else if (compact.size() >= 3 && compact.size() <= 12 && Abbreviates(compact, Words(e.key)))
            score = 580;
    }
    if (score == 0) {
        auto names = Words(e.key), extra = Words(e.keywords);
        double total = 0;
        for (auto t : tokens) {
            double s = std::max(TokenScore(t, names, e.key), 0.93 * TokenScore(t, extra, {}));
            if (s == 0)
                return 0;
            total += s;
        }
        score = total / tokens.size();
    }
    score -= std::min<double>(static_cast<double>(e.key.size()), 60) * 0.5;
    if (e.key.starts_with(L"desinstaller") || e.key.starts_with(L"uninstall"))
        score -= 250;
    if (e.target.find(L"://") != e.target.npos && e.kind == Kind::App)
        score -= 150;  // liens web posés dans le menu Démarrer
    if (e.kind == Kind::File)
        score -= 60;
    if (e.kind == Kind::Setting)
        score -= 20;
    // Un .exe trouvé sur le disque passe après l'application installée qui correspond aussi.
    if (e.scanned)
        score *= 0.55;
    return std::max(score, 1.0);
}

struct Parser {
    std::wstring_view s;
    size_t i = 0;
    bool ok = true;

    void Skip() {
        while (i < s.size() && s[i] == L' ')
            ++i;
    }
    bool Eat(wchar_t c) {
        Skip();
        if (i < s.size() && s[i] == c) {
            ++i;
            return true;
        }
        return false;
    }
    double Sum() {
        double v = Product();
        for (;;) {
            if (Eat(L'+'))
                v += Product();
            else if (Eat(L'-'))
                v -= Product();
            else
                return v;
        }
    }
    double Product() {
        double v = Unary();
        for (;;) {
            if (Eat(L'*') || Eat(L'x') || Eat(L'×'))
                v *= Unary();
            else if (Eat(L'/') || Eat(L'÷'))
                v /= Unary();
            else
                return v;
        }
    }
    double Unary() {
        if (++depth > 100) {
            ok = false;
            return 0;
        }
        double v = Eat(L'-') ? -Unary() : Power();
        --depth;
        return v;
    }
    double Power() {
        double v = Atom();
        if (Eat(L'%'))
            v /= 100;
        return Eat(L'^') ? std::pow(v, Unary()) : v;
    }
    double Atom() {
        if (Eat(L'(')) {
            double v = Sum();
            if (!Eat(L')'))
                ok = false;
            return v;
        }
        Skip();
        std::wstring n;
        while (i < s.size() && (iswdigit(s[i]) || s[i] == L'.' || s[i] == L','))
            n += s[i] == L',' ? L'.' : s[i], ++i;
        wchar_t* end = nullptr;
        double v = wcstod(n.c_str(), &end);
        if (n.empty() || *end)
            ok = false;
        return v;
    }
    int depth = 0;
};

}  // namespace

std::wstring Fold(std::wstring_view s) {
    if (s.empty())
        return {};
    std::wstring d(s.size() * 4 + 16, 0);
    int n = NormalizeString(NormalizationD, s.data(), static_cast<int>(s.size()), d.data(), static_cast<int>(d.size()));
    d = n > 0 ? d.substr(0, n) : std::wstring(s);
    std::wstring out;
    for (wchar_t c : d) {
        if ((c >= 0x300 && c <= 0x36F) || c == L'\'' || c == 0x2019 || c == 0x2122 || c == 0xAE || c == 0xA9)
            continue;
        if (c == 0x153 || c == 0x152) {
            out += L"oe";
            continue;
        }
        if (iswalnum(c) || c >= 0x3000)
            CharLowerBuffW(&c, 1), out += c;
        else if (c == L'+' || c == L'#')
            out += c;
        else if (!out.empty() && out.back() != L' ')
            out += L' ';
    }
    while (!out.empty() && out.back() == L' ')
        out.pop_back();
    return out;
}

void Prepare(Entry& e) {
    e.key = Fold(e.name);
    e.keywords = Fold(e.keywords);
    e.initials.clear();
    for (auto w : Words(e.key))
        e.initials += w[0];
}

bool Calculate(std::wstring_view expr, std::wstring& result) {
    bool digit = false, op = false;
    for (wchar_t c : expr) {
        if (iswdigit(c))
            digit = true;
        else if (std::wstring_view(L"+-*/x×÷^%").find(c) != std::wstring_view::npos)
            op = true;
        else if (std::wstring_view(L" .,()").find(c) == std::wstring_view::npos)
            return false;
    }
    if (!digit || !op)
        return false;
    Parser p{expr};
    double v = p.Sum();
    p.Skip();
    if (!p.ok || p.i != expr.size() || !std::isfinite(v))
        return false;
    wchar_t buf[64];
    swprintf_s(buf, L"%.12g", v);
    result = buf;
    std::replace(result.begin(), result.end(), L'.', L',');
    return true;
}

std::vector<Entry> Search(const Catalog& catalog, const Usage& usage, const std::wstring& query) {
    std::vector<std::pair<double, const Entry*>> hits;
    std::wstring q = Fold(query);
    bool blank = query.find_first_not_of(L' ') == query.npos;
    bool games = q == L"jeu" || q == L"jeux";
    size_t limit = games ? 300 : 40;
    if (blank) {
        // Favoris dans l'ordre choisi, puis derniers lancements.
        limit = 6;
        for (auto& e : catalog)
            if (e.favorite)
                hits.push_back({1e12 - e.favorite, &e}), ++limit;
            else if (auto t = usage.Last(e))
                hits.push_back({static_cast<double>(t), &e});
    } else if (games) {
        for (auto& e : catalog)
            if (e.kind == Kind::Game)
                hits.push_back({static_cast<double>(std::max(e.lastPlayed, usage.Last(e))), &e});
    } else if (!q.empty()) {
        auto tokens = Words(q);
        for (auto& e : catalog)
            if (double s = Score(e, q, tokens); s > 0)
                hits.push_back({s + usage.Boost(q, e) + (e.favorite ? 60 : 0), &e});
    }
    std::stable_sort(hits.begin(), hits.end(), [](auto& a, auto& b) {
        return a.first != b.first ? a.first > b.first : a.second->key < b.second->key;
    });
    // Une vraie correspondance rend inutiles les rapprochements approximatifs.
    if (!blank && !games && !hits.empty() && hits[0].first > 500)
        std::erase_if(hits, [](auto& h) { return h.first < 260; });
    if (hits.size() > limit)
        hits.resize(limit);

    std::vector<Entry> out;
    std::wstring value;
    if (Calculate(query, value)) {
        Entry e;
        e.name = L"= " + value;
        e.target = value;
        e.kind = Kind::Calc;
        out.push_back(e);
    }
    for (auto& h : hits)
        out.push_back(*h.second);
    if (!blank && !games) {
        Entry e;
        e.name = L"Chercher « " + query + L" » sur le web";
        e.target = query;
        e.kind = Kind::Web;
        out.push_back(e);
    }
    return out;
}

}  // namespace hop
