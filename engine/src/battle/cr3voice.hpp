#pragma once
// The fighters' voices in CR3's battles (BtlVoiceManager 0x9ad*, BtlVoiceUtility 0x9ae*, BtlVoice 0x9ab*): each unit has a table
// of lines by category - data\char_voice.mbe's CharVoice for the party (three variants: as itself, turned to fruit, to a pig),
// data\mon_voice.mbe's MonsterVoice for the monsters -, one of a category's lines picked at random, never the same twice running;
// a unit never speaks over itself. Which clip sounds is the caller's (Hooks).
#include "battle/cr3battle.hpp"
#include <array>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace cr3 {

class Cr3BattleVoices {
public:
    enum Category : int {
        Hurt = 1, HurtLow = 2, Killed = 3, Dodged = 4, Reflected = 5, Blocked = 6, BlockedBySkill = 7, Healed = 8, HealedFull = 9,
        Revived = 10, Hit = 11, Critical = 12, FinishingBlow = 13, NoEffect = 14, LastBlow = 15,
        PartnerCall = 15, // (+ the leader's character, 1 .. 6: 0x10 .. 0x15)
        Cooperation = 0x16, Combo = 0x17, GeneSwitch = 0x39, BattleLine = 0x3a, Victory = 0x3b
    };
    struct Hooks {
        std::function<void(const std::string&)> play, stop;
        std::function<bool(const std::string&)> playing;
        std::function<bool(int)> flag; // (a line's story flag: DAT_014cf8f0)
    };
    // a hit as PlayByDamage judges it: the HP and MP changes (below 0: lost), and what the target has after them
    struct Damage {
        int hp = 0, mp = 0, hpAfter = 0, maxHp = 1, mpAfter = 0, maxMp = 1;
        bool landed = true, self = false, revives = false, finishing = false;
        int category = 0; // (the command's own - CommandDirection +0x70: -1 silent, 0 by the damage)
    };

    Hooks hooks;
    void clear(uint32_t seed);
    // a unit's lines (AddTable), with the battle's own - Coupling +0x4c / +0x50 - put in (ReplaceByCouplingId 0x9ae83c)
    void add(int unit, const Cr3BattleTables& tables, bool player, int id, int coupling);
    void setVariant(int unit, int variant); // (SetIndex: 0 itself, 1 fruit, 2 a pig)
    bool say(int unit, int category);       // (BtlVoiceUtility::Play 0x9ae8fc)
    void hurt(int unit, const Damage& d);   // (BtlVoiceUtility::PlayByDamage 0x9ae9f8)
    void stop(int unit);
    void stopAll();
    bool speaking() const;
    void nextAction() { disabled_ = 0; } // (ResetDisablement, at each direction: playSequenceNext 0x991ae0)
    void disable(int category) { disabled_ = category; }
    bool empty() const { return units_.empty(); }

private:
    struct Line { // (BtlVoice)
        std::vector<std::string> names;
        std::string last;
        bool played = true; // (a category without lines counts as played)
    };
    struct Unit {
        int variant = 0;
        std::array<std::map<int, Line>, 3> lines;
    };
    Line* line(Unit& u, int category);
    bool speaking(const Unit& u) const;
    bool requested(int category);
    bool play(int unit, int category); // (BtlVoiceManager::Play 0x9ad984)
    std::map<int, Unit> units_;
    int disabled_ = 0;
    std::mt19937 rng_;
};

} // namespace cr3
