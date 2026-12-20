#include "data.hpp"

#include <cstdio>
#include <cstdlib>

static const std::vector<Move> kMoves = {
#include "moves.inc"
};
static const std::vector<Item> kItems = {
#include "items.inc"
};
static const int kChart[kTypeCount][kTypeCount] = {
#include "type_chart.inc"
};
struct HalfFirst { Type attack, half, dbl; };
static const HalfFirst kHalfFirst[] = {
#include "half_first.inc"
};
static const char* const kTypeNames[] = {
    "ノーマル", "ほのお", "みず", "でんき", "くさ", "こおり", "かくとう", "どく", "じめん",
    "ひこう", "エスパー", "むし", "いわ", "ゴースト", "ドラゴン", "あく", "はがね", "？？？"};

const std::vector<Move>& moves() { return kMoves; }
const std::vector<Item>& items() { return kItems; }

template <class T>
static int findIn(const std::vector<T>& table, std::string_view name) {
    for (size_t i = 0; i < table.size(); i++)
        if (name == table[i].name) return int(i);
    return -1;
}
int findMove(std::string_view name) { return findIn(kMoves, name); }
int findItem(std::string_view name) { return findIn(kItems, name); }
int findType(std::string_view name) {
    for (int i = 0; i < kTypeCount; i++)
        if (name == kTypeNames[i]) return i;
    return -1;
}
const char* typeName(Type t) { return kTypeNames[int(t)]; }

static int require(int id, std::string_view name) {
    if (id < 0) {
        std::fprintf(stderr, "内部エラー: 表に %.*s がありません\n", int(name.size()), name.data());
        std::abort();
    }
    return id;
}
int moveId(std::string_view name) { return require(findMove(name), name); }
int itemId(std::string_view name) { return require(findItem(name), name); }

int typeChart(Type attack, Type defend) {
    if (attack == Type::Unknown || defend == Type::Unknown) return 10;
    return kChart[int(attack)][int(defend)];
}
bool halfFirst(Type attack, Type half, Type dbl) {
    for (auto& h : kHalfFirst)
        if (h.attack == attack && h.half == half && h.dbl == dbl) return true;
    return false;
}
bool isPhysical(Type t) {
    switch (t) {
        case Type::Fire: case Type::Water: case Type::Grass: case Type::Electric:
        case Type::Psychic: case Type::Ice: case Type::Dragon: case Type::Dark:
            return false;
        default:
            return true;
    }
}

// kMoves・kItems と同じ翻訳単位に置き、初期化の順番を保証する。
namespace mv {
const int Struggle = moveId("わるあがき"), Gust = moveId("かぜおこし"), Twister = moveId("たつまき"),
    Whirlwind = moveId("ふきとばし"), Thunder = moveId("かみなり"), Earthquake = moveId("じしん"),
    Fissure = moveId("じわれ"), Magnitude = moveId("マグニチュード"), Swift = moveId("スピードスター"),
    FeintAttack = moveId("だましうち"), VitalThrow = moveId("あてみなげ"), DreamEater = moveId("ゆめくい"),
    Fly = moveId("そらをとぶ"), Dig = moveId("あなをほる"), SkullBash = moveId("ロケットずつき"),
    SolarBeam = moveId("ソーラービーム"), RazorWind = moveId("かまいたち"), Snore = moveId("いびき"),
    SleepTalk = moveId("ねごと"), Metronome = moveId("ゆびをふる"), MirrorMove = moveId("オウムがえし"),
    Encore = moveId("アンコール"), Mimic = moveId("ものまね"), Sketch = moveId("スケッチ"),
    Transform = moveId("へんしん"), FlameWheel = moveId("かえんぐるま"), SacredFire = moveId("せいなるほのお"),
    Guillotine = moveId("ハサミギロチン"), HiddenPower = moveId("めざめるパワー"), Pursuit = moveId("おいうち"),
    FuryCutter = moveId("れんぞくぎり"), Rage = moveId("いかり"), Rollout = moveId("ころがる"),
    Bide = moveId("がまん"), Counter = moveId("カウンター"), MirrorCoat = moveId("ミラーコート"),
    Stomp = moveId("ふみつけ"), Twineedle = moveId("ダブルニードル"), FutureSight = moveId("みらいよち"),
    Protect = moveId("まもる"), Detect = moveId("みきり"), Endure = moveId("こらえる"),
    DestinyBond = moveId("みちづれ"), Thief = moveId("どろぼう"), HyperBeam = moveId("はかいこうせん");
}
namespace it {
const int QuickClaw = itemId("せんせいのツメ"), KingsRock = itemId("おうじゃのしるし"),
    FocusBand = itemId("きあいのハチマキ"), BrightPowder = itemId("ひかりのこな"),
    Leftovers = itemId("たべのこし"), Berry = itemId("きのみ"), BerryJuice = itemId("きのみジュース"),
    GoldBerry = itemId("おうごんのみ"), PsnCure = itemId("どくけしのみ"), PrzCure = itemId("まひなおしのみ"),
    BurntBerry = itemId("やけたきのみ"), IceBerry = itemId("こおったきのみ"), MintBerry = itemId("はっかのみ"),
    BitterBerry = itemId("にがいきのみ"), MiracleBerry = itemId("きせきのみ"),
    MysteryBerry = itemId("ふしぎなきのみ"), BerserkGene = itemId("はかいのいでんし"),
    ScopeLens = itemId("ピントレンズ"), LuckyPunch = itemId("ラッキーパンチ"), Stick = itemId("ながねぎ"),
    ThickClub = itemId("ふといホネ"), LightBall = itemId("でんきだま"), MetalPowder = itemId("メタルパウダー");
}
