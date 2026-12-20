// ケース（.case）の読み込み。書式は io_format.md の 2〜6 章。
#pragma once
#include <deque>
#include <istream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "data.hpp"

struct CaseError : std::runtime_error {
    int line;
    CaseError(int line, const std::string& msg) : std::runtime_error(msg), line(line) {}
};

struct PokemonSpec {
    std::string name;
    std::vector<Type> types;
    int level = 0;
    char sex = 0;  // m, f, n（性別なし）
    int maxHp = 0;
    int stats[5] = {};  // ATK〜SPD
    std::vector<int> moves;
    std::vector<int> pp, ppUp;
    int item = -1;  // -1 はなし
    int happiness = 255;
    std::optional<std::pair<Type, int>> hiddenPower;
};

struct Choice {
    enum Kind { Move, Switch, Struggle, None } kind = None;
    int index = -1;  // 0 始まり
};

struct RngLine {
    int line = 0;
    int n = 0, N = 0;       // 番号で書くもの
    std::string result;     // => の右。省略時は空
    std::string name;       // 直接書くもの
};

struct Replace {
    int line = 0;
    int index[2] = {-1, -1};  // 0 始まり。-1 は書かれていない
};

constexpr int kBoth = 2;  // 乱数の側 both

struct Turn {
    int line = 0, chooseLine = 0;
    Choice choose[2];
    std::deque<Replace> replaces;
    std::map<std::pair<int, std::string>, std::deque<RngLine>> rng;
};

struct Case {
    bool littleCup = false;
    std::vector<PokemonSpec> party[2];
    std::vector<Turn> turns;
};

Case parseCase(std::istream& in);
