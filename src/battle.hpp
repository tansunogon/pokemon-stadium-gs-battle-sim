// バトルの進行。章の番号はドキュメント（pokemon-stadium-gs-battle-mechanics）のもの。
// 「解釈 n」は INTERPRETATIONS.md の番号。
#pragma once
#include <functional>
#include <ostream>
#include <string>
#include <vector>

#include "case.hpp"
#include "data.hpp"

// 手持ちのポケモン。交代しても残るもの
struct Mon {
    const PokemonSpec* spec = nullptr;
    int hp = 0;
    Status status = Status::None;
    int sleepLeft = 0;  // 技を使おうとするたびに 1 減り、0 で目を覚ます
    int item = -1;
    std::vector<int> pp;
};

struct Slot {
    int move = -1;
    int own = -1;        // 本来の技なら手持ちの技の番号。PP は手持ち側にある
    int borrowedPp = 0;  // へんしん・ものまね で覚えた技の PP
    int mimicOwn = -1;   // ものまね で覚えた技なら、元の ものまね の手持ちの技の番号
    bool spiteShort = false;  // うらみ で減る量に足りずに PP が 0 になった（items.md ふしぎなきのみ）
};

// 場に出ているポケモン。交代すると消えるもの
struct Active {
    int index = 0;
    std::string species;
    std::vector<Type> types;
    int raw[5] = {};  // ランクなしの能力値
    int cur[5] = {};  // ランク・やけど・まひ を反映した能力値
    int stage[STAT_COUNT] = {};
    std::vector<Slot> slots;
    bool transformed = false;
    const PokemonSpec* hiddenPowerOf = nullptr;  // めざめるパワー のタイプと威力を決めるポケモン

    int confusion = 0;
    bool attracted = false, flinched = false;
    bool leechSeed = false, cursed = false, nightmare = false;
    int perish = 0, trap = 0;
    bool meanLooking = false;  // 自分が くろいまなざし系 の効果を出している
    int substitute = 0;
    bool focusEnergy = false, mist = false, foresight = false, lockedOn = false;
    bool toxic = false;  // もうどくの効果
    int toxicCount = 0;
    bool minimized = false, curled = false, destinyBond = false;
    int protectCount = 0;  // 続けて成功した回数
    bool protecting = false, enduring = false;

    bool recharge = false;
    int charging = -1;  // ためている技
    enum { Ground, InSky, Underground } where = Ground;
    int rampageLeft = 0;
    int lockedMove = -1;  // 続けて出している技（あばれる系・ころがる）
    int rolloutCount = 0;  // すでに当てた回数
    int furyCount = 0;
    bool raging = false;
    int rageValue = 0;
    int bideTotal = 0, bideTurn = 0, bideStored = 0;
    int lockCaller = -1;  // 続けている技を呼び出した技（ゆびをふる など）

    int disabledMove = -1, disableLeft = 0;
    int encoreMove = -1, encoreLeft = 0;
    bool encoreEmpty = false;  // アンコールされた ほえる・ふきとばし で相手を交代させ、出す技がない（block.md）
    int lastMove = -1;  // 最後に使った技。相手が交代しても残る（アンコール 用）
    int lastSeen = -1;  // 最後に使った技。どちらかが交代すると忘れる
    int usedMove = -1;  // このターンに使った技（カウンター・ミラーコート 用）
    int damageTaken = 0;  // このターンに相手の技で最後に受けたダメージ（カウンター・ミラーコート 用）
    bool frozenThisTurn = false;
};

struct Side {
    std::vector<Mon> party;
    Active active;
    int reflect = 0, lightScreen = 0, safeguard = 0;
    bool spikes = false;
    int futureTurns = 0, futureDamage = 0;  // この側が使った みらいよち
    bool futureUnhit = false;               // 前のターンの終わりに、相手が HP 0 で当たらなかった みらいよち がある
    bool acted = false;                     // このターンの行動が終わった
};

class Battle {
public:
    explicit Battle(const Case& c);
    // 最後まで進めてトレースを返す。使われなかった乱数の警告は warn に書く。
    std::string run(std::ostream& warn);

private:
    struct Finished {};
    struct Act {
        enum Kind { None, Switch, Move, Recharge, Idle } kind = None;  // Idle: 何もせずに行動が終わる
        int move = -1;  // Switch のときは手持ちの番号
        int slot = -1;
        bool continued = false;  // 前のターンから続いている
    };

    const Case& case_;
    Turn turn_;
    Side side_[2];
    Weather weather_ = Weather::None;
    int weatherLeft_ = 0;
    bool critLeft_ = false;               // 次の技に残っている急所（06 急所の判定をしない技）
    Type lastMoveType_ = Type::Unknown;   // 直前に出た技のタイプ（07 自分を攻撃する）
    int explodedBy_ = -1;
    bool destinyTriggered_ = false;
    int lastActor_ = 0;          // 最後に行動した側
    bool moveUsed_ = false;      // 最後の行動で技が出た（外れたときも含む）
    int actionItem_[2] = {-1, -1};  // 最後の行動が始まったときの、両方の場のポケモンの持ち物
    int caller_ = -1;  // 呼び出した技（ゆびをふる など）を処理中なら、その技
    std::string out_;

    Active& act(int s) { return side_[s].active; }
    Mon& mon(int s) { return side_[s].party[act(s).index]; }
    const Mon& mon(int s) const { return side_[s].party[side_[s].active.index]; }
    static int maxHp(const Mon& m) { return m.spec->maxHp; }
    bool fainted(int s) const { return mon(s).hp <= 0; }
    int aliveCount(int s) const;
    std::vector<int> benchAlive(int s) const;
    bool hasType(int s, Type t);
    int& ppOf(int s, Slot& slot);
    bool hasPp(int s);
    int findSlot(int s, int move);
    static bool isCallerMove(int move);

    // 乱数
    [[noreturn]] void fail(const std::string& msg, int line = 0);
    bool hasRng(int s, const std::string& kind);
    RngLine takeRng(int s, const std::string& kind, const std::string& what);
    int pick(int s, const std::string& kind, int N);
    bool chance(int s, const std::string& kind, int k, int N);
    void finishRng(std::ostream& warn);

    // battle.cpp: 進行
    void runTurn();
    void berserkGene(int s);
    void validateChoice(int s);
    Act effective(int s);
    void resetBySelection(int s, const Act& a);
    int decideFirst();
    void perform(int s);
    bool canAct(int s, const Act& a);
    void interrupt(int s);
    bool afterAction(int s);
    void residual(int s);
    void bothSwitched(int first, int second);
    void endPhase();
    void stepCheck();
    void checkFinished();
    void replaceFainted();
    int takeReplace(int s, Replace& r);
    Replace nextReplace(bool need1, bool need2);
    void sendOut(int s, int index, bool baton, bool byMove);

    // 能力値・状態
    void recompute(int s);
    void recomputeStat(int s, int stat);
    bool canChange(int s, int stat, int delta);
    bool changeStage(int s, int stat, int delta);
    bool canInflict(int s, Status st, Type moveType);
    void inflict(int s, Status st, int by, bool byStatusMove = false);
    void clearStatus(int s);
    void cureByBerry(int s);
    bool canConfuse(int s);
    void confuse(int s, int by);
    void heal(int s, int amount);
    void hurt(int s, int amount);

    // damage.cpp
    int effectiveness(Type attack, Type defend, int target);
    bool immune(Type attack, int target);
    bool rollCrit(int s, int move);
    int baseDamage(int s, Type type, int power, bool crit, bool explode, bool selfHit = false);
    int capDamage(int d);
    int applyModifiers(int s, int move, Type type, int d);
    int applyRandom(int s, const std::string& kind, int d);
    int dealDamage(int s, int d, bool spare = false);
    bool checkHit(int s, int move, bool matters = true, const std::string& kind = "accuracy");
    int selfHitDamage(int s);

    // actions.cpp
    void useMove(int s, int move, bool continued);
    void callMove(int s, int by, int move);
    void attack(int s, int move);
    void beatUp(int s, int move);
    void counter(int s, int move);
    void bide(int s, bool continued);
    void futureHit(int s);
    void secondary(int s, int move, Type type, bool hadSubstitute);
    void kingsRock(int s, int move);
    void statusMove(int s, int move);
    void missed(int s, int move, bool noEffect, const std::function<int()>& wouldDeal);

    // trace.cpp
    void emit(const std::string& head);
    void emitFinal(const std::string& result);
    std::string monFields(int s, int index, bool active);
};
