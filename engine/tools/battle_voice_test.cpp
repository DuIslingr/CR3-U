// The fighters' voices (Cr3BattleVoices) over a generated CharVoice / Coupling; no game data is needed.
#include "assets/mvgl.hpp"
#include "battle/cr3voice.hpp"
#include <cstring>
#include <iostream>
#include <set>
#include <stdexcept>

using Bytes = std::vector<uint8_t>;
using V = cr3::Cr3BattleVoices;
void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
void put(Bytes& b, size_t at, uint32_t n) { std::memcpy(b.data() + at, &n, 4); }
void append(Bytes& b, uint32_t n) { b.resize(b.size() + 4); put(b, b.size() - 4, n); }

// one table of rows `size` long (the wide layout): their ints by offset, their pointed-at bytes by offset
struct Row { std::map<size_t, uint32_t> ints; std::map<size_t, std::string> chunks; };
Bytes table(const std::string& name, size_t size, const std::vector<Row>& rows) {
    Bytes out{'E', 'X', 'P', 'A'};
    append(out, 1);
    const size_t len = (name.size() + 4) / 4 * 4;
    append(out, uint32_t(len));
    out.insert(out.end(), name.begin(), name.end()), out.resize(12 + len);
    append(out, uint32_t(size)), append(out, uint32_t(rows.size()));
    out.resize((out.size() + 7) / 8 * 8);
    std::vector<std::pair<size_t, std::string>> chunks;
    for (const Row& r : rows) {
        const size_t base = out.size();
        out.resize(base + size);
        for (const auto& [at, v] : r.ints) put(out, base + at, v);
        for (const auto& [at, v] : r.chunks) chunks.emplace_back(base + at, v);
    }
    out.insert(out.end(), {'C', 'H', 'N', 'K'}), append(out, uint32_t(chunks.size()));
    for (const auto& [at, v] : chunks) append(out, uint32_t(at)), append(out, uint32_t(v.size())), out.insert(out.end(), v.begin(), v.end());
    return out;
}
Row lines(int who, int category, const std::string& names, const std::vector<int32_t>& flags, const std::string& fruit = "") {
    Row r;
    r.ints = {{0, uint32_t(who)}, {4, uint32_t(category)}, {8, uint32_t(flags.size())}, {0x20, fruit.empty() ? 0u : 1u}};
    r.chunks[0x10] = std::string(reinterpret_cast<const char*>(flags.data()), flags.size() * 4), r.chunks[0x18] = names + '\0';
    if (!fruit.empty()) r.chunks[0x28] = std::string(4, '\xff'), r.chunks[0x30] = fruit + '\0';
    return r;
}

int main() {
    try {
        cr3::gWideAnimations = true;
        cr3::Cr3BattleTables t;
        check(t.charVoice.parse(table("CharVoice", 0x50, {
                  lines(1, V::Hurt, "a1\na2\na3", {-1, -1, -1}, "fruit"), lines(1, V::HurtLow, "low", {-1}), lines(1, V::Killed, "dead", {-1}),
                  lines(1, V::Healed, "heal", {-1}), lines(1, V::HealedFull, "full", {-1}), lines(1, V::Revived, "back", {-1}),
                  lines(1, V::Hit, "hit\nlater", {-1, 5}), lines(1, 0x18, "guard", {-1}), lines(1, 0x1d, "fire", {-1}),
                  lines(1, V::BattleLine, "j001_{command}", {-1}), lines(1, V::Victory, "j001_{victory}", {-1}), lines(2, 0x18, "guard2", {-1})})),
              "CharVoice");
        check(t.coupling.parse(table("Coupling", 88, {{{{0, 7}, {0x4c, 56}, {0x50, 614}}, {}}, {{{0, 8}, {0x4c, uint32_t(-1)}, {0x50, uint32_t(-1)}}, {}}})), "Coupling");
        std::vector<std::string> said;
        std::set<std::string> on;
        bool flag5 = false;
        V v;
        v.hooks = {[&](const std::string& n) { said.push_back(n), on.insert(n); }, [&](const std::string& n) { on.erase(n); },
                   [&](const std::string& n) { return on.count(n) != 0; }, [&](int f) { return f == 5 && flag5; }};
        const auto start = [&](int coupling) { v.clear(1), v.add(0, t, true, 1, coupling), v.add(1, t, true, 2, coupling), said.clear(), on.clear(); };
        const auto last = [&] { return said.empty() ? std::string() : said.back(); };

        start(8);
        check(v.say(0, V::Hurt) && v.speaking() && !v.say(0, V::Hit), "a unit never speaks over itself");
        for (int k = 0; k < 50; ++k) {
            const std::string was = last();
            on.clear();
            check(v.say(0, V::Hurt) && last() != was, "never the same line twice running");
        }
        for (int k = 0; k < 30; ++k) on.clear(), v.say(0, V::Hit), check(last() == "hit", "a line whose story flag is off stays out");
        flag5 = true, start(8);
        std::set<std::string> both;
        for (int k = 0; k < 4; ++k) on.clear(), v.say(0, V::Hit), both.insert(last());
        check(both.size() == 2, "a line whose story flag is on comes in");

        start(8), v.setVariant(0, 1);
        check(v.say(0, V::Hurt) && last() == "fruit", "a transformation's own lines");
        check(!v.say(0, V::Hit) && !v.say(5, V::Hit) && !v.say(0, 0), "nothing to say");

        start(7);
        check(v.say(0, 0x1d) && last() == "j001_056", "the first command of a battle with its own line");
        on.clear();
        check(v.say(0, 0x1d) && last() == "fire", "then the command's");
        check(v.say(0, V::Victory) && last() == "j001_614" && !on.count("fire"), "the battle's victory line, the unit's others cut");
        start(8);
        check(v.say(0, 0x1d) && last() == "fire" && !v.say(0, V::Victory), "a battle without its own lines");

        start(8);
        check(v.say(0, 0x18) && !v.say(1, 0x18), "said once a direction");
        v.nextAction();
        check(v.say(1, 0x18) && last() == "guard2", "and again at the next");

        const auto hurt = [&](V::Damage d) { start(8), d.maxHp = 100, d.maxMp = 10, v.hurt(0, d); return last(); };
        V::Damage d;
        d.hp = -10, d.hpAfter = 26;
        check(hurt(d)[0] == 'a', "hurt");
        d.hpAfter = 25;
        check(hurt(d) == "low", "hurt at a quarter of the HP");
        d.finishing = true, d.hpAfter = 0;
        check(hurt(d) == "dead", "killed");
        d.landed = false;
        check(hurt(d).empty(), "a miss");
        d = {}, d.hp = 10, d.hpAfter = 90;
        check(hurt(d) == "heal", "healed");
        d.hpAfter = 100;
        check(hurt(d) == "full", "healed to the full");
        d.self = true;
        check(hurt(d).empty(), "one's own heal");
        d.self = false, d.revives = true;
        check(hurt(d) == "back", "revived");
        d.category = -1;
        check(hurt(d).empty(), "a silent command");
        std::cout << "battle voices: ok\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "battle voices: " << e.what() << "\n";
        return 1;
    }
}
