#include "battle/cr3voice.hpp"
#include <algorithm>
#include <cstdio>

namespace cr3 {

void Cr3BattleVoices::clear(uint32_t seed) {
    units_.clear();
    disabled_ = 0;
    rng_.seed(seed);
}

void Cr3BattleVoices::add(int unit, const Cr3BattleTables& tables, bool player, int id, int coupling) {
    Unit u;
    const MbeFile& file = player ? tables.charVoice : tables.monVoice;
    const MbeFile::Table* t = file.table(player ? "CharVoice" : "MonsterVoice");
    for (size_t r = 0; t && r < t->rows.size(); ++r) { // (who, the category, then each variant's count, story flags, names a line each)
        MbeFile::Row row;
        if (!file.row(*t, r, player ? "iiippippipp" : "iiipp", row) || row.i(0) != id) continue;
        for (size_t v = 0; v < (player ? 3u : 1u); ++v) {
            const size_t col = 2 + v * 3;
            const std::string names = row.s(col + 2);
            Line l;
            size_t at = 0;
            for (int k = 0; k < row.i(col) && at <= names.size(); ++k) {
                const size_t end = std::min(names.find('\n', at), names.size());
                const std::string name = names.substr(at, end - at);
                at = end + 1;
                const int flag = row.element(col + 1, size_t(k));
                if (!name.empty() && (flag == -1 || (hooks.flag && hooks.flag(flag)))) l.names.push_back(name);
            }
            l.played = l.names.empty();
            u.lines[v][row.i(1)] = std::move(l);
        }
    }
    int number[2] = {-1, -1};
    tables.voiceNumbers(coupling, number);
    for (int k = 0; k < 2; ++k) // (the battle's own line and its victory's: "j001_{command}" -> "j001_506"; none: no line)
        for (auto& lines : u.lines) {
            const auto it = lines.find(k == 0 ? BattleLine : Victory);
            if (it == lines.end()) continue;
            const std::string hole = k == 0 ? "{command}" : "{victory}";
            if (number[k] == -1) {
                it->second = Line();
                continue;
            }
            char digits[16];
            std::snprintf(digits, sizeof digits, "%03d", number[k]);
            for (std::string& n : it->second.names)
                if (const size_t at = n.find(hole); at != std::string::npos) n.replace(at, hole.size(), digits);
        }
    units_[unit] = std::move(u);
}

void Cr3BattleVoices::setVariant(int unit, int variant) {
    if (const auto it = units_.find(unit); it != units_.end()) it->second.variant = std::clamp(variant, 0, 2);
}

Cr3BattleVoices::Line* Cr3BattleVoices::line(Unit& u, int category) {
    auto& lines = u.lines[size_t(u.variant)];
    const auto it = lines.find(category);
    return it == lines.end() ? nullptr : &it->second;
}

bool Cr3BattleVoices::speaking(const Unit& u) const {
    if (hooks.playing)
        for (const auto& lines : u.lines)
            for (const auto& [category, l] : lines)
                if (!l.last.empty() && hooks.playing(l.last)) return true;
    return false;
}

bool Cr3BattleVoices::speaking() const {
    return std::any_of(units_.begin(), units_.end(), [&](const auto& u) { return speaking(u.second); });
}

bool Cr3BattleVoices::requested(int category) { // (WasRequested: any unit's, spoken and not stopped since)
    for (auto& [id, u] : units_)
        if (const Line* l = line(u, category); l && !l->last.empty()) return true;
    return false;
}

void Cr3BattleVoices::stop(int unit) {
    const auto it = units_.find(unit);
    if (it == units_.end()) return;
    for (auto& lines : it->second.lines)
        for (auto& [category, l] : lines) {
            if (!l.last.empty() && hooks.stop) hooks.stop(l.last);
            l.last.clear();
        }
}

void Cr3BattleVoices::stopAll() {
    for (const auto& u : units_) stop(u.first);
}

bool Cr3BattleVoices::play(int unit, int category) {
    const auto it = units_.find(unit);
    if (it == units_.end() || category <= 0 || category == disabled_ || speaking(it->second)) return false;
    Line* l = line(it->second, category);
    if (!l || l->names.empty()) return false;
    std::vector<std::string> from; // (BtlVoice::Play 0x9abcb4: all but the last one spoken, where there are others)
    for (const std::string& n : l->names)
        if (l->names.size() == 1 || n != l->last) from.push_back(n);
    if (from.empty()) return false;
    l->last = from[std::uniform_int_distribution<size_t>(0, from.size() - 1)(rng_)];
    l->played = true;
    if (hooks.play) hooks.play(l->last);
    return true;
}

bool Cr3BattleVoices::say(int unit, int category) {
    const auto it = units_.find(unit);
    if (it == units_.end()) return false;
    const auto in = [&](std::initializer_list<int> list) { return std::find(list.begin(), list.end(), category) != list.end(); };
    if (in({Killed, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x33, 0x36, 0x37, 0x38, Victory})) stop(unit); // (these cut the unit's own short)
    else if (in({0x31, 0x32, 0x34}) && requested(category)) return false;
    int spoken = category;
    if (category >= 0x1d && category <= 0x2b) // (the first such command of a battle with a line of its own: that line)
        if (const Line* own = line(it->second, BattleLine); own && !own->played) spoken = BattleLine;
    const bool said = play(unit, spoken);
    if (category >= 0x18 && category <= 0x1c) disabled_ = category; // (said by one unit a direction)
    return said;
}

void Cr3BattleVoices::hurt(int unit, const Damage& d) {
    if (d.category == -1) return;
    if (d.category != 0) return void(say(unit, d.category));
    if (d.self || !d.landed) return;
    if (d.revives) {
        if (!requested(Revived)) play(unit, Revived);
    } else if (d.hp > 0) play(unit, d.hpAfter >= d.maxHp ? HealedFull : Healed);
    else if (d.mp > 0) play(unit, d.mpAfter >= d.maxMp ? HealedFull : Healed);
    else if (d.finishing) stop(unit), play(unit, Killed);
    else if (d.hp < 0) play(unit, float(d.hpAfter) <= 0.25f * float(d.maxHp) ? HurtLow : Hurt);
    else if (d.mp < 0) play(unit, Hurt);
}

} // namespace cr3
