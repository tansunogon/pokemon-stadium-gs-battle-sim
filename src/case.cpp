#include "case.hpp"

#include <algorithm>
#include <functional>
#include <set>

namespace {

struct Line {
    int no;
    std::string text;
    std::vector<std::string> words;
};

std::vector<std::string> split(const std::string& s, const std::string& sep) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (true) {
        size_t next = s.find(sep, pos);
        out.push_back(s.substr(pos, next - pos));
        if (next == std::string::npos) return out;
        pos = next + sep.size();
    }
}

std::vector<std::string> splitWords(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == ' ' || c == '\t') {
            if (!cur.empty()) out.push_back(std::move(cur));
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(std::move(cur));
    return out;
}

int toInt(const std::string& s, int lo, int hi, int line, const std::string& what) {
    if (s.empty() || s.size() > 6 || !std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; }))
        throw CaseError(line, what + " が数ではありません: " + s);
    int v = std::stoi(s);
    if (v < lo || v > hi)
        throw CaseError(line, what + " が範囲外です（" + std::to_string(lo) + "〜" + std::to_string(hi) + "）: " + s);
    return v;
}

int toSide(const std::string& s) { return s == "1p" ? 0 : s == "2p" ? 1 : s == "both" ? kBoth : -1; }

// 6.2 の表。N が 0 のものは使うときに決まる。label は n だけで結果が決まるもの。
struct RngKind {
    int N;
    bool both;
    std::function<std::string(int)> label;
};
std::function<std::string(int)> offset(int base) {
    return [base](int n) { return std::to_string(base + n); };
}
std::function<std::string(int)> steps(std::vector<std::pair<int, std::string>> t) {
    return [t](int n) {
        for (auto& [upTo, s] : t)
            if (n <= upTo) return s;
        return std::string();
    };
}
const std::map<std::string, RngKind>& rngKinds() {
    static const auto side = steps({{1, "1p"}, {2, "2p"}});
    static const std::map<std::string, RngKind> k = {
        {"switch_order", {2, true, side}},
        {"claw_order", {2, true, side}},
        {"speed_tie", {2, true, side}},
        {"quick_claw", {256, false, {}}},
        {"confusion", {2, false, {}}},
        {"attract", {2, false, {}}},
        {"paralysis", {256, false, {}}},
        {"accuracy", {256, false, {}}},
        {"crit", {256, false, {}}},
        {"damage", {39, false, offset(216)}},
        {"future_accuracy", {256, false, {}}},
        {"future_damage", {39, false, offset(216)}},
        {"secondary", {256, false, {}}},
        {"kings_rock", {256, false, {}}},
        {"focus_band", {256, false, {}}},
        {"multi_hit", {8, false, steps({{3, "2"}, {6, "3"}, {7, "4"}, {8, "5"}})}},
        {"triple_kick", {3, false, offset(0)}},
        {"magnitude", {256, false, steps({{14, "4"}, {39, "5"}, {90, "6"}, {167, "7"}, {218, "8"}, {243, "9"}, {256, "10"}})}},
        {"present", {256, false, steps({{103, "40"}, {180, "80"}, {205, "120"}, {256, "heal"}})}},
        {"psywave", {0, false, offset(0)}},
        {"sleep", {19, false, steps({{1, "1"}, {10, "2"}, {19, "3"}})}},
        {"confuse_turns", {4, false, offset(1)}},
        {"rampage_confuse", {2, false, offset(1)}},
        {"rampage_turns", {2, false, offset(1)}},
        {"bide_turns", {2, false, offset(2)}},
        {"trap_turns", {4, false, offset(2)}},
        {"disable_turns", {7, false, offset(0)}},
        {"encore_turns", {4, false, offset(2)}},
        {"spite", {4, false, offset(1)}},
        {"protect", {255, false, {}}},
        {"thaw", {256, false, {}}},
    };
    return k;
}
// 6.3 の表
const std::set<std::string> kNamedKinds = {"metronome", "sleep_talk", "conversion", "conversion2", "force_switch", "tri_attack"};

PokemonSpec parsePokemon(const Line& l) {
    PokemonSpec p;
    p.name = l.words[0];
    if (p.name.find('=') != std::string::npos) throw CaseError(l.no, "ポケモンの名前がありません");
    std::map<std::string, std::string> kv;
    static const std::set<std::string> known = {"type", "lv", "sex", "hp", "atk", "def", "spe", "s_atk", "s_def",
                                                "moves", "item", "happiness", "hidden_power", "pp", "ppup"};
    for (size_t i = 1; i < l.words.size(); i++) {
        auto& w = l.words[i];
        size_t eq = w.find('=');
        if (eq == std::string::npos) throw CaseError(l.no, "キー=値 の形ではありません: " + w);
        std::string key = w.substr(0, eq);
        if (!known.count(key)) throw CaseError(l.no, "未知のキーです: " + key);
        if (!kv.emplace(key, w.substr(eq + 1)).second) throw CaseError(l.no, "キーが重複しています: " + key);
    }
    auto need = [&](const char* key) -> const std::string& {
        auto i = kv.find(key);
        if (i == kv.end()) throw CaseError(l.no, std::string("必須の項目がありません: ") + key);
        return i->second;
    };
    for (auto& t : split(need("type"), "/")) {
        int id = findType(t);
        if (id < 0) throw CaseError(l.no, "未知のタイプです: " + t);
        p.types.push_back(Type(id));
    }
    if (p.types.size() > 2 || (p.types.size() == 2 && p.types[0] == p.types[1]))
        throw CaseError(l.no, "タイプの組み合わせが正しくありません");
    p.level = toInt(need("lv"), 1, 100, l.no, "lv");
    auto& sex = need("sex");
    if (sex != "m" && sex != "f" && sex != "none") throw CaseError(l.no, "sex が正しくありません: " + sex);
    p.sex = sex[0];
    p.maxHp = toInt(need("hp"), 1, 999, l.no, "hp");
    const char* statKeys[5] = {"atk", "def", "spe", "s_atk", "s_def"};
    for (int i = 0; i < 5; i++) p.stats[i] = toInt(need(statKeys[i]), 1, 999, l.no, statKeys[i]);
    for (auto& m : split(need("moves"), ",")) {
        int id = findMove(m);
        if (id < 0) throw CaseError(l.no, "未知の技です: " + m);
        if (id == mv::Struggle) throw CaseError(l.no, "わるあがき は覚えられません");
        if (std::count(p.moves.begin(), p.moves.end(), id)) throw CaseError(l.no, "技が重複しています: " + m);
        p.moves.push_back(id);
    }
    if (p.moves.size() > 4) throw CaseError(l.no, "技は 4 つまでです");
    if (kv.count("item") && kv["item"] != "none") {
        p.item = findItem(kv["item"]);
        if (p.item < 0) throw CaseError(l.no, "使えない持ち物です: " + kv["item"]);
    }
    if (kv.count("happiness")) p.happiness = toInt(kv["happiness"], 0, 255, l.no, "happiness");
    if (kv.count("hidden_power")) {
        auto v = split(kv["hidden_power"], "/");
        int t = findType(v[0]);
        if (v.size() != 2 || t < 0 || Type(t) == Type::Normal)
            throw CaseError(l.no, "hidden_power が正しくありません: " + kv["hidden_power"]);
        p.hiddenPower = {Type(t), toInt(v[1], 31, 70, l.no, "hidden_power の威力")};
    }
    if (!p.hiddenPower && std::count(p.moves.begin(), p.moves.end(), mv::HiddenPower))
        throw CaseError(l.no, "めざめるパワー を覚えているポケモンには hidden_power が必要です");
    auto perMove = [&](const char* key, int hi, std::vector<int>& out) {
        if (!kv.count(key)) return false;
        for (auto& v : split(kv[key], ",")) out.push_back(toInt(v, 0, hi, l.no, key));
        if (out.size() != p.moves.size()) throw CaseError(l.no, std::string(key) + " の数が技の数と違います");
        return true;
    };
    // PP の上限はドキュメントに書かれていないので、2 桁までを受け付ける。
    if (!perMove("pp", 99, p.pp))
        for (int m : p.moves) p.pp.push_back(moves()[m].pp);
    if (!perMove("ppup", 3, p.ppUp)) p.ppUp.assign(p.moves.size(), 0);
    return p;
}

Choice parseChoice(const std::string& s, int line) {
    if (s == "struggle") return {Choice::Struggle, -1};
    if (s == "none") return {Choice::None, -1};
    if (s.rfind("move", 0) == 0) return {Choice::Move, toInt(s.substr(4), 1, 4, line, "技の番号") - 1};
    if (s.rfind("switch", 0) == 0) return {Choice::Switch, toInt(s.substr(6), 1, 6, line, "手持ちの番号") - 1};
    throw CaseError(line, "未知の行動です: " + s);
}

// "1p=x 2p=y" を読む
std::map<int, std::string> parseSides(const Line& l) {
    std::map<int, std::string> out;
    for (size_t i = 1; i < l.words.size(); i++) {
        auto& w = l.words[i];
        size_t eq = w.find('=');
        int side = eq == std::string::npos ? -1 : toSide(w.substr(0, eq));
        if (side < 0 || side > 1) throw CaseError(l.no, "1p= か 2p= の形ではありません: " + w);
        if (!out.emplace(side, w.substr(eq + 1)).second) throw CaseError(l.no, "同じ側が 2 回書かれています");
    }
    return out;
}

void parseRng(const Line& l, Turn& turn) {
    int side = toSide(l.words[0]);
    if (side < 0 || l.words.size() < 2 || l.words[1].back() != ':') throw CaseError(l.no, "未知の行です: " + l.text);
    std::string kind = l.words[1].substr(0, l.words[1].size() - 1);
    RngLine r;
    r.line = l.no;
    if (kNamedKinds.count(kind)) {
        if (side == kBoth) throw CaseError(l.no, kind + " の側は 1p か 2p です");
        if (l.words.size() != 3) throw CaseError(l.no, "乱数の行が正しくありません: " + l.text);
        r.name = l.words[2];
    } else {
        auto it = rngKinds().find(kind);
        if (it == rngKinds().end()) throw CaseError(l.no, "未知の乱数の種類です: " + kind);
        if (it->second.both != (side == kBoth)) throw CaseError(l.no, kind + " の側が正しくありません");
        std::string rest;
        for (size_t i = 2; i < l.words.size(); i++) rest += l.words[i];
        auto parts = split(rest, "=>");
        if (parts.size() > 2 || (parts.size() == 2 && parts[1].empty()))
            throw CaseError(l.no, "乱数の行が正しくありません: " + l.text);
        auto nN = split(parts[0], "/");
        if (nN.size() != 2) throw CaseError(l.no, "n/N の形ではありません: " + parts[0]);
        r.N = toInt(nN[1], 1, 999, l.no, "N");
        if (it->second.N && r.N != it->second.N)
            throw CaseError(l.no, kind + " の N は " + std::to_string(it->second.N) + " です");
        r.n = toInt(nN[0], 1, r.N, l.no, "n");
        if (parts.size() == 2) {
            r.result = parts[1];
            if (it->second.label) {
                auto want = it->second.label(r.n);
                if (r.result != want) throw CaseError(l.no, "書かれた結果が違います: " + r.result + "（正しくは " + want + "）");
            } else if (r.result != "yes" && r.result != "no") {
                throw CaseError(l.no, "結果は yes か no です: " + r.result);
            }
        }
    }
    turn.rng[{side, kind}].push_back(r);
}

}  // namespace

Case parseCase(std::istream& in) {
    std::vector<Line> lines;
    std::string s;
    int no = 0;
    while (std::getline(in, s)) {
        no++;
        if (auto h = s.find('#'); h != std::string::npos) s.resize(h);
        if (!s.empty() && s.back() == '\r') s.pop_back();
        Line l{no, s, splitWords(s)};
        if (!l.words.empty()) lines.push_back(std::move(l));
    }
    size_t i = 0;
    auto joined = [](const Line& l) {
        std::string r;
        for (auto& w : l.words) r += (r.empty() ? "" : " ") + w;
        return r;
    };
    if (lines.empty() || joined(lines[0]) != "format: 1")
        throw CaseError(lines.empty() ? 1 : lines[0].no, "最初の行は format: 1 です");
    i = 1;
    Case c;
    if (i < lines.size() && lines[i].words[0] == "rule:") {
        auto r = joined(lines[i]);
        if (r == "rule: little_cup") c.littleCup = true;
        else if (r != "rule: normal") throw CaseError(lines[i].no, "未知のルールです: " + r);
        i++;
    }
    for (int side = 0; side < 2; side++) {
        std::string head = side == 0 ? "1p:" : "2p:";
        if (i >= lines.size() || lines[i].words.size() != 3 || lines[i].words[0] != "party" || lines[i].words[1] != head)
            throw CaseError(i < lines.size() ? lines[i].no : no, "party " + head + " <匹数> の行が必要です");
        int count = toInt(lines[i].words[2], 1, 6, lines[i].no, "匹数");
        int headLine = lines[i++].no;
        for (int k = 0; k < count; k++, i++) {
            if (i >= lines.size() || lines[i].words[0] == "party" || lines[i].words[0] == "turn")
                throw CaseError(headLine, "ポケモンの行が足りません");
            c.party[side].push_back(parsePokemon(lines[i]));
        }
    }
    while (i < lines.size()) {
        auto& head = lines[i];
        if (head.words[0] != "turn" || head.words.size() != 2) throw CaseError(head.no, "turn <番号> の行が必要です: " + joined(head));
        int num = int(c.turns.size()) + 1;
        if (toInt(head.words[1], 1, 999999, head.no, "ターンの番号") != num)
            throw CaseError(head.no, "ターンの番号は " + std::to_string(num) + " です");
        Turn t;
        t.line = head.no;
        i++;
        if (i >= lines.size() || lines[i].words[0] != "choose:")
            throw CaseError(i < lines.size() ? lines[i].no : head.no, "turn の行の次に choose: の行が必要です");
        auto sides = parseSides(lines[i]);
        if (sides.size() != 2) throw CaseError(lines[i].no, "choose には両方の側の行動が必要です");
        t.chooseLine = lines[i].no;
        for (auto& [side, v] : sides) t.choose[side] = parseChoice(v, lines[i].no);
        for (i++; i < lines.size() && lines[i].words[0] != "turn"; i++) {
            auto& l = lines[i];
            if (l.words[0] == "choose:") throw CaseError(l.no, "choose は各ターンに 1 行です");
            if (l.words[0] == "replace:") {
                Replace r;
                r.line = l.no;
                auto rs = parseSides(l);
                if (rs.empty()) throw CaseError(l.no, "replace の側がありません");
                for (auto& [side, v] : rs) r.index[side] = toInt(v, 1, 6, l.no, "手持ちの番号") - 1;
                t.replaces.push_back(r);
            } else {
                parseRng(l, t);
            }
        }
        c.turns.push_back(std::move(t));
    }
    return c;
}
