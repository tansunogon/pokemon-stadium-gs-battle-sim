// 技・タイプ・持ち物の表。値はすべてドキュメントの表から取ったもの（*.inc）。
#pragma once
#include <string>
#include <string_view>
#include <vector>

// 並びは相性表の列の順。Unknown は「？？？」と「タイプなし」。
enum class Type { Normal, Fire, Water, Electric, Grass, Ice, Fighting, Poison, Ground,
                  Flying, Psychic, Bug, Rock, Ghost, Dragon, Dark, Steel, Unknown };
constexpr int kTypeCount = 17;

enum Stat { ATK, DEF, SPE, SPA, SPD, ACC, EVA, STAT_COUNT };

enum class Status { None, Poison, Burn, Freeze, Paralysis, Sleep };

enum class Weather { None, Rain, Sun, Sand };

// 技の主な効果
enum class Eff {
    // 攻撃技
    Hit, Multi, Double, TripleKick, BeatUp, LevelDamage, FixedDamage, SuperFang, Psywave, Ohko,
    Counter, MirrorCoat, Bide, Flail, Return, Frustration, HiddenPower, Magnitude, Present,
    TwoTurn, HyperBeam, Recoil, JumpKick, Explode, Drain, Trap, Rampage, Rollout, FuryCutter,
    Rage, RapidSpin, FutureSight, Snore, FalseSwipe, Pursuit,
    // 変化技
    StatUp, StatDown, DefenseCurl, Minimize, Haze, PsychUp, BellyDrum, Sleep, Poison, Toxic,
    Paralyze, Confuse, Swagger, Attract, Protect, Endure, HealHalf, HealWeather, Rest, Reflect,
    LightScreen, Safeguard, Mist, Spikes, Weather, ForceSwitch, MeanLook, BatonPass, Disable,
    Encore, Spite, MirrorMove, Metronome, SleepTalk, Mimic, Nothing, Substitute, Transform,
    Conversion, Conversion2, DestinyBond, PerishSong, LeechSeed, Curse, Nightmare, LockOn,
    Foresight, PainSplit, HealBell, FocusEnergy,
};

// 攻撃技の追加効果
enum class Sec { None, Poison, Burn, Freeze, Paralyze, TriAttack, Flinch, Confuse, StatDown,
                 SelfUp, SelfUpAll, Thief };

struct Move {
    const char* name;
    Type type;
    bool isStatus;  // 変化技
    int power;      // 0 は「—」
    int accuracy;   // 0 は「—」（命中判定をしない）
    int pp;
    int priority;
    Eff eff;
    int arg, arg2;
    Sec sec;
    int secArg;
    int secChance;  // /256
};

struct Item {
    const char* name;
    Type boost;  // 強くするタイプ。Unknown はなし
};

const std::vector<Move>& moves();
const std::vector<Item>& items();

// 名前から番号。見つからなければ -1。
int findMove(std::string_view name);
int findItem(std::string_view name);
int findType(std::string_view name);  // ？？？ は見つからない
const char* typeName(Type t);

// 名前から番号。コード中の定数用で、見つからなければ異常終了する。
int moveId(std::string_view name);
int itemId(std::string_view name);

// 技のタイプ → 受けるタイプ の倍率の 10 倍
int typeChart(Type attack, Type defend);
// 0.5 倍と 2 倍が重なるとき、0.5 倍が先に掛かるか
bool halfFirst(Type attack, Type half, Type dbl);

// 03_damage.md「物理技と特殊技」
bool isPhysical(Type t);

// よく使う番号
namespace mv {
extern const int Struggle, Gust, Twister, Whirlwind, Thunder, Earthquake, Fissure, Magnitude,
    Swift, FeintAttack, VitalThrow, DreamEater, Fly, Dig, SkullBash, SolarBeam, RazorWind, Snore,
    SleepTalk, Metronome, MirrorMove, Encore, Mimic, Sketch, Transform, FlameWheel, SacredFire,
    Guillotine, HiddenPower, Pursuit, FuryCutter, Rage, Rollout, Bide, Counter, MirrorCoat,
    Stomp, Twineedle, FutureSight, Protect, Detect, Endure, DestinyBond, Thief, HyperBeam;
}
namespace it {
extern const int QuickClaw, KingsRock, FocusBand, BrightPowder, Leftovers, Berry, BerryJuice,
    GoldBerry, PsnCure, PrzCure, BurntBerry, IceBerry, MintBerry, BitterBerry, MiracleBerry,
    MysteryBerry, BerserkGene, ScopeLens, LuckyPunch, Stick, ThickClub, LightBall, MetalPowder;
}
