#include "battle.hpp"

#include <algorithm>

Battle::Battle(const Case& c) : case_(c) {
    for (int s = 0; s < 2; s++)
        for (auto& spec : c.party[s]) {
            Mon m;
            m.spec = &spec;
            m.hp = spec.maxHp;
            m.item = spec.item;
            m.pp = spec.pp;
            side_[s].party.push_back(m);
        }
}

std::string Battle::run(std::ostream& warn) {
    out_ = "format: 1\n";
    for (int s = 0; s < 2; s++) sendOut(s, 0, false, false);
    for (size_t i = 0; i < case_.turns.size(); i++) {
        turn_ = case_.turns[i];
        out_ += "\nturn " + std::to_string(i + 1) + "\n";
        bool finished = false;
        try {
            runTurn();
        } catch (Finished&) {
            finished = true;
        }
        finishRng(warn);
        if (finished) {
            if (i + 1 < case_.turns.size()) throw CaseError(case_.turns[i + 1].line, "決着したあとにターンが残っています");
            break;
        }
    }
    return out_;
}

// ---- 参照 ----

int Battle::aliveCount(int s) const {
    return int(std::count_if(side_[s].party.begin(), side_[s].party.end(), [](auto& m) { return m.hp > 0; }));
}
std::vector<int> Battle::benchAlive(int s) const {
    std::vector<int> r;
    for (int i = 0; i < int(side_[s].party.size()); i++)
        if (i != side_[s].active.index && side_[s].party[i].hp > 0) r.push_back(i);
    return r;
}
bool Battle::hasType(int s, Type t) {
    auto& ts = act(s).types;
    return std::count(ts.begin(), ts.end(), t) > 0;
}
int& Battle::ppOf(int s, Slot& slot) { return slot.own >= 0 ? mon(s).pp[slot.own] : slot.borrowedPp; }
bool Battle::hasPp(int s) {
    for (auto& sl : act(s).slots)
        if (ppOf(s, sl) > 0) return true;
    return false;
}
int Battle::findSlot(int s, int move) {
    auto& v = act(s).slots;
    for (size_t i = 0; i < v.size(); i++)
        if (v[i].move == move) return int(i);
    return -1;
}
bool Battle::isCallerMove(int move) {
    return move == mv::Metronome || move == mv::MirrorMove || move == mv::SleepTalk;
}

// ---- 乱数（io_format 6 章） ----

static const char* sideName(int s) { return s == 0 ? "1p" : s == 1 ? "2p" : "both"; }

void Battle::fail(const std::string& msg, int line) { throw CaseError(line ? line : turn_.line, msg); }

bool Battle::hasRng(int s, const std::string& kind) {
    auto i = turn_.rng.find({s, kind});
    return i != turn_.rng.end() && !i->second.empty();
}
RngLine Battle::takeRng(int s, const std::string& kind, const std::string& what) {
    if (!hasRng(s, kind)) fail(std::string("必要な乱数がありません: ") + sideName(s) + " " + kind + ": " + what);
    auto& q = turn_.rng[{s, kind}];
    RngLine r = q.front();
    q.pop_front();
    return r;
}
int Battle::pick(int s, const std::string& kind, int N) {
    RngLine r = takeRng(s, kind, "n/" + std::to_string(N));
    if (r.N != N) fail(kind + " の N は " + std::to_string(N) + " です", r.line);
    return r.n;
}
bool Battle::chance(int s, const std::string& kind, int k, int N) {
    RngLine r = takeRng(s, kind, "n/" + std::to_string(N));
    if (r.N != N) fail(kind + " の N は " + std::to_string(N) + " です", r.line);
    bool yes = r.n <= k;
    if (!r.result.empty() && r.result != (yes ? "yes" : "no"))
        fail(std::string("書かれた結果が違います: ") + r.result + "（正しくは " + (yes ? "yes" : "no") + "、" +
                 std::to_string(k) + "/" + std::to_string(N) + "）", r.line);
    return yes;
}
void Battle::finishRng(std::ostream& warn) {
    if (!turn_.replaces.empty()) fail("使われない replace です", turn_.replaces.front().line);
    static const char* const quiet[] = {"crit", "damage", "accuracy", "secondary", "magnitude", "psywave", "tri_attack", "future_damage"};
    for (auto& [key, q] : turn_.rng) {
        if (std::find(std::begin(quiet), std::end(quiet), key.second) != std::end(quiet)) continue;
        for (auto& r : q) warn << r.line << ": 警告: 使われなかった乱数です: " << sideName(key.first) << " " << key.second << "\n";
    }
}

// ---- 1 ターンの流れ（01） ----

void Battle::runTurn() {
    for (auto& sd : side_) sd.acted = false;
    explodedBy_ = -1;
    for (int s = 0; s < 2; s++) berserkGene(s);
    for (int s = 0; s < 2; s++) validateChoice(s);
    Act a[2] = {effective(0), effective(1)};
    for (int s = 0; s < 2; s++) resetBySelection(s, a[s]);

    if (a[0].kind == Act::Switch && a[1].kind == Act::Switch) {
        int first = pick(kBoth, "switch_order", 2) - 1;
        bothSwitched(first, 1 - first);
    } else if (a[0].kind == Act::Switch || a[1].kind == Act::Switch) {
        int s = a[0].kind == Act::Switch ? 0 : 1, o = 1 - s;
        // 02 おいうちと交代。HP 0 のまま残っているポケモン（08 まきびし）の交代には割り込まない
        bool pursued = a[o].kind == Act::Move && a[o].move == mv::Pursuit && !fainted(s);
        if (pursued) perform(o);  // 倒しても交代はそのまま行い、定期ダメージも受ける
        sendOut(s, a[s].move, false, false);
        side_[s].acted = true;
        // 相手（交代した側）の行動が終わった。前のターンから残っている まもる などもここで終わる（protect.md）
        act(o).destinyBond = act(o).protecting = act(o).enduring = false;
        bool ended = afterAction(s);
        // delayed.md 当たるときの きあいのハチマキ・ひかりのこな: おいうち を使ったターンは、交代で出てきたポケモンの
        // 持ち物を見る。出てきてすぐにひんしになったときは、おいうち が出ていれば交代した側が最後に行動した側になり、
        // 出ていなければ引っ込めたポケモンの持ち物のまま
        if (pursued) {
            bool newcomerFainted = act(s).index != a[s].move;  // すでに代わりが出ている
            if (!newcomerFainted || moveUsed_) actionItem_[s] = side_[s].party[a[s].move].item;
            if (newcomerFainted && moveUsed_) lastActor_ = s;
        }
        if (!ended) {
            if (!pursued) perform(o);
            afterAction(o);
        }
    } else {
        int first = decideFirst();
        perform(first);
        if (!afterAction(first)) {
            perform(1 - first);
            afterAction(1 - first);
        }
    }
    endPhase();
}

// items.md はかいのいでんし
void Battle::berserkGene(int s) {
    if (mon(s).item != it::BerserkGene) return;
    mon(s).item = -1;
    changeStage(s, ATK, +2);
    act(s).confusion = pick(s, "confuse_turns", 4) + 1;
}

void Battle::validateChoice(int s) {
    const Choice& c = turn_.choose[s];
    auto bad = [&](const std::string& why) { fail(std::string(sideName(s)) + " の行動は選べません: " + why, turn_.chooseLine); };
    Active& a = act(s);
    bool forced = a.recharge || a.charging >= 0 || a.lockedMove >= 0;
    if (forced != (c.kind == Choice::None)) bad(forced ? "選択がない場面です（none を書きます）" : "行動を選ぶ場面です");
    switch (c.kind) {
        case Choice::None: return;
        case Choice::Struggle:
            if (hasPp(s)) bad("PP が残っている技があります");
            return;
        case Choice::Switch:
            if (c.index >= int(side_[s].party.size())) bad("その番号の手持ちはいません");
            if (c.index == a.index) bad("すでに場に出ています");
            if (side_[s].party[c.index].hp <= 0) bad("ひんしのポケモンです");
            if (a.trap > 0 || act(1 - s).meanLooking) bad("交代できない状態です");
            return;
        case Choice::Move: {
            if (c.index >= int(a.slots.size())) bad("その番号の技はありません");
            Slot& sl = a.slots[c.index];
            if (ppOf(s, sl) <= 0) bad("PP がありません");
            if (sl.move == a.disabledMove)  // block.md かなしばり
                for (auto& o : a.slots)
                    if (o.move != a.disabledMove && ppOf(s, o) > 0) bad("かなしばり を受けています");
            return;
        }
    }
}

// 実際に行うこと。続けて出す技・がまん・アンコール を反映する
Battle::Act Battle::effective(int s) {
    Active& a = act(s);
    const Choice& c = turn_.choose[s];
    if (a.recharge) return {Act::Recharge, -1, -1, false};
    if (a.charging >= 0) return {Act::Move, a.charging, -1, true};
    if (a.lockedMove >= 0) return {Act::Move, a.lockedMove, -1, true};
    if (c.kind == Choice::Switch) return {Act::Switch, c.index, -1, false};
    if (a.bideTotal > 0) return {Act::Move, mv::Bide, -1, true};
    if (a.encoreMove >= 0 && a.encoreEmpty) return {Act::Idle, a.encoreMove, -1, false};
    if (a.encoreMove >= 0)
        if (int sl = findSlot(s, a.encoreMove); sl >= 0) return {Act::Move, a.encoreMove, sl, false};
    if (c.kind == Choice::Struggle) return {Act::Move, mv::Struggle, -1, false};
    if (c.kind == Choice::Move) return {Act::Move, a.slots[c.index].move, c.index, false};
    return {};
}

// 選んだ技によって途切れる数え方（protect.md・consecutive.md）
void Battle::resetBySelection(int s, const Act& a) {
    Active& u = act(s);
    if (a.move != mv::Protect && a.move != mv::Detect && a.move != mv::Endure) u.protectCount = 0;
    // ねごと などで出た れんぞくぎり も、選んだ技は れんぞくぎり ではないので数え直しになる
    if (a.kind != Act::Move || a.move != mv::FuryCutter) u.furyCount = 0;
    if (a.kind != Act::Move || a.move != mv::Rage) {
        u.raging = false;
        u.rageValue = 0;
    }
}

// 02 行動順の決定（両方が技を使うとき）
int Battle::decideFirst() {
    int pr[2];
    for (int s = 0; s < 2; s++) {
        Act a = effective(s);
        // 技が出ないアンコールの間（Idle）は、優先度 0 の技を選んだときと同じ（block.md アンコール）
        pr[s] = a.kind == Act::Move && !(a.continued && act(s).lockCaller >= 0) ? moves()[a.move].priority : 0;
    }
    if (pr[0] != pr[1]) return pr[0] > pr[1] ? 0 : 1;
    bool claw[2] = {mon(0).item == it::QuickClaw, mon(1).item == it::QuickClaw};
    int f = claw[0] && claw[1] ? pick(kBoth, "claw_order", 2) - 1 : 0;
    for (int s : {f, 1 - f})
        if (claw[s] && chance(s, "quick_claw", 60, 256)) return s;
    int a = act(0).cur[SPE], b = act(1).cur[SPE];
    if (a != b) return a > b ? 0 : 1;
    return pick(kBoth, "speed_tie", 2) - 1;
}

// 技を使う行動を 1 回行う
void Battle::perform(int s) {
    explodedBy_ = -1;
    destinyTriggered_ = false;
    moveUsed_ = false;
    act(s).destinyBond = false;  // delayed.md みちづれ: 自分が次に行動するまで
    lastActor_ = s;
    for (int i = 0; i < 2; i++) actionItem_[i] = mon(i).item;
    Act a = effective(s);
    resetBySelection(s, a);
    Active& u = act(s);
    // block.md アンコール: 出す技がないときは、行動できるかの判定もせずに終わる
    bool can = a.kind != Act::Idle && canAct(s, a);
    // block.md うらみ: 選んだあとで PP が 0 になった技は出ない。れんぞくぎり は数え直しにならない（consecutive.md）
    bool noPp = can && !a.continued && a.slot >= 0 && ppOf(s, u.slots[a.slot]) <= 0;
    if (noPp) {
        int fury = u.furyCount;
        interrupt(s);
        u.furyCount = fury;
    } else if (can) {
        // delayed.md: 当たらなかった みらいよち をすぐに出すときは、PP が減らず、使った技として記録されない
        bool unhitFuture = a.move == mv::FutureSight && side_[s].futureUnhit;
        if (!a.continued && a.slot >= 0 && !unhitFuture) {
            ppOf(s, u.slots[a.slot])--;
        }
        if (!a.continued) u.lockCaller = -1;
        caller_ = a.continued ? u.lockCaller : -1;
        // 最後に使った技。呼び出した技では、呼び出したほうの技になる
        int used = caller_ >= 0 ? caller_ : a.move;
        if (!unhitFuture && (a.move != mv::Bide || !a.continued)) {  // がまん は、使った最初のターンだけ数える
            u.usedMove = used;
            // block.md 共通ルール: この 6 つは「最後に使った技」にならず、それより前の技も忘れられる
            bool none = isCallerMove(used) || used == mv::Mimic || used == mv::Sketch || used == mv::Transform;
            u.lastMove = u.lastSeen = none ? -1 : used;
        }
        moveUsed_ = true;
        useMove(s, a.move, a.continued);
        caller_ = -1;
    } else if (a.kind != Act::Idle) {
        interrupt(s);
    }
    if (destinyTriggered_) mon(s).hp = 0;
    destinyTriggered_ = false;
    // 相手の行動が終わるまで続くもの
    act(1 - s).destinyBond = act(1 - s).protecting = act(1 - s).enduring = false;
    side_[s].acted = true;
}

// 07 行動できない場面の順番
bool Battle::canAct(int s, const Act& a) {
    Active& u = act(s);
    Mon& m = mon(s);
    if (a.kind == Act::Recharge) {
        u.recharge = false;
        return false;
    }
    if (m.status == Status::Sleep) {
        if (--m.sleepLeft <= 0) {
            clearStatus(s);
            u.furyCount = 0;  // consecutive.md れんぞくぎり
        } else if (a.kind != Act::Move || (a.move != mv::Snore && a.move != mv::SleepTalk)) {
            return false;
        }
    }
    if (m.status == Status::Freeze) {
        if (a.kind != Act::Move || (a.move != mv::FlameWheel && a.move != mv::SacredFire)) return false;
        clearStatus(s);
    }
    if (u.flinched) return false;
    // かなしばり の残りは、はかいこうせん の反動・ねむり・こおり・ひるみ で動けなかったとき以外に減る（block.md）
    if (u.disabledMove >= 0 && --u.disableLeft <= 0) u.disabledMove = -1;
    if (u.confusion > 0 && --u.confusion > 0 && chance(s, "confusion", 1, 2)) {
        hurt(s, selfHitDamage(s));
        critLeft_ = false;  // 06 急所の判定をしない技
        return false;
    }
    if (u.attracted && chance(s, "attract", 1, 2)) return false;
    if (a.kind == Act::Move && a.move == u.disabledMove) return false;
    if (m.status == Status::Paralysis && chance(s, "paralysis", 63, 256)) return false;
    return a.kind == Act::Move;
}

// 行動できなかったときに、続けて出す技を終える
void Battle::interrupt(int s) {
    Active& u = act(s);
    u.charging = -1;
    u.where = Active::Ground;
    u.rampageLeft = 0;
    u.lockedMove = -1;
    u.rolloutCount = 0;
    u.furyCount = 0;
    u.bideTotal = u.bideTurn = u.bideStored = 0;
    u.lockCaller = -1;
}

// 01 各行動の直後に起きること。ターンがここで終わるなら true
bool Battle::afterAction(int s) {
    std::string head = std::string("after ") + sideName(s);
    auto ended = [&] {
        checkFinished();
        emit(head);
        replaceFainted();
        return true;
    };
    if (fainted(0) || fainted(1)) return ended();
    residual(s);
    if (fainted(s)) return ended();
    emit(head);
    return false;
}

// 05 定期ダメージ
void Battle::residual(int s) {
    Active& a = act(s);
    Mon& m = mon(s);
    int max = maxHp(m);
    if (m.status == Status::Poison) {
        if (a.toxic) hurt(s, max / 16 * ++a.toxicCount);
        else hurt(s, max / 8);
    } else if (m.status == Status::Burn) {
        hurt(s, max / 8);
    }
    if (m.hp > 0 && a.leechSeed) {
        int d = std::min(m.hp, max / 8);
        hurt(s, d);
        heal(1 - s, d);
    }
    if (m.hp > 0 && a.nightmare && m.status == Status::Sleep) hurt(s, max / 4);
    if (m.hp > 0 && a.cursed) hurt(s, max / 4);
}

// 01 両方が交代したターン。代わりのポケモンが まきびし で倒れたときは、次の側の確認でひんしになる（08）
void Battle::bothSwitched(int first, int second) {
    for (int s : {first, second}) {
        sendOut(s, turn_.choose[s].index, false, false);
        side_[s].acted = true;
    }
    afterAction(second);
    afterAction(first);
}

// ---- ターン終了時（01） ----

void Battle::endPhase() {
    // 行動の直後に代わりに出たポケモンが まきびし で倒れていれば、ここで次を出す（08 まきびし）
    stepCheck();
    explodedBy_ = -1;
    // 1. みらいよち
    for (int s = 0; s < 2; s++) {
        Side& sd = side_[s];
        sd.futureUnhit = false;  // 次のターンに使わなければなくなる
        if (sd.futureTurns == 0 || --sd.futureTurns > 0) continue;
        if (fainted(1 - s)) {  // delayed.md 相手の HP がすでに 0 だと当たらない
            sd.futureUnhit = true;
            continue;
        }
        destinyTriggered_ = false;
        futureHit(s);
        if (destinyTriggered_) mon(s).hp = 0;
        destinyTriggered_ = false;
    }
    stepCheck();
    // 2. 天気
    if (weather_ != Weather::None && --weatherLeft_ == 0) weather_ = Weather::None;
    if (weather_ == Weather::Sand)
        for (int s = 0; s < 2; s++)
            if (!hasType(s, Type::Rock) && !hasType(s, Type::Ground) && !hasType(s, Type::Steel) &&
                act(s).where != Active::Underground)
                hurt(s, maxHp(mon(s)) / 8);
    stepCheck();
    // 3. しめつける系
    for (int s = 0; s < 2; s++)
        if (act(s).trap > 0 && --act(s).trap > 0) hurt(s, maxHp(mon(s)) / 16);
    stepCheck();
    // 4. ほろびのうた
    for (int s = 0; s < 2; s++)
        if (act(s).perish > 0 && --act(s).perish == 0) mon(s).hp = 0;
    stepCheck();
    // 5. たべのこし
    for (int s = 0; s < 2; s++)
        if (mon(s).item == it::Leftovers) heal(s, maxHp(mon(s)) / 16);
    // 6. ふしぎなきのみ
    for (int s = 0; s < 2; s++) {
        if (mon(s).item != it::MysteryBerry) continue;
        bool used = false;
        for (auto& sl : act(s).slots) {
            int& pp = ppOf(s, sl);
            int ups = sl.own >= 0 ? mon(s).spec->ppUp[sl.own] : 0;  // 借りた技には ポイントアップ がない
            if (pp > 0 || (ups > 0 && !sl.spiteShort)) continue;
            sl.spiteShort = false;
            pp += sl.move == mv::Sketch ? 1 : 5;
            used = true;
        }
        if (used) mon(s).item = -1;
    }
    // 7. こおりが治る判定
    for (int s = 0; s < 2; s++)
        if (mon(s).status == Status::Freeze && !act(s).frozenThisTurn && chance(s, "thaw", 25, 256)) clearStatus(s);
    // 8. しんぴのまもり
    for (auto& sd : side_)
        if (sd.safeguard > 0) sd.safeguard--;
    // 9. ひかりのかべ・リフレクター
    for (auto& sd : side_) {
        if (sd.lightScreen > 0) sd.lightScreen--;
        if (sd.reflect > 0) sd.reflect--;
    }
    // 10. きのみ
    for (int s = 0; s < 2; s++) {
        Mon& m = mon(s);
        int amount = m.item == it::Berry ? 10 : m.item == it::BerryJuice ? 20 : m.item == it::GoldBerry ? 30 : 0;
        if (amount && m.hp < maxHp(m) / 2) {
            heal(s, amount);
            m.item = -1;
        }
        bool cures = (m.item == it::PsnCure && m.status == Status::Poison) ||
                     (m.item == it::PrzCure && m.status == Status::Paralysis) ||
                     (m.item == it::BurntBerry && m.status == Status::Freeze) ||
                     (m.item == it::IceBerry && m.status == Status::Burn) ||
                     (m.item == it::MintBerry && m.status == Status::Sleep);
        if (cures) {
            cureByBerry(s);
            m.item = -1;
        } else if (m.item == it::MiracleBerry && (m.status != Status::None || act(s).confusion > 0)) {
            if (m.status != Status::None) cureByBerry(s);
            act(s).confusion = 0;
            m.item = -1;
        } else if (m.item == it::BitterBerry && act(s).confusion > 0) {
            act(s).confusion = 0;
            m.item = -1;
        }
    }
    // 11. アンコール
    for (int s = 0; s < 2; s++) {
        Active& a = act(s);
        if (a.encoreMove < 0) continue;
        int sl = findSlot(s, a.encoreMove);
        if (--a.encoreLeft <= 0 || sl < 0 || ppOf(s, a.slots[sl]) == 0) {
            a.encoreMove = -1;
            a.encoreEmpty = false;
        }
    }
    emit("end");
    for (int s = 0; s < 2; s++) {
        Active& a = act(s);
        a.flinched = a.frozenThisTurn = false;
        a.damageTaken = 0;
        a.usedMove = -1;
    }
}

// 01 ひんしの確認と交代のタイミング。1 の前と、1〜4 の処理のあとに 1 回ずつ
void Battle::stepCheck() {
    checkFinished();
    bool both = fainted(0) && fainted(1);
    replaceFainted();
    // 08 代わりに出たポケモンが まきびし で倒れたとき: 両方が同時に出て 2P 側が倒れたときだけ、もう一度だけ確認する
    if (both && fainted(1)) {
        checkFinished();
        replaceFainted();
    }
}

// ---- ひんしと交代（01） ----

void Battle::checkFinished() {
    int a = aliveCount(0), b = aliveCount(1);
    if (a > 0 && b > 0) return;
    std::string r = a > 0 ? "1p" : b > 0 ? "2p" : explodedBy_ >= 0 ? sideName(1 - explodedBy_) : "draw";
    emitFinal(r);
    throw Finished{};
}

// ひんしのポケモンの代わりを 1 回だけ出す。代わりが まきびし で倒れても、次の確認までは HP 0 のまま場に残る（08）
void Battle::replaceFainted() {
    bool need[2] = {fainted(0), fainted(1)};
    if (!need[0] && !need[1]) return;
    Replace r = nextReplace(need[0], need[1]);
    int index[2] = {-1, -1};
    for (int s = 0; s < 2; s++)
        if (need[s]) index[s] = takeReplace(s, r);
    explodedBy_ = -1;
    for (int s = 0; s < 2; s++)
        if (need[s]) sendOut(s, index[s], false, false);
    emit("replaced");
}

Replace Battle::nextReplace(bool need1, bool need2) {
    std::string who = need1 && need2 ? "1p と 2p" : need1 ? "1p" : "2p";
    if (turn_.replaces.empty()) fail("必要な replace がありません: " + who);
    Replace r = turn_.replaces.front();
    turn_.replaces.pop_front();
    if ((r.index[0] >= 0) != need1 || (r.index[1] >= 0) != need2) fail("replace の側が違います（必要なのは " + who + "）", r.line);
    return r;
}
int Battle::takeReplace(int s, Replace& r) {
    int i = r.index[s];
    auto alive = benchAlive(s);
    if (!std::count(alive.begin(), alive.end(), i)) fail("そのポケモンは出せません", r.line);
    return i;
}

// ポケモンを場に出す。baton: バトンタッチ、byMove: 技による交代
void Battle::sendOut(int s, int index, bool baton, bool byMove) {
    Active old = act(s), n;
    Mon& m = side_[s].party[index];
    n.index = index;
    n.species = m.spec->name;
    n.hiddenPowerOf = m.spec;
    n.types = m.spec->types;
    for (int i = 0; i < 5; i++) n.raw[i] = m.spec->stats[i];
    for (size_t i = 0; i < m.spec->moves.size(); i++) n.slots.push_back({m.spec->moves[i], int(i), 0});
    if (baton) {  // 07 バトンタッチで引き継ぐもの
        std::copy(std::begin(old.stage), std::end(old.stage), std::begin(n.stage));
        n.confusion = old.confusion;
        n.leechSeed = old.leechSeed;
        n.cursed = old.cursed;
        n.perish = old.perish;
        n.meanLooking = old.meanLooking;
        n.substitute = old.substitute;
        n.focusEnergy = old.focusEnergy;
        n.mist = old.mist;
        n.foresight = old.foresight;
        n.lockedOn = old.lockedOn;
        n.toxic = old.toxic;
        n.toxicCount = old.toxicCount;
        n.minimized = old.minimized;
        n.curled = old.curled;
        n.nightmare = old.nightmare && m.status == Status::Sleep;
        n.protecting = old.protecting;  // 前のターンから残っている効果（protect.md 次のターンに効果が残る場面）
        n.enduring = old.enduring;
    }
    act(s) = n;
    recompute(s);

    Active& o = act(1 - s);
    o.trap = 0;
    o.attracted = false;
    if (!baton) o.meanLooking = false;
    o.lastSeen = -1;
    if (!byMove) lastMoveType_ = Type::Unknown;
    if (side_[s].spikes && !hasType(s, Type::Flying)) hurt(s, maxHp(m) / 8);  // 08 まきびし
}

// ---- HP・能力値・状態 ----

// 最大HPを超えていれば、最大HPに戻る（08 HP 0 のポケモンが攻撃を受けたとき）
void Battle::heal(int s, int amount) { mon(s).hp = std::min(maxHp(mon(s)), mon(s).hp + amount); }
void Battle::hurt(int s, int amount) { mon(s).hp = std::max(0, mon(s).hp - amount); }

// 06 ランクと倍率の表
void Battle::recomputeStat(int s, int stat) {
    static const int pct[13] = {25, 28, 33, 40, 50, 66, 100, 150, 200, 250, 300, 350, 400};
    Active& a = act(s);
    a.cur[stat] = std::clamp(a.raw[stat] * pct[a.stage[stat] + 6] / 100, 1, 999);
}
// 能力値の計算し直し。やけど・まひ による低下も反映する
void Battle::recompute(int s) {
    for (int i = 0; i < 5; i++) recomputeStat(s, i);
    if (mon(s).status == Status::Burn) act(s).cur[ATK] /= 2;
    if (mon(s).status == Status::Paralysis) act(s).cur[SPE] /= 4;
}
// 06 上限・下限と、それ以上変化しないときの挙動
bool Battle::canChange(int s, int stat, int delta) {
    Active& a = act(s);
    if (delta > 0) return a.stage[stat] < 6 && (stat >= 5 || a.cur[stat] < 999);
    return a.stage[stat] > -6 && (stat >= 5 || a.cur[stat] > 1);
}
bool Battle::changeStage(int s, int stat, int delta) {
    if (!canChange(s, stat, delta)) return false;
    Active& a = act(s);
    a.stage[stat] = std::clamp(a.stage[stat] + delta, -6, 6);
    if (stat < 5) recomputeStat(s, stat);  // やけど・まひ による低下はここで消える
    return true;
}

// 05 状態異常の共通ルール、04 タイプによる状態異常の無効。みがわり は呼び出し側で見る
bool Battle::canInflict(int s, Status st, Type moveType) {
    Mon& m = mon(s);
    if (m.hp <= 0 || m.status != Status::None || side_[s].safeguard > 0) return false;
    auto partyHas = [&] {
        for (auto& p : side_[s].party)
            if (p.hp > 0 && p.status == st) return true;
        return false;
    };
    switch (st) {
        case Status::Poison: return !hasType(s, Type::Poison);
        case Status::Burn: return !(moveType == Type::Fire && hasType(s, Type::Fire));
        case Status::Freeze:
            return !(moveType == Type::Ice && hasType(s, Type::Ice)) && weather_ != Weather::Sun && !partyHas();
        case Status::Sleep: return !partyHas();
        default: return true;
    }
}
// by: 技を使った側（ねむりの長さの乱数の側）。byStatusMove: 追加効果ではなく変化技
void Battle::inflict(int s, Status st, int by, bool byStatusMove) {
    Mon& m = mon(s);
    int berry = st == Status::Poison ? it::PsnCure : st == Status::Burn ? it::IceBerry : st == Status::Freeze ? it::BurntBerry
              : st == Status::Paralysis ? it::PrzCure : it::MintBerry;
    bool cured = m.item == berry || m.item == it::MiracleBerry;
    int turns = 0;
    // きのみ ですぐに治るときは、ねむりの長さは結果に影響しないので、書かれていれば読むだけにする
    if (st == Status::Sleep && (!cured || hasRng(by, "sleep"))) {
        int n = pick(by, "sleep", 19);
        turns = n == 1 ? 1 : n <= 10 ? 2 : 3;
    }
    if (cured) {
        if (st == Status::Poison) {  // 残っていた もうどくの効果 も消える
            act(s).toxic = false;
            act(s).toxicCount = 0;
        }
        cureByBerry(s);
        if (m.item == it::MiracleBerry) act(s).confusion = 0;
        m.item = -1;
        return;
    }
    m.status = st;
    Active& a = act(s);
    if (st == Status::Burn) a.cur[ATK] /= 2;
    if (st == Status::Paralysis) {
        // transform.md 写した能力値と やけど・まひ: 変化技なら、写した低下を除いてから 1/4 にする
        if (byStatusMove) recomputeStat(s, SPE);
        a.cur[SPE] /= 4;
    }
    if (st == Status::Sleep) {
        m.sleepLeft = turns + 1;
        // 05 行動したあとに、相手の技でねむったとき: 続けて出す技は ころがる も含めてその場で終わる。反動は残る
        if (side_[s].acted) {
            a.charging = -1;
            a.where = Active::Ground;
            a.rampageLeft = 0;
            a.lockedMove = a.lockCaller = -1;
            a.rolloutCount = 0;
            a.bideTotal = a.bideTurn = a.bideStored = 0;
        }
    }
    if (st == Status::Freeze) {  // 05 こおり: ころがる 以外の続けて出す技と、反動がその場で終わる
        a.frozenThisTurn = true;
        a.charging = -1;
        a.where = Active::Ground;
        a.rampageLeft = 0;
        // まだ行動していなければ、そのターンの行動は がまん に決まっているので、行動できずに終わる（05 こおり）
        if (side_[s].acted) a.bideTotal = a.bideTurn = a.bideStored = 0;
        a.recharge = false;
        if (a.lockedMove != mv::Rollout) a.lockedMove = a.lockCaller = -1;
    }
}
void Battle::clearStatus(int s) {
    Mon& m = mon(s);
    Active& a = act(s);
    if (m.status == Status::Poison) {
        a.toxic = false;
        a.toxicCount = 0;
    }
    m.status = Status::None;
    m.sleepLeft = 0;
    a.nightmare = false;
}
// 状態異常がきのみで治った。へんしん で写した やけど・まひ の低下も消える（transform.md）
void Battle::cureByBerry(int s) {
    clearStatus(s);
    recompute(s);
}
bool Battle::canConfuse(int s) {
    return mon(s).hp > 0 && act(s).confusion == 0 && act(s).substitute == 0 && side_[s].safeguard == 0;
}
void Battle::confuse(int s, int by) {
    Mon& m = mon(s);
    if (m.item == it::BitterBerry || m.item == it::MiracleBerry) {
        if (hasRng(by, "confuse_turns")) pick(by, "confuse_turns", 4);
        m.item = -1;  // きせきのみ でも、こんらん だけが治り、状態異常は残る（items.md）
        return;
    }
    act(s).confusion = pick(by, "confuse_turns", 4) + 1;
}
