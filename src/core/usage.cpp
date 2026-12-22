// Mémoire des lancements : %LOCALAPPDATA%\Hop\usage.tsv (UTF-8, local uniquement).
#include <algorithm>
#include <cmath>
#include <ctime>
#include <sstream>

#include "core/hop.h"
#include "core/util.h"

namespace hop {
namespace {

constexpr size_t kMaxChoices = 500;

std::filesystem::path File() {
    return DataFile(L"usage.tsv");
}

}  // namespace

void Usage::Load() {
    std::istringstream in(ReadFile(File()));
    std::string line;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        for (std::string part; std::getline(ss, part, '\t');)
            f.push_back(part);
        if (f.size() == 4 && f[0] == "u")
            stats_[Widen(f[3])] = {std::atoi(f[1].c_str()), std::atoll(f[2].c_str())};
        else if (f.size() == 3 && f[0] == "q")
            choices_[Widen(f[1])] = Widen(f[2]);
    }
}

void Usage::Record(const std::wstring& query, const Entry& e) {
    if (e.kind == Kind::Calc || e.kind == Kind::Web)
        return;
    auto& s = stats_[e.target];
    ++s.count;
    s.last = std::time(nullptr);
    if (auto q = Fold(query); !q.empty()) {
        if (choices_.size() >= kMaxChoices && !choices_.contains(q))
            choices_.clear();
        choices_[q] = e.target;
    }

    std::ostringstream out;
    for (auto& [k, v] : stats_)
        out << "u\t" << v.count << '\t' << v.last << '\t' << Narrow(k) << '\n';
    for (auto& [k, v] : choices_)
        out << "q\t" << Narrow(k) << '\t' << Narrow(v) << '\n';
    WriteFile(File(), out.str());
}

void Usage::Clear() {
    stats_.clear();
    choices_.clear();
    std::error_code ec;
    std::filesystem::remove(File(), ec);
}

double Usage::Boost(const std::wstring& q, const Entry& e) const {
    double boost = 0;
    if (auto it = stats_.find(e.target); it != stats_.end()) {
        double days = std::max(0.0, static_cast<double>(std::time(nullptr) - it->second.last) / 86400);
        boost = std::min(150.0, 40 * std::log2(1.0 + it->second.count)) * std::exp(-days / 45);
    }
    // Ce qui a déjà été choisi pour cette recherche exacte passe devant.
    if (auto it = choices_.find(q); it != choices_.end() && it->second == e.target)
        boost += 260;
    return boost;
}

int64_t Usage::Last(const Entry& e) const {
    auto it = stats_.find(e.target);
    return it == stats_.end() ? 0 : it->second.last;
}

}  // namespace hop
