// 技の効果（moves/ の各ページ）
#include <algorithm>

#include "battle.hpp"

void Battle::callMove(int s, int by, int move) {
    if (caller_ < 0) caller_ = by;
    useMove(s, move, false);
}

// 技を出す。continued は、ためる技の攻撃のターンや、続けて出す技の 2 ターン目から
void Battle::useMove(int s, int move, bool continued) {
    const Move& m = moves()[move];
    Active& u = act(s);
    lastMoveType_ = m.type;
    if (m.eff == Eff::HiddenPower && u.hiddenPowerOf->hiddenPower) lastMoveType_ = u.hiddenPowerOf->hiddenPower->first;
    if (m.isStatus) return statusMove(s, move);
    bool asleep = mon(s).status == Status::Sleep;
    switch (m.eff) {
        case Eff::TwoTurn:
            if (continued) {
                u.charging = -1;
                u.where = Active::Ground;
                u.lockCaller = -1;
            } else if (!(move == mv::SolarBeam && weather_ == Weather::Sun)) {
                // ねごと で出た ゆびをふる・オウムがえし から出たときは、ねむっている間はためられずに失敗する
                if (asleep) return;
                u.charging = move;
                u.lockCaller = caller_;
                if (move == mv::Fly) u.where = Active::InSky;
                if (move == mv::Dig) u.where = Active::Underground;
                if (move == mv::SkullBash) changeStage(s, DEF, +1);
                return;
            }
            return attack(s, move);
        case Eff::Rampage:
            if (!continued && !asleep) {
                u.rampageLeft = pick(s, "rampage_turns", 2) + 1;
                u.lockedMove = move;
                u.lockCaller = caller_;
            }
            if (u.lockedMove >= 0 && --u.rampageLeft == 0) {
                u.lockedMove = -1;
                u.lockCaller = -1;
                // こんらんは攻撃より前。きのみ でその場では治らない。すでにこんらんしていれば決め直す
                if (side_[s].safeguard == 0) u.confusion = pick(s, "rampage_confuse", 2) + 1;
            }
            return attack(s, move);
        case Eff::Bide: return bide(s, continued);
        case Eff::Counter: case Eff::MirrorCoat: return counter(s, move);
        case Eff::BeatUp: return beatUp(s, move);
        case Eff::FutureSight: {
            Side& sd = side_[s];
            if (sd.futureUnhit) {  // 当たらなかった分の攻撃がその場で出る。新しい予定は入らない
                sd.futureUnhit = false;
                return futureHit(s);
            }
            if (sd.futureTurns > 0) return;
            sd.futureDamage = baseDamage(s, m.type, m.power, critLeft_, false);
            sd.futureTurns = 3;
            return;
        }
        default: return attack(s, move);
    }
}

// 技が外れた・効果がなかったとき
void Battle::missed(int s, int move, bool noEffect, const std::function<int()>& wouldDeal) {
    Active& u = act(s);
    switch (moves()[move].eff) {
        case Eff::JumpKick:
            if (!noEffect) {
                int before = mon(s).hp;
                hurt(s, std::max(1, wouldDeal() / 8));
                act(1 - s).damageTaken = before - mon(s).hp;  // counter.md 外れた とびげり・とびひざげり
            }
            break;
        case Eff::Explode:
            mon(s).hp = 0;
            explodedBy_ = s;
            break;
        case Eff::Rollout:
            u.lockedMove = u.lockCaller = -1;
            u.rolloutCount = 0;
            break;
        case Eff::FuryCutter: u.furyCount = 0; break;
        default: break;
    }
}

void Battle::attack(int s, int move) {
    const Move& m = moves()[move];
    int t = 1 - s;
    Active &u = act(s), &d = act(t);
    Mon &um = mon(s), &dm = mon(t);
    bool asleep = um.status == Status::Sleep;
    Type type = m.type;
    int power = m.power;

    bool judgesCrit = true;  // 06 急所の判定をしない技
    switch (m.eff) {
        case Eff::LevelDamage: case Eff::FixedDamage: case Eff::SuperFang: case Eff::Psywave:
        case Eff::Ohko: case Eff::Flail: judgesCrit = false; break;
        default: break;
    }
    // 残った急所は、急所の判定をする技か一撃必殺技が使われると消える。ほかの技は、失敗したときだけ消える
    if (judgesCrit || m.eff == Eff::Ohko) critLeft_ = false;
    if (m.eff == Eff::Snore && !asleep) {
        checkHit(s, move, false);  // 失敗しても ロックオン・こころのめ は使い切られる（06）
        critLeft_ = rollCrit(s, move);
        return;
    }
    if (m.eff == Eff::FixedDamage && case_.littleCup) {
        checkHit(s, move, false);
        critLeft_ = false;
        return;
    }
    if (m.eff == Eff::HiddenPower) {
        const PokemonSpec& of = *u.hiddenPowerOf;
        if (!of.hiddenPower) fail(of.name + " の hidden_power が必要です");
        type = of.hiddenPower->first;
        power = of.hiddenPower->second;
    }

    bool noEffect = move != mv::Struggle && immune(type, t);
    if (m.eff == Eff::Ohko && (noEffect || um.spec->level < dm.spec->level)) return;

    if (m.eff == Eff::Flail) {
        int x = um.hp * 48 / maxHp(um);
        power = x <= 1 ? 200 : x <= 4 ? 150 : x <= 9 ? 100 : x <= 16 ? 80 : x <= 32 ? 40 : x <= 48 ? 20 : 40;
    }
    if (m.eff == Eff::Return) power = um.spec->happiness * 2 / 5;
    if (m.eff == Eff::Frustration) power = (255 - um.spec->happiness) * 2 / 5;

    // 03 技ごとの倍率。before は乱数の前（順番 14）、after は後（順番 16）
    int before = 1, after = 1;
    if ((move == mv::Gust || move == mv::Twister) && d.where == Active::InSky) after = 2;
    if ((move == mv::Earthquake || move == mv::Magnitude) && d.where == Active::Underground) after = 2;
    if (move == mv::Stomp && d.minimized) after = 2;
    if (m.eff == Eff::Pursuit && turn_.choose[t].kind == Choice::Switch) after = 2;
    if (m.eff == Eff::FuryCutter) before = 1 << std::min(4, u.furyCount);
    if (m.eff == Eff::Rage) before = u.rageValue + 1;
    if (m.eff == Eff::Rollout && !asleep) before = (1 << u.rolloutCount) * (u.curled ? 2 : 1);

    auto strike = [&](int nth) {
        bool crit = judgesCrit ? rollCrit(s, move) : critLeft_;
        if (power == 0) return 0;  // おんがえし・やつあたり（03 計算式）
        int x = baseDamage(s, type, power, crit, m.eff == Eff::Explode) * nth;  // トリプルキック の倍率
        x = applyModifiers(s, move, type, x) * before;
        if (m.eff != Eff::Flail) x = applyRandom(s, "damage", x);
        return x * after;
    };

    bool hit = checkHit(s, move, !noEffect);
    if (noEffect || !hit) {
        critLeft_ = false;  // 06 急所の判定をしない技
        return missed(s, move, noEffect, [&] { return strike(1); });
    }

    if (m.eff == Eff::Magnitude) {
        int n = pick(s, "magnitude", 256);
        power = n <= 14 ? 10 : n <= 39 ? 30 : n <= 90 ? 50 : n <= 167 ? 70 : n <= 218 ? 90 : n <= 243 ? 110 : 150;
    }
    if (m.eff == Eff::Present) {
        int n = pick(s, "present", 256);
        if (n > 205) {
            critLeft_ = rollCrit(s, move);  // 判定だけをして終わる
            if (dm.hp < maxHp(dm)) heal(t, maxHp(dm) / 4);  // 最大HPを超えていても変わらない（解釈 2）
            return;
        }
        power = n <= 103 ? 40 : n <= 180 ? 80 : 120;
    }

    const bool hadSub = d.substitute > 0;
    int dealt = 0;  // 実際に減った HP
    switch (m.eff) {
        case Eff::LevelDamage: dealt = dealDamage(s, um.spec->level); break;
        case Eff::FixedDamage: dealt = dealDamage(s, m.arg); break;
        case Eff::SuperFang: dealt = dealDamage(s, std::max(1, dm.hp / 2)); break;
        case Eff::Psywave: {
            int N = um.spec->level * 3 / 2;
            dealt = dealDamage(s, N == 1 ? 1 : pick(s, "psywave", N));
            break;
        }
        case Eff::Ohko: dealt = dealDamage(s, 65535); break;
        case Eff::Multi: case Eff::Double: case Eff::TripleKick: {
            int times = 2;
            for (int i = 1; i <= times; i++) {
                dealt = dealDamage(s, strike(m.eff == Eff::TripleKick ? i : 1));
                if (dm.hp == 0) break;
                if (i > 1) continue;
                if (m.eff == Eff::TripleKick) times = pick(s, "triple_kick", 3);
                if (m.eff == Eff::Multi) {
                    int n = pick(s, "multi_hit", 8);
                    times = n <= 3 ? 2 : n <= 6 ? 3 : n == 7 ? 4 : 5;
                }
            }
            break;
        }
        default: dealt = dealDamage(s, strike(1), m.eff == Eff::FalseSwipe); break;
    }

    switch (m.eff) {
        case Eff::RapidSpin:  // field.md
            side_[s].spikes = false;
            u.leechSeed = false;
            u.trap = 0;
            break;
        case Eff::HyperBeam: u.recharge = true; break;
        case Eff::Rage: u.raging = true; break;
        case Eff::FuryCutter: u.furyCount++; break;
        case Eff::Rollout:
            if (asleep) break;
            if (u.rolloutCount == 0) u.lockCaller = caller_;
            if (++u.rolloutCount < 5) {
                u.lockedMove = move;
            } else {
                u.lockedMove = u.lockCaller = -1;
                u.rolloutCount = 0;
            }
            break;
        case Eff::Recoil:  // 相手の最後の 1 匹をひんしにしたときは受けない
            // −1 のダメージなら、最大HPを超えても 1 増える（08 HP 0 のポケモンが攻撃を受けたとき）
            if (dealt < 0) um.hp++;
            else if (aliveCount(t) > 0) hurt(s, std::max(1, dealt / 4));
            break;
        case Eff::Drain: heal(s, dealt < 0 ? maxHp(um) : std::max(m.arg, dealt / 2)); break;  // −1 のダメージなら最大まで
        case Eff::Explode:
            um.hp = 0;
            explodedBy_ = s;
            break;
        case Eff::Trap:
            if (dm.hp > 0 && d.substitute == 0 && d.trap == 0) d.trap = pick(s, "trap_turns", 4) + 2;
            break;
        default: break;
    }
    secondary(s, move, type, hadSub);
    kingsRock(s, move);
}

// common.md 追加効果。結果に影響しないときは乱数を使わない
void Battle::secondary(int s, int move, Type type, bool hadSub) {
    const Move& m = moves()[move];
    int t = 1 - s;
    if (m.sec == Sec::None) return;
    // ようかいえき・アイアンテール・いわくだき と トライアタック は、攻撃のあとに みがわり が残っているかで決まる
    bool late = m.sec == Sec::TriAttack || (m.sec == Sec::StatDown && m.secArg == DEF);
    if (late ? act(t).substitute > 0 : hadSub) return;
    auto roll = [&] { return chance(s, "secondary", m.secChance, 256); };
    if (m.sec == Sec::Thief) {  // misc.md どろぼう。相手をひんしにしても奪う
        if (mon(s).item < 0 && mon(t).item >= 0 && roll()) std::swap(mon(s).item, mon(t).item);
        return;
    }
    if (mon(t).hp == 0) return;
    Active& d = act(t);
    switch (m.sec) {
        case Sec::Poison:
            if (canInflict(t, Status::Poison, type) && roll()) inflict(t, Status::Poison, s);
            return;
        case Sec::Burn:
            if (mon(t).status == Status::Freeze) clearStatus(t);  // 05 こおり
            else if (canInflict(t, Status::Burn, type) && roll()) inflict(t, Status::Burn, s);
            return;
        case Sec::Freeze:
            if (canInflict(t, Status::Freeze, type) && roll()) inflict(t, Status::Freeze, s);
            return;
        case Sec::Paralyze:
            if (canInflict(t, Status::Paralysis, type) && roll()) inflict(t, Status::Paralysis, s);
            return;
        case Sec::TriAttack: {
            bool frozen = mon(t).status == Status::Freeze;
            if (!frozen && (!canInflict(t, Status::Paralysis, type) || !roll())) return;
            RngLine r = takeRng(s, "tri_attack", "まひ・こおり・やけど のどれか");
            Status st = r.name == "まひ" ? Status::Paralysis : r.name == "こおり" ? Status::Freeze : r.name == "やけど" ? Status::Burn : Status::None;
            if (st == Status::None) fail("tri_attack の値が正しくありません: " + r.name, r.line);
            if (frozen) {
                if (st == Status::Burn) clearStatus(t);
            } else if (canInflict(t, st, type)) {
                inflict(t, st, s);
            }
            return;
        }
        case Sec::Flinch:
            if (!side_[t].acted && mon(t).status != Status::Sleep && mon(t).status != Status::Freeze && roll()) d.flinched = true;
            return;
        case Sec::Confuse:
            if (canConfuse(t) && roll()) confuse(t, s);
            return;
        case Sec::StatDown:
            if (!d.mist && d.where == Active::Ground && canChange(t, m.secArg, -1) && roll()) changeStage(t, m.secArg, -1);
            return;
        case Sec::SelfUp:
            if (canChange(s, m.secArg, +1) && roll()) changeStage(s, m.secArg, +1);
            return;
        case Sec::SelfUpAll: {
            bool any = false;
            for (int i = ATK; i <= SPD; i++) any |= canChange(s, i, +1);
            if (any && roll())
                for (int i = ATK; i <= SPD; i++) changeStage(s, i, +1);
            return;
        }
        default: return;
    }
}

// items.md おうじゃのしるし。攻撃が当たったあとに呼ぶ
void Battle::kingsRock(int s, int move) {
    const Move& m = moves()[move];
    int t = 1 - s;
    // 持ち物は、行動を始めたときのもの（どろぼう で奪っても、その行動では効かない）
    if (actionItem_[s] != it::KingsRock || mon(t).hp == 0 || act(t).substitute > 0) return;
    if (m.sec != Sec::None && move != mv::Snore && move != mv::Thief && move != mv::Twineedle) return;
    if (move == mv::Gust || move == mv::Earthquake || move == mv::HyperBeam || move == mv::DreamEater || m.eff == Eff::Ohko || m.eff == Eff::Trap) return;
    if (!chance(s, "kings_rock", 30, 256)) return;
    act(t).flinched = true;
    if (side_[t].acted) act(t).recharge = false;  // recharge.md 例外的な場面
}

// multi_hit.md ふくろだたき
void Battle::beatUp(int s, int move) {
    int t = 1 - s, n = int(side_[s].party.size());
    critLeft_ = false;
    if (!checkHit(s, move)) return;
    int item = mon(s).item;
    for (int k = 0; k < n; k++) {
        int i = k == 0 ? 0 : n - k;  // 1 番目 → 最後 → … → 2 番目
        Mon& p = side_[s].party[i];
        if (p.hp == 0 || p.status != Status::None) {
            if (k == n - 1) {  // 最後の分は、攻撃しなくても急所の判定だけをする
                critLeft_ = rollCrit(s, move);
                act(t).damageTaken = 0;  // counter.md 返せる技・返せない技
            }
            continue;
        }
        bool crit = rollCrit(s, move);
        // こうげき は、へんしん していても変身する前の値
        int x = (p.spec->level * 2 / 5 + 2) * moves()[move].power * p.spec->stats[ATK] / act(t).raw[DEF] / 50;
        if (item >= 0 && items()[item].boost == Type::Dark) x = x * 11 / 10;
        if (crit) x *= 2;
        dealDamage(s, applyRandom(s, "damage", capDamage(x)));
        if (mon(t).hp == 0) return;
    }
    if (n > 1) kingsRock(s, move);
}

// counter.md カウンター・ミラーコート
void Battle::counter(int s, int move) {
    int t = 1 - s;
    bool isCounter = move == mv::Counter;
    int used = act(t).usedMove, taken = act(s).damageTaken;
    // めざめるパワー は表のとおりノーマル、ハサミギロチン・がまん は威力のない技として扱う
    bool ok = side_[t].acted && used >= 0 && !moves()[used].isStatus && used != move && used != mv::Guillotine &&
              used != mv::Bide && isPhysical(moves()[used].type) == isCounter && taken != 0 && !immune(moves()[move].type, t);
    if (!ok) {
        critLeft_ = false;  // 06 急所の判定をしない技
        return;
    }
    dealDamage(s, taken * 2);  // −1 を返すと、相手の HP が 2 増える（08 HP 0 のポケモンが攻撃を受けたとき）
    kingsRock(s, move);
}

// counter.md がまん
void Battle::bide(int s, bool continued) {
    Active& u = act(s);
    if (!continued) {
        u.bideTotal = pick(s, "bide_turns", 2) + 2;
        u.bideTurn = 1;
        u.bideStored = 0;
        u.lockCaller = caller_;
        return;
    }
    if (++u.bideTurn < u.bideTotal) return;
    int x = u.bideStored * 2;
    u.bideTotal = u.bideTurn = u.bideStored = 0;
    u.lockCaller = -1;
    bool works = x > 0 && !immune(Type::Normal, 1 - s);
    if (!checkHit(s, mv::Bide, works) || !works) return;
    dealDamage(s, x);
    kingsRock(s, mv::Bide);
}

// delayed.md みらいよち の攻撃が当たるとき
void Battle::futureHit(int s) {
    lastMoveType_ = Type::Psychic;  // 外れても変わる（07 自分を攻撃する）
    if (checkHit(s, mv::FutureSight, true, "future_accuracy")) {
        dealDamage(s, applyRandom(s, "future_damage", side_[s].futureDamage));
    } else {
        critLeft_ = false;  // 06 急所の判定をしない技
    }
}

// ---- 変化技 ----

void Battle::statusMove(int s, int move) {
    const Move& m = moves()[move];
    int t = 1 - s;
    Active &u = act(s), &d = act(t);
    Mon &um = mon(s), &dm = mon(t);
    Side &us = side_[s], &ds = side_[t];
    const bool sub = d.substitute > 0, hidden = d.where != Active::Ground;
    // 命中判定をしてから、成功する条件 ok を確かめる
    auto hits = [&](bool ok) { return checkHit(s, move, ok) && ok; };

    switch (m.eff) {
        // stat_stage.md・accuracy.md
        case Eff::StatUp: changeStage(s, m.arg, m.arg2); return;
        case Eff::StatDown:
            if (hits(!sub && !d.mist && !hidden && canChange(t, m.arg, -m.arg2))) changeStage(t, m.arg, -m.arg2);
            return;
        case Eff::DefenseCurl:
            changeStage(s, DEF, +1);
            u.curled = true;
            return;
        case Eff::Minimize:
            if (changeStage(s, EVA, +1)) u.minimized = true;
            return;
        case Eff::Haze:
            for (int i = 0; i < 2; i++) {
                std::fill(std::begin(act(i).stage), std::end(act(i).stage), 0);
                recompute(i);
            }
            return;
        case Eff::PsychUp:
            if (std::all_of(std::begin(d.stage), std::end(d.stage), [](int x) { return x == 0; })) return;
            std::copy(std::begin(d.stage), std::end(d.stage), std::begin(u.stage));
            recompute(s);
            return;
        case Eff::BellyDrum:
            if (um.hp <= maxHp(um) / 2 || !canChange(s, ATK, +1)) return;
            hurt(s, maxHp(um) / 2);
            changeStage(s, ATK, 6 - u.stage[ATK]);
            return;

        // status_move.md
        case Eff::Sleep:
            if (hits(!sub && canInflict(t, Status::Sleep, m.type))) inflict(t, Status::Sleep, s);
            return;
        case Eff::Poison: case Eff::Toxic:
            if (!hits(!sub && !immune(m.type, t) && canInflict(t, Status::Poison, m.type))) return;
            inflict(t, Status::Poison, s);
            if (m.eff == Eff::Toxic && dm.status == Status::Poison) {
                d.toxic = true;
                d.toxicCount = 0;
            }
            return;
        case Eff::Paralyze: {
            // タイプ相性があるのは でんじは・へびにらみ。しびれごな（くさ）は無効の相手がいない
            if (hits(!sub && !immune(m.type, t) && canInflict(t, Status::Paralysis, m.type))) inflict(t, Status::Paralysis, s, true);
            return;
        }

        // confuse.md
        case Eff::Confuse:
            if (hits(canConfuse(t))) confuse(t, s);
            return;
        case Eff::Swagger:
            if (!hits(canChange(t, ATK, +2))) {
                critLeft_ = false;  // 06 急所の判定をしない技
                return;
            }
            changeStage(t, ATK, +2);
            if (canConfuse(t)) confuse(t, s);
            return;
        case Eff::Attract: {
            char a = um.spec->sex, b = dm.spec->sex;
            if (hits(!d.attracted && !hidden && a != 'n' && b != 'n' && a != b)) d.attracted = true;
            return;
        }

        // protect.md
        case Eff::Protect: case Eff::Endure: {
            static const int rate[8] = {255, 127, 63, 31, 15, 7, 3, 1};
            int k = u.protectCount < 8 ? rate[u.protectCount] : 0;
            bool ok = !ds.acted && u.substitute == 0 && k > 0 && (k == 255 || chance(s, "protect", k, 255));
            u.protectCount = ok ? u.protectCount + 1 : 0;
            if (ok) (m.eff == Eff::Protect ? u.protecting : u.enduring) = true;
            return;
        }

        // heal.md
        case Eff::HealHalf: if (um.hp < maxHp(um)) heal(s, maxHp(um) / 2); return;
        case Eff::HealWeather:
            heal(s, weather_ == Weather::None ? maxHp(um) / 2 : weather_ == Weather::Sun ? maxHp(um) : maxHp(um) / 4);
            return;
        case Eff::Rest:
        {
            if (um.hp >= maxHp(um)) return;
            bool nightmare = u.nightmare;
            clearStatus(s);
            u.nightmare = nightmare;  // ねごと で出たときは、ねむりが続いているので消えない
            recompute(s);             // やけど・まひ の低下と、へんしん で写した低下が消える
            u.toxic = false;
            u.toxicCount = 0;
            um.hp = maxHp(um);
            um.status = Status::Sleep;
            um.sleepLeft = 3;
            return;
        }
        case Eff::HealBell:  // もうどくの効果は残り、カウントだけ 0 に戻る
            for (auto& p : us.party) {
                p.status = Status::None;
                p.sleepLeft = 0;
            }
            u.nightmare = false;
            u.toxicCount = 0;
            recompute(s);
            return;

        // field.md・weather.md
        case Eff::Reflect: if (!us.reflect) us.reflect = 5; return;
        case Eff::LightScreen: if (!us.lightScreen) us.lightScreen = 5; return;
        case Eff::Safeguard: if (!us.safeguard) us.safeguard = 5; return;
        case Eff::Mist: u.mist = true; return;
        case Eff::Spikes: ds.spikes = true; return;
        case Eff::Weather:
            if (Weather(m.arg) == Weather::Sand && weather_ == Weather::Sand) return;
            weather_ = Weather(m.arg);
            weatherLeft_ = 5;
            return;

        // switching.md
        case Eff::ForceSwitch: {
            auto bench = benchAlive(t);
            if (!hits(ds.acted && !bench.empty())) return;
            RngLine r = takeRng(s, "force_switch", "手持ちの番号");
            for (int i : bench)
                if (r.name == std::to_string(i + 1)) {
                    u.lastMove = -1;  // アンコール も失敗するようになる（switching.md）
                    if (u.encoreMove >= 0) u.encoreEmpty = true;  // 次のターンから技が出ない（block.md アンコール）
                    return sendOut(t, i, false, true);
                }
            fail("force_switch で出せないポケモンです: " + r.name, r.line);
        }
        case Eff::MeanLook:
            if (!hidden) u.meanLooking = true;
            return;
        case Eff::BatonPass: {
            if (aliveCount(s) < 2) return;  // HP 0 で残っている自分は数えない（08 まきびし）
            Replace r = nextReplace(s == 0, s == 1);
            sendOut(s, takeReplace(s, r), true, true);
            return;
        }

        // block.md
        case Eff::Disable: {
            int x = d.lastSeen, sl = x < 0 ? -1 : findSlot(t, x);
            if (!hits(sl >= 0 && ppOf(t, d.slots[sl]) > 0 && d.disabledMove < 0)) return;
            d.disabledMove = x;
            d.disableLeft = pick(s, "disable_turns", 7) + 1;  // 使えない行動の回数。その次の行動で解ける
            return;
        }
        case Eff::Encore: {
            int x = d.lastMove, sl = x < 0 || x == mv::Encore ? -1 : findSlot(t, x);
            if (!hits(sl >= 0 && ppOf(t, d.slots[sl]) > 0 && d.encoreMove < 0)) return;
            d.encoreMove = x;
            d.encoreLeft = pick(s, "encore_turns", 4) + 2;
            return;
        }
        case Eff::Spite: {
            int x = d.lastSeen, sl = x < 0 ? -1 : findSlot(t, x);
            if (!hits(sl >= 0 && ppOf(t, d.slots[sl]) > 0)) return;
            Slot& target = d.slots[sl];
            int& pp = ppOf(t, target);
            int amount = pick(s, "spite", 4) + 1, cut = std::min(pp, amount);
            target.spiteShort = pp < amount;
            pp -= cut;
            if (target.mimicOwn >= 0) {  // 元の ものまね の PP も、実際に減った分だけ減る
                int& own = dm.pp[target.mimicOwn];
                own = own >= cut ? own - cut : 64 - (cut - own);
            }
            return;
        }

        // borrow.md
        case Eff::MirrorMove: {
            int x = d.lastSeen;
            if (x >= 0 && findSlot(s, x) < 0) callMove(s, move, x);
            return;
        }
        case Eff::Metronome: {
            RngLine r = takeRng(s, "metronome", "技の名前");
            static const char* const no[] = {"ゆびをふる", "わるあがき", "スケッチ", "ものまね", "カウンター", "ミラーコート",
                                             "まもる", "みきり", "こらえる", "みちづれ", "ねごと", "どろぼう"};
            int x = findMove(r.name);
            if (x < 0 || findSlot(s, x) >= 0 || std::find(std::begin(no), std::end(no), r.name) != std::end(no))
                fail("ゆびをふる では出ない技です: " + r.name, r.line);
            callMove(s, move, x);
            return;
        }
        case Eff::SleepTalk: {
            if (um.status != Status::Sleep) return;
            std::vector<int> can;
            for (auto& sl : u.slots) {
                Eff e = moves()[sl.move].eff;
                if (sl.move != mv::SleepTalk && sl.move != u.disabledMove && e != Eff::TwoTurn && e != Eff::Bide) can.push_back(sl.move);
            }
            if (can.empty()) return;
            RngLine r = takeRng(s, "sleep_talk", "技の名前");
            int x = findMove(r.name);
            if (!std::count(can.begin(), can.end(), x)) fail("ねごと では出ない技です: " + r.name, r.line);
            callMove(s, move, x);
            return;
        }
        case Eff::Mimic: {
            int x = d.lastSeen, own = findSlot(s, mv::Mimic);
            if (hits(x >= 0 && x != mv::Struggle && own >= 0 && findSlot(s, x) < 0 && !hidden)) u.slots[own] = {x, -1, 5, u.slots[own].own};
            return;
        }
        case Eff::Nothing: return;

        case Eff::Substitute: {
            int cost = maxHp(um) / 4;
            if (u.substitute > 0 || um.hp <= cost) return;
            hurt(s, cost);
            u.substitute = cost;
            u.trap = 0;
            return;
        }

        // transform.md
        case Eff::Transform:
            if (d.transformed || hidden) return;
            u.transformed = true;
            u.species = d.species;
            u.types = d.types;
            std::copy(std::begin(d.raw), std::end(d.raw), std::begin(u.raw));
            std::copy(std::begin(d.cur), std::end(d.cur), std::begin(u.cur));  // ランクと やけど・まひ を反映したあとの値
            std::copy(std::begin(d.stage), std::end(d.stage), std::begin(u.stage));
            u.hiddenPowerOf = d.hiddenPowerOf;
            u.minimized = d.minimized;
            u.slots.clear();
            for (auto& sl : d.slots) u.slots.push_back({sl.move, -1, sl.move == mv::Sketch ? 1 : 5});
            u.disabledMove = -1;
            u.disableLeft = 0;
            return;
        case Eff::Conversion: {
            auto ok = [&](int i) {
                Type x = moves()[u.slots[i].move].type;  // めざめるパワー はノーマルとして扱う
                return x != Type::Unknown && !hasType(s, x);
            };
            bool any = false;
            for (size_t i = 0; i < u.slots.size(); i++) any |= ok(int(i));
            if (!any) return;
            RngLine r = takeRng(s, "conversion", "技の番号");
            for (size_t i = 0; i < u.slots.size(); i++)
                if (r.name == std::to_string(i + 1) && ok(int(i))) {
                    u.types = {moves()[u.slots[i].move].type};
                    return;
                }
            fail("conversion で選ばれない技です: " + r.name, r.line);
        }
        case Eff::Conversion2: {
            int x = d.lastSeen;
            if (!hits(x >= 0 && moves()[x].type != Type::Unknown)) return;
            RngLine r = takeRng(s, "conversion2", "タイプ");
            int id = findType(r.name);
            if (id < 0 || effectiveness(moves()[x].type, Type(id), t) >= 10)
                fail("conversion2 で選ばれないタイプです: " + r.name, r.line);
            u.types = {Type(id)};
            return;
        }

        // delayed.md・07
        // 使う側が HP 0 で場に残っているとき（08 まきびし）は、自分を数えない
        case Eff::DestinyBond: if (aliveCount(s) >= 2) u.destinyBond = true; return;
        case Eff::PerishSong:
            if (aliveCount(s) < 2) return;
            for (int i = 0; i < 2; i++)
                if (act(i).perish == 0) act(i).perish = 4;
            return;
        case Eff::LeechSeed:
            if (hits(!sub && !d.leechSeed && !hasType(t, Type::Grass))) d.leechSeed = true;
            return;
        case Eff::Curse:
            if (hasType(s, Type::Ghost)) {
                if (d.cursed || hidden || sub) return;
                hurt(s, maxHp(um) / 2);
                d.cursed = true;
            } else if (canChange(s, ATK, +1) || canChange(s, DEF, +1)) {
                changeStage(s, SPE, -1);
                changeStage(s, ATK, +1);
                changeStage(s, DEF, +1);
            }
            return;
        case Eff::Nightmare:
            if (dm.status == Status::Sleep && !d.nightmare && !hidden && !sub) d.nightmare = true;
            return;

        // accuracy.md・misc.md
        case Eff::LockOn: if (hits(!sub)) d.lockedOn = true; return;
        case Eff::Foresight: if (hits(!hidden && !d.foresight)) d.foresight = true; return;
        case Eff::PainSplit:
            if (hits(!sub)) {
                int avg = (um.hp + dm.hp) / 2;
                um.hp = std::min(avg, maxHp(um));
                dm.hp = std::min(avg, maxHp(dm));
            }
            return;
        case Eff::FocusEnergy: u.focusEnergy = true; return;
        default: fail(std::string("内部エラー: 効果が未実装の技です: ") + m.name);
    }
}
