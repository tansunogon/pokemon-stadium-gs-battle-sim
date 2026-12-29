// ダメージ計算（03）、タイプ相性（04）、命中判定と急所（06）
#include <algorithm>

#include "battle.hpp"

int Battle::effectiveness(Type attack, Type defend, int target) {
    // 04 みやぶる とゴーストタイプ
    if (defend == Type::Ghost && (attack == Type::Normal || attack == Type::Fighting) && act(target).foresight) return 10;
    return typeChart(attack, defend);
}
bool Battle::immune(Type attack, int target) {
    for (Type t : act(target).types)
        if (effectiveness(attack, t, target) == 0) return true;
    return false;
}

// 06 急所ランク
bool Battle::rollCrit(int s, int move) {
    static const char* const highCrit[] = {"からてチョップ", "かまいたち", "はっぱカッター", "クラブハンマー", "きりさく", "エアロブラスト", "クロスチョップ"};
    Active& a = act(s);
    int item = mon(s).item, rank = 0;
    if (a.species == "カモネギ") {
        rank = item == it::Stick ? 2 : 0;
    } else if (a.species == "ラッキー") {
        rank = item == it::LuckyPunch ? 2 : 0;
    } else {
        if (a.focusEnergy) rank += 1;
        if (std::any_of(std::begin(highCrit), std::end(highCrit), [&](auto* n) { return std::string(n) == moves()[move].name; })) rank += 2;
        if (item == it::ScopeLens) rank += 1;
    }
    static const int rate[5] = {17, 32, 64, 85, 128};
    return chance(s, "crit", rate[rank], 256);
}

// 03 上限
int Battle::capDamage(int d) { return d >= 999 ? 998 : d + 2; }

// 03 計算の流れの順番 1〜10。s は攻撃する側
int Battle::baseDamage(int s, Type type, int power, bool crit, bool explode, bool selfHit) {
    int t = selfHit ? s : 1 - s;
    Active &u = act(s), &d = act(t);
    bool phys = selfHit || isPhysical(type);
    int as = phys ? ATK : SPA, ds = phys ? DEF : SPD;
    // 1. 使う能力値（06 急所とランク変化）
    bool ranks = !crit || u.stage[as] > d.stage[ds];
    int A = ranks ? u.cur[as] : u.raw[as], D = ranks ? d.cur[ds] : d.raw[ds];
    // 2. リフレクター・ひかりのかべ。こんらんの自分への攻撃では相手の側の リフレクター が効く（07）
    const Side& wall = side_[1 - s];
    if (ranks && (phys ? wall.reflect : wall.lightScreen) > 0) D *= 2;
    // 3. ふといホネ・でんきだま
    int item = mon(s).item;
    if (phys && !selfHit && item == it::ThickClub && (u.species == "カラカラ" || u.species == "ガラガラ")) A *= 2;
    if (!phys && item == it::LightBall && u.species == "ピカチュウ") A *= 2;
    // 4. 能力値が 256 以上のとき
    if (A >= 256 || D >= 256) {
        A = std::max(1, A / 4);
        D = std::max(1, D / 4);
    }
    // 5. メタルパウダー
    if (!selfHit && mon(t).item == it::MetalPowder && d.species == "メタモン") {
        D = D * 3 / 2;
        if (D >= 256) {
            A /= 2;
            D /= 2;
        }
    }
    // 6. じばく・だいばくはつ
    if (explode) D = std::max(1, D / 2);
    // 7. 計算式
    int x = (mon(s).spec->level * 2 / 5 + 2) * power * A / D / 50;
    // 8. タイプの技を強くする持ち物
    if (item >= 0 && type != Type::Unknown && items()[item].boost == type) x = x * 11 / 10;
    // 9. 急所
    if (crit) x *= 2;
    // 10. 上限
    return capDamage(x);
}

// 順番 11〜13
int Battle::applyModifiers(int s, int move, Type type, int d) {
    if (move == mv::Struggle) return d;
    int t = 1 - s;
    if (hasType(s, type)) d += d / 2;
    int w = 2;  // 2 分の w 倍
    if (weather_ == Weather::Rain) w = type == Type::Water ? 3 : type == Type::Fire ? 1 : 2;
    if (weather_ == Weather::Sun) w = type == Type::Fire ? 3 : type == Type::Water ? 1 : 2;
    if (weather_ == Weather::Rain && move == mv::SolarBeam) w = 1;
    if (w != 2) d = std::max(1, d * w / 2);
    auto ts = act(t).types;
    if (ts.size() == 2) {
        int a = effectiveness(type, ts[0], t), b = effectiveness(type, ts[1], t);
        // 0.5 倍と 2 倍が重なるときは、表にある組み合わせだけ 0.5 倍が先
        if (a == 5 && b == 20 && !halfFirst(type, ts[0], ts[1])) std::swap(ts[0], ts[1]);
        else if (a == 20 && b == 5 && halfFirst(type, ts[1], ts[0])) std::swap(ts[0], ts[1]);
    }
    for (Type x : ts) d = d * effectiveness(type, x, t) / 10;
    return d;
}

// 順番 15
int Battle::applyRandom(int s, const std::string& kind, int d) {
    if (d <= 1) return d;
    return std::max(1, d * (216 + pick(s, kind, 39)) / 255);
}

// 07 自分を攻撃する
int Battle::selfHitDamage(int s) { return baseDamage(s, lastMoveType_, 40, false, false, true); }

// 相手の HP（または みがわり）を減らし、実際に減った HP を返す。spare は みねうち
int Battle::dealDamage(int s, int d, bool spare) {
    int t = 1 - s;
    Active& a = act(t);
    Mon& m = mon(t);
    if (a.raging) a.rageValue++;  // consecutive.md いかり: みがわり に当たっても増える
    if (d >= m.hp) {  // みがわり があっても、本体の残り HP と比べる（common.md）
        int holder = 1 - lastActor_;  // ふつうは t。みらいよち では変わる（delayed.md）
        // HP 0 のまま場に残っているポケモン（08 まきびし）は、耐えても 0 のまま（解釈 2）
        int endure = std::max(0, m.hp - 1);
        if (spare || a.enduring) d = endure;
        else if (actionItem_[holder] == it::FocusBand && chance(holder, "focus_band", 30, 256)) d = endure;
    }
    if (a.substitute > 0) {       // common.md みがわりへの攻撃
        a.substitute = std::max(0, a.substitute - d);
        a.damageTaken = 0;
        return 0;
    }
    d = std::min(d, m.hp);
    m.hp -= d;
    a.damageTaken = d;
    if (a.bideTotal > 0) a.bideStored += d;
    if (m.hp == 0 && a.destinyBond) destinyTriggered_ = true;
    return d;
}

// 06 命中判定の順番。matters が false なら、当たっても外れても結果が変わらないので乱数を使わない
bool Battle::checkHit(int s, int move, bool matters, const std::string& kind) {
    int t = 1 - s;
    Active &u = act(s), &d = act(t);
    const Move& m = moves()[move];
    // 1〜3
    if (move == mv::DreamEater && mon(t).status != Status::Sleep) return false;
    if (d.protecting) return false;
    if (m.eff == Eff::Drain && d.substitute > 0) return false;
    // 4. ロックオン・こころのめ
    bool quake = move == mv::Earthquake || move == mv::Fissure || move == mv::Magnitude;
    if (d.lockedOn) {
        d.lockedOn = false;
        if (!(d.where == Active::InSky && quake)) return true;
    }
    // 5. そらをとぶ・あなをほる
    if (d.where == Active::InSky && move != mv::Gust && move != mv::Whirlwind && move != mv::Thunder && move != mv::Twister) return false;
    if (d.where == Active::Underground && !quake) return false;
    // 6〜7
    if (move == mv::Thunder && weather_ == Weather::Rain) return true;
    if (move == mv::Swift || move == mv::FeintAttack || move == mv::VitalThrow) return true;
    // 8. 命中率の計算
    int v = m.accuracy * 255 / 100;
    if (move == mv::Thunder && weather_ == Weather::Sun) v = 128;
    if (m.eff == Eff::Ohko) v = std::min(255, v + 2 * (mon(s).spec->level - mon(t).spec->level));
    static const int pct[13] = {33, 36, 43, 50, 60, 75, 100, 133, 166, 200, 233, 266, 300};
    if (!d.foresight) {
        v = std::max(1, v * pct[u.stage[ACC] + 6] / 100);
        v = std::min(255, std::max(1, v * pct[-d.stage[EVA] + 6] / 100));
    }
    // ふつうは t の持ち物。みらいよち では変わる（delayed.md）
    if (actionItem_[1 - lastActor_] == it::BrightPowder) v = std::max(0, v - 20);
    if (v >= 255) return true;
    if (v <= 0) return false;
    if (!matters) return true;
    return chance(s, kind, v, 256);
}
