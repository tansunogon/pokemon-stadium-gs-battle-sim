// トレースの出力。書式は io_format.md の 7 章。
#include <algorithm>

#include "battle.hpp"

static std::string join(const std::vector<std::string>& v, const char* sep) {
    std::string r;
    for (auto& s : v) r += (r.empty() ? "" : sep) + s;
    return r;
}

std::string Battle::monFields(int s, int index, bool active) {
    const Mon& m = side_[s].party[index];
    std::string r = " hp=" + std::to_string(m.hp) + "/" + std::to_string(maxHp(m));
    if (m.hp <= 0) return r;
    switch (m.status) {
        case Status::None: break;
        case Status::Poison: r += active && act(s).toxic ? " status=もうどく" : " status=どく"; break;
        case Status::Burn: r += " status=やけど"; break;
        case Status::Freeze: r += " status=こおり"; break;
        case Status::Paralysis: r += " status=まひ"; break;
        case Status::Sleep: r += " status=ねむり"; break;
    }
    if (m.item >= 0) r += std::string(" item=") + items()[m.item].name;
    else if (!active && m.spec->item >= 0) r += " item=none";
    std::vector<std::string> pp;
    if (active) for (auto& sl : act(s).slots) pp.push_back(std::to_string(ppOf(s, sl)));
    else for (int p : m.pp) pp.push_back(std::to_string(p));
    r += " pp=" + join(pp, ",");
    if (!active) return r;

    Active& a = act(s);
    static const char* const names[STAT_COUNT] = {"atk", "def", "spe", "s_atk", "s_def", "acc", "eva"};
    std::vector<std::string> st;
    for (int i = 0; i < STAT_COUNT; i++)
        if (a.stage[i]) st.push_back(std::string(names[i]) + (a.stage[i] > 0 ? "+" : "") + std::to_string(a.stage[i]));
    if (!st.empty()) r += " stages=" + join(st, ",");
    if (a.substitute > 0) r += " substitute=" + std::to_string(a.substitute);
    auto now = a.types, own = m.spec->types;
    std::sort(now.begin(), now.end());
    std::sort(own.begin(), own.end());
    if (now != own) {
        std::vector<std::string> v;
        for (Type t : now) v.push_back(typeName(t));
        r += " types=" + join(v, "/");
    }
    std::vector<int> mvNow;
    for (auto& sl : a.slots) mvNow.push_back(sl.move);
    if (mvNow != m.spec->moves) {
        std::vector<std::string> v;
        for (int x : mvNow) v.push_back(moves()[x].name);
        r += " moves=" + join(v, ",");
    }
    return r;
}

void Battle::emit(const std::string& head) {
    static const char* const side[2] = {"1p", "2p"};
    out_ += head + "\n";
    for (int s = 0; s < 2; s++)
        out_ += std::string("  ") + side[s] + " " + mon(s).spec->name + monFields(s, act(s).index, true) + "\n";
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < int(side_[s].party.size()); i++) {
            const Mon& m = side_[s].party[i];
            if (i == act(s).index) continue;
            if (m.hp == m.spec->maxHp && m.status == Status::None && m.item == m.spec->item && m.pp == m.spec->pp) continue;
            out_ += std::string("  bench ") + side[s] + " " + std::to_string(i + 1) + " " + m.spec->name + monFields(s, i, false) + "\n";
        }
    for (int s = 0; s < 2; s++) {
        std::vector<std::string> v;
        if (side_[s].reflect) v.push_back("リフレクター");
        if (side_[s].lightScreen) v.push_back("ひかりのかべ");
        if (side_[s].safeguard) v.push_back("しんぴのまもり");
        if (side_[s].spikes) v.push_back("まきびし");
        if (!v.empty()) out_ += std::string("  side ") + side[s] + " " + join(v, ",") + "\n";
    }
    if (weather_ != Weather::None)
        out_ += std::string("  weather ") + (weather_ == Weather::Rain ? "あめ" : weather_ == Weather::Sun ? "にほんばれ" : "すなあらし") + "\n";
}

void Battle::emitFinal(const std::string& result) {
    emit("final");
    out_ += "result: " + result + "\n";
}
