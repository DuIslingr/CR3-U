#include "script/gamestate.hpp"

#include <algorithm>
#include <climits>
#include <cstdlib>

#include <ctime>
#include <sstream>
#include <tuple>

#include "script/vm.hpp"

namespace cr3 {

namespace {
// the most play time a save keeps (some 31,700 years: past any game's, within save()'s long long)
constexpr double kMostPlaySeconds = 1e12;
} // namespace

void bindGameState(ScriptVM& vm, GameState& state) {
    vm.setNative("Cr3Flag", "Set", [&state](NativeCall& c) { // (Cr3UtilFlagSet 0x93aeec: 1181 .. 1192, the Sp Shop's goods - its NEW, each time)
        const int n = c.integer(0);
        state.setFlag(n, true);
        if (n >= 1181 && n <= 1192) state.newMark[0] = true;
    });
    vm.setNative("Cr3Flag", "Clear", [&state](NativeCall& c) { state.setFlag(c.integer(0), false); });
    vm.setNative("Cr3Flag", "Check", [&state](NativeCall& c) { c.result(state.flag(c.integer(0))); });
    // (Cr3Work is the global work: Cr3BindWork's Set / Get are Cr3UtilGlobalWorkSet / Get - 100
    // values, others ignored, read as 0)
    vm.setNative("Cr3Work", "Set", [&state](NativeCall& c) {
        const int k = c.integer(0);
        if (k >= 0 && k < GameState::kGlobalWork) state.globalWork[k] = c.integer(1);
    });
    vm.setNative("Cr3Work", "Get", [&state](NativeCall& c) {
        const int k = c.integer(0);
        c.result(k >= 0 && k < GameState::kGlobalWork ? state.globalWork[k] : 0);
    });
    GameState::Next& next = state.next;
    // FldUtilSetVistaFuncName: the event, and that a vista is to come; its map ("null": none)
    // CR3's utils::WaitSync: DBSystem::IsIdle - no request queued. The port's database is the
    // Vita's, offline (db/cr3db.hpp): a request is done when it is made
    vm.setNative("Cr3System", "WaitSync", [](NativeCall& c) { c.result(true); });
    // utils::GetSyncResult: DBSystem's last request's result (+0x1bc) - an HTTP-like code the
    // scripts compare: 200 done, 1006 a ticket quest's error, ...
    vm.setNative("Cr3System", "GetSyncResult", [&state](NativeCall& c) { c.result(state.cr3Db ? state.cr3Db->lastResult() : int(kDbOk)); });
    // utils::EnterDungeon: DBSystem::Request(EnterDungeon) - the server's dungeon entry (its gems,
    // GEM_COUNT_IN_DUNGEON), not one the Vita plays offline: dropped
    vm.setNative("Cr3System", "EnterDungeon", [](NativeCall&) {});
    // the item sheets (a dungeon's treasure prizes: Fld2OpenItemSheetRequest - DBSystem::
    // OpenItemSheet(sheet, no key, no flag) -, Fld2SetItemSheetName, Fld2GetOpenItemSheetItemNo /
    // Type - the prize last won: its id, 1 a gene -, Fld2CheckOpenItemSheet / OpenItemSheet - the
    // field's sheet screen, Fld2Main step 0xc: none yet, done at once)
    vm.setNative("Cr3GimmickData", "OpenItemSheetRequest", [&state](NativeCall& c) {
        if (state.cr3Db) state.cr3Db->openItemSheet(state, c.string(0), false, -1);
    });
    vm.setNative("Cr3GimmickData", "SetItemSheetName", [&state](NativeCall& c) {
        if (state.cr3Db) state.cr3Db->setOpenedSheet(c.string(0));
    });
    vm.setNative("Cr3GimmickData", "GetOpenItemSheetItemNo", [&state](NativeCall& c) {
        const Cr3ItemSheet::Prize* p = state.cr3Db ? state.cr3Db->openedPrize() : nullptr;
        c.result(p ? p->item : 0);
    });
    vm.setNative("Cr3GimmickData", "GetOpenItemSheetItemType", [&state](NativeCall& c) {
        const Cr3ItemSheet::Prize* p = state.cr3Db ? state.cr3Db->openedPrize() : nullptr;
        c.result(p && p->gene ? 1 : 0);
    });
    vm.setNative("Cr3GimmickData", "OpenItemSheet", [](NativeCall&) {});
    vm.setNative("Cr3GimmickData", "CheckOpenItemSheet", [](NativeCall& c) { c.result(true); });
    // the rest of Cr3System's database calls (libcrx's Sqrat bindings: utils::*), offline
    Cr3OfflineDb* const& db = state.cr3Db;
    // utils::OpenGBox(sheet, entry, key) / OpenGBoxAndSetFlag(.., flag): DBSystem::
    // OpenTreasureBox - that entry won; GetItemSheetNo: the sheet's index (-1 none)
    vm.setNative("Cr3System", "OpenGBox", [&state, &db](NativeCall& c) {
        if (db && !c.string(0).empty()) db->openTreasureBox(state, c.string(0), c.integer(1), c.boolean(2), -1);
    });
    vm.setNative("Cr3System", "OpenGBoxAndSetFlag", [&state, &db](NativeCall& c) {
        if (db && !c.string(0).empty()) db->openTreasureBox(state, c.string(0), c.integer(1), c.boolean(2), c.integer(3, -1));
    });
    vm.setNative("Cr3System", "GetItemSheetNo", [&db](NativeCall& c) { c.result(db ? db->findItemSheet(c.string(0)) : -1); });
    // utils::OpenPrizeBox(name) ("ocean"), GetPrizeBoxItemType / Id / Count, CheckPrizeBoxPresent
    // (it went to the presents box)
    vm.setNative("Cr3System", "OpenPrizeBox", [&state, &db](NativeCall& c) {
        if (db) db->openPrizeBox(state, c.string(0));
    });
    vm.setNative("Cr3System", "GetPrizeBoxItemType", [&db](NativeCall& c) { c.result(db ? db->prizeBox().type : 0); });
    vm.setNative("Cr3System", "GetPrizeBoxItemId", [&db](NativeCall& c) { c.result(db ? db->prizeBox().item : 0); });
    vm.setNative("Cr3System", "GetPrizeBoxItemCount", [&db](NativeCall& c) { c.result(db ? db->prizeBox().count : 0); });
    vm.setNative("Cr3System", "CheckPrizeBoxPresent", [&db](NativeCall& c) { c.result(db && db->prizeBox().toPresents); });
    // utils::EarnPresent(n), Sync2(event): the presents, an event's gifts; utils::Sync: SyncWait,
    // nothing to wait for
    vm.setNative("Cr3System", "EarnPresent", [&state, &db](NativeCall& c) {
        if (db) db->earnPresent(state, c.integer(0));
    });
    vm.setNative("Cr3System", "Sync2", [&state, &db](NativeCall& c) {
        if (db) db->sync2(state, c.string(0));
        if (state.onSync) state.onSync();
    });
    vm.setNative("Cr3System", "Sync", [&state, &db](NativeCall&) {
        if (db) db->finish(kDbOk);
        if (state.onSync) state.onSync();
    });
    vm.setNative("Cr3System", "SavePoint", [&state](NativeCall&) { // (utils::SavePoint: a sync)
        if (state.onSync) state.onSync();
    });
    // utils::CheckPoint: once the event is over the field syncs (Fld2Main: state 0xd, DBSystem::SM_Sync
    // - the offline game's save)
    vm.setNative("Cr3System", "CheckPoint", [&state](NativeCall&) {
        if (state.onSync) state.onSync();
    });
    // the day's ticket: utils::CheckTicketReceived (GotTicket) - its Result -, ReceiveTicket
    vm.setNative("Cr3System", "CheckTicketReceived", [&state, &db](NativeCall&) {
        if (db) db->gotTicket(state);
    });
    vm.setNative("Cr3System", "CheckTicketReceivedResult", [&db](NativeCall& c) { c.result(db && db->ticketReceived()); });
    vm.setNative("Cr3System", "ReceiveTicket", [&state, &db](NativeCall&) {
        if (db) db->receiveTicket(state);
    });
    // quests: utils::SelectQuest(n) - DBSelectQuestTask(n): FindQuests, then the quest board's
    // choice (its own menu not in; no shipped script calls the select_quest helper - only the debug test_select_quest -:
    // none chosen, -100) -, GetSelectedQuest,
    // StartQuest (CrxGameActivities' record: begun), CompleteQuest (ended - one more done), GetQuestState
    vm.setNative("Cr3System", "SelectQuest", [&state, &db](NativeCall&) {
        if (db) db->findQuests(state, std::time(nullptr));
        state.cr3Quests.selected = -100;
    });
    vm.setNative("Cr3System", "GetSelectedQuest", [&state](NativeCall& c) { c.result(state.cr3Quests.selected); });
    vm.setNative("Cr3System", "StartQuest", [&state](NativeCall& c) { state.cr3Quests.begun.insert(c.integer(0)); });
    vm.setNative("Cr3System", "CompleteQuest", [&state](NativeCall& c) { // (CrxGameActivities' record alone: EndQuest - Invoke2(9) - counts it)
        state.cr3Quests.ended.insert(c.integer(0));
    });
    // utils::Invoke(n): 0 the team level, 1 the collection count (UpdateProfileCollectionCount:
    // collection_book's lines with a gene ever had), 4 the profile value, 13 the friends (none
    // offline), 11 / 12 a counter (read, cleared); the rest a request (3 PutProfile, 7 SyncWait, 10
    // SetTeamName, 15 ShowGeneResult, 16 GetVSMission + GetVSTournaments, 17 BeginVSTournament, 19
    // ExchangeGem, 21 SyncMP) - the offline game's answer OK
    auto syncGeneBook = [&state]() {
        for (const Cr3Gene& g : state.cr3Genes)
            if (g.master > 0) state.cr3GeneBook.insert(g.master);
    };
    vm.setNative("Cr3System", "Invoke", [&state, &db, syncGeneBook](NativeCall& c) {
        switch (c.integer(0)) {
        case 0: return c.result(state.cr3TeamLevel);
        case 1: {
            syncGeneBook();
            int n = 0;
            if (db)
                for (const auto& line : db->book())
                    for (const int g : line.genes)
                        if (g > 0 && state.cr3GeneBook.count(g)) {
                            ++n;
                            break;
                        }
            return c.result(n);
        }
        case 4: return c.result(state.cr3ProfileValue);
        case 11: case 13: return c.result(0);
        case 15:
            syncGeneBook();
            if (db) db->finish(kDbOk);
            return c.result(0);
        case 16:
            if (db) db->getVSMission(state), db->getVSTournaments(state, std::time(nullptr));
            break;
        case 17: // (utils::Invoke 0x92f8e8: request 0x69 - BeginVSTournament on DAT_0149ef7c; the VS tutorial's)
            if (db && state.vsSelected >= 0) db->beginVSTournament(state, state.vsSelected, {}, std::time(nullptr));
            else if (db) db->finish(kDbOk);
            break;
        case 19: // (ExchangeGem - DBEmu::ExchangeGem 0x81fc54: GetJem's at 99 gems, a Continue Gem for them)
            if (db) db->exchangeGem(state);
            break;
        default:
            if (db) db->finish(kDbOk);
        }
        c.result(0);
    });
    // utils::Invoke2(n, value): 2 the team level, 5 the profile value, 8 BeginQuest, 9 EndQuest, 14
    // EarnQuestRewards, 17 BeginVSTournament (a request), 18 GetDailyItem
    vm.setNative("Cr3System", "Invoke2", [&state, &db](NativeCall& c) {
        const int v = c.integer(1);
        switch (c.integer(0)) {
        case 2: state.cr3TeamLevel = std::max(v, 1); break;
        case 5: state.cr3ProfileValue = v; break;
        case 8: if (db) db->beginQuest(state, v); break;
        case 9: if (db) db->endQuest(state, v); break;
        case 14: if (db) db->earnQuestRewards(state, v); break;
        case 17: if (db) db->finish(kDbOk); break;
        case 18: if (db) db->getDailyItem(state, v); break;
        default: break;
        }
        c.result(0);
    });
    vm.setNative("Cr3System", "GetQuestState", [&state](NativeCall& c) { c.result(state.cr3Quests.state); });
    // money: utils::SetGold (GoldSet) / GetGold (GoldGet: n more) / CheckGold (GoldCheck); the
    // Oz coins likewise (CoinGet / CoinCheck), clamped per CrxGameData::CheckLimit
    auto clampGold = [&db](int64_t v) { return int(std::clamp<int64_t>(v, 0, db ? db->constant("GOLD_MAX", 9999999) : 9999999)); };
    auto clampCoin = [&db](int64_t v) { return int(std::clamp<int64_t>(v, 0, db ? db->constant("COIN_MAX", 99999999) : 99999999)); };
    vm.setNative("Cr3System", "GoldSet", [&state, clampGold](NativeCall& c) { state.cr3Money = clampGold(c.integer(0)); });
    vm.setNative("Cr3System", "GoldGet", [&state, clampGold](NativeCall& c) { state.cr3Money = clampGold(int64_t(state.cr3Money) + c.integer(0)); });
    vm.setNative("Cr3System", "GoldCheck", [&state](NativeCall& c) { c.result(state.cr3Money); });
    vm.setNative("Cr3System", "CoinGet", [&state, clampCoin](NativeCall& c) { state.cr3Coins = clampCoin(int64_t(state.cr3Coins) + c.integer(0)); });
    vm.setNative("Cr3System", "CoinCheck", [&state](NativeCall& c) { c.result(state.cr3Coins); });
    // utils::GetItemWithCategory(category, id, count): 0 an item, 1 .. 6 x 100000 + id, 10 gold
    vm.setNative("Cr3System", "GetItemWithCategory", [&state, &db, clampGold](NativeCall& c) {
        const int cat = c.integer(0), id = c.integer(1), n = c.integer(2, 1);
        if (cat == 10) state.cr3Money = clampGold(int64_t(state.cr3Money) + id);
        else if (cat >= 0 && cat <= 6 && db) db->earnItemPrize(state, cat * 100000 + id, n);
    });
    // genes: utils::GetGene(id, level) - a gene in the first of the 50 places free (its index; -1
    // none) -, CheckGene (how many held, the stock's too), CheckNewGene (never had), CheckGeneFull,
    // GetGeneExp(id, level)
    // (the box: CrxGameData's 50 places, crx_game_data + 0x15f78 - the stock, +0x17620, its own and
    // not counted -; CR3-U's genes not `stocked`)
    const auto boxHeld = [&state] {
        return int(std::count_if(state.cr3Genes.begin(), state.cr3Genes.end(), [](const Cr3Gene& g) { return !g.stocked; }));
    };
    vm.setNative("Cr3System", "GeneGet", [&state, &db, boxHeld](NativeCall& c) {
        if (boxHeld() >= (db ? db->constant("GENE_CAPACITY", 50) : 50)) return c.result(-1); // (utils::GetGene 0x92dc30: no place with id < 0)
        Cr3Gene g{c.integer(0)};
        if (db) { // (CrxGene::Initialize(level): that level's EXP, its commands and skills)
            if (c.integer(1) > 0) g.exp = db->geneExp(g.master, c.integer(1));
            db->initGene(g);
        }
        state.cr3Genes.push_back(g);
        ++state.cr3Records.genesObtained;
        c.result(int(state.cr3Genes.size()) - 1);
    });
    vm.setNative("Cr3System", "GetGeneExp", [&db](NativeCall& c) {
        const int id = c.integer(0), lv = std::max<int>(c.integer(1, 1), 1);
        c.result(db ? db->geneExp(id, lv) : 0);
    });
    vm.setNative("Cr3System", "GeneCheck", [&state](NativeCall& c) {
        const int id = c.integer(0);
        c.result(int(std::count_if(state.cr3Genes.begin(), state.cr3Genes.end(), [id](const Cr3Gene& g) { return g.master == id; })));
    });
    vm.setNative("Cr3System", "CheckNewGene", [&state](NativeCall& c) { c.result(state.cr3GeneBook.count(c.integer(0)) == 0); });
    // (Cr3System.CheckGeneFull 0x92e6d8 -> CrxGameData::IsGeneFull 0x954f6c: all 50 box places
    // taken - the stock is IsGeneStockFull's, 0x954fa4)
    vm.setNative("Cr3System", "CheckGeneFull", [&db, boxHeld](NativeCall& c) {
        c.result(boxHeld() >= (db ? db->constant("GENE_CAPACITY", 50) : 50));
    });
    vm.setNative("Cr3System", "SetVistaFuncName", [&next](NativeCall& c) { next.vistaFunction = c.string(0), next.vista = true; });
    vm.setNative("Cr3System", "SetVistaMapName", [&next](NativeCall& c) { next.vistaMap = c.string(0); });
    vm.setNative("LunchEvent", "SetFuncName", [&next](NativeCall& c) { next.vistaFunction = c.string(0), next.lunch = true; });
    vm.setNative("LunchEvent", "SetMapName", [&next](NativeCall& c) { next.vistaMap = c.string(0); });
    vm.setNative("Cr3System", "SetVistaFuncName2", [&next](NativeCall& c) { next.vistaFunction = c.string(0); }); // (Fld2SetVistaFuncName2)
    // (Fld2CheckVistaEvent: a vista reserved - SetVistaFuncName's or SetVistaFuncName2's -; the areas'
    // evt000 then stops before the field's own set-up and quest checks, which run when it's back)
    vm.setNative("Cr3System", "CheckVistaEvent", [&next](NativeCall& c) { c.result(next.vista || (!next.lunch && !next.vistaFunction.empty())); });
    vm.setNative("Cr3System", "CheckLunchEvent", [&next](NativeCall& c) { c.result(next.lunch); }); // (Fld2CheckLunchEvent)
    vm.setNative("Cr3System", "SetBattleNext", [&next](NativeCall& c) { next.battleNext = c.integer(0, 1); }); // (FldUtilSetBattleNext)
    vm.setNative("Cr3System", "BattleIN", [&next](NativeCall& c) { next.battle = c.integer(0); }); // (FldUtilReserveBattleIN)
    for (const char* name : {"BattleIn", "BattleIn2"}) // (CR3's: FldUtilReserveBattleIN / ..IN2)
        vm.setNative("Cr3System", name, [&next](NativeCall& c) {
            next.battle = c.integer(0), next.battleField = c.integer(1), next.battleLevel = c.integer(2, 1), next.battleMusic = c.integer(3, -1);
            next.battleMusicAfter = c.integer(4, 32); // (BattleIn: 0x20)
        });
    vm.setNative("Cr3System", "SetParty", [&state](NativeCall& c) {
        const int k = c.integer(0);
        if (k >= 0 && k < 5) state.cr3Party[k] = c.integer(1);
    });
    vm.setNative("Cr3System", "GetParty", [&state](NativeCall& c) {
        const int k = c.integer(0);
        c.result(k >= 0 && k < 5 ? state.cr3Party[k] : 0);
    });
    vm.setNative("Cr3System", "SetBattleParty", [&next](NativeCall& c) {
        const int k = c.integer(0);
        if (k == 0 || k == 1) next.battleParty[k] = c.integer(1, -1);
        if (k >= 0 && k < 3) next.cr3BattleParty[k] = c.integer(1, -1);
    });
    // the party (Cr3UtilSetActivePartyMember / Get..., SetPartyMember, CopyPartyMember)
    vm.setNative("Cr3System", "SetActivePartyMember", [&state](NativeCall& c) {
        const int k = c.integer(0);
        if (k == 0 || k == 1) state.party[k] = c.integer(1, -1);
    });
    vm.setNative("Cr3System", "GetActivePartyMember", [&state](NativeCall& c) {
        const int k = c.integer(0);
        c.result(k == 0 || k == 1 ? state.party[k] : -1);
    });
    vm.setNative("Cr3System", "SetPartyMember", [&state](NativeCall& c) {
        const int s = c.integer(0), k = c.integer(1);
        if (s >= 0 && s < 3 && (k == 0 || k == 1)) state.partySets[s][k] = c.integer(2, -1);
    });
    vm.setNative("Cr3System", "CopyPartyMember", [&state](NativeCall& c) {
        const int s = c.integer(0);
        if (s >= 0 && s < 3) state.party[0] = state.partySets[s][0], state.party[1] = state.partySets[s][1];
    });
    // Cr3UtilSetCharaEquip / GetCharaEquip: the character, the slot (0 weapon, 1 armour, 2
    // accessory, 6 the second sopia, 3..5 the third to fifth - the first not by a script), the id
    static const int kEquipSlot[7] = {0, 1, 2, 5, 6, 7, 4};
    vm.setNative("Cr3System", "SetEquip", [&state](NativeCall& c) {
        const int ch = c.integer(0), s = c.integer(1);
        if (ch >= 0 && ch < 9 && s >= 0 && s < 7) state.equip[ch][kEquipSlot[s]] = static_cast<short>(c.integer(2));
    });
    vm.setNative("Cr3System", "GetEquip", [&state](NativeCall& c) {
        const int ch = c.integer(0), s = c.integer(1);
        c.result(ch >= 0 && ch < 9 && s >= 0 && s < 7 ? int(state.equip[ch][kEquipSlot[s]]) : 0);
    });
    // Cr3UtilGetSopia (had, at level 1, no EXP) / CheckSopia / GetSopiaLv
    vm.setNative("Cr3System", "SopiaGet", [&state](NativeCall& c) {
        const int s = c.integer(0);
        if (s >= 0 && s < 32) state.sopiaOwned |= 1u << s, state.sopiaLevel[s] = 1, state.sopiaExp[s] = 0;
    });
    vm.setNative("Cr3System", "SopiaCheck", [&state](NativeCall& c) {
        const int s = c.integer(0);
        c.result(s >= 0 && s < 32 && (state.sopiaOwned >> s & 1) != 0);
    });
    vm.setNative("Cr3System", "GetSopiaLv", [&state](NativeCall& c) {
        const int s = c.integer(0);
        c.result(s >= 0 && s < 32 ? int(state.sopiaLevel[s]) : 0);
    });
    // Cr3UtilGetItem(item, n): its count n more, 0..99; Cr3UtilCheckItem: its count
    vm.setNative("Cr3System", "ItemGet", [&state](NativeCall& c) {
        const int id = c.integer(0);
        const int64_t n = c.integer(1, 1); // (summed wide: a script's huge count clamped, not overflowed)
        if (id > 0) state.cr3Items[id] = int(std::clamp<int64_t>(state.cr3Items[id] + n, 0, 99)); // (CR3's, by its full id)
        if (id > 0 && id < 300) state.itemCount[id] = static_cast<short>(std::clamp<int64_t>(state.itemCount[id] + n, 0, 99));
    });
    // utils::SetItem(item, character): the character wears it, its slot by the id (1xxxxx weapon,
    // 2xxxxx armour, 3xxxxx accessory: test_equip.i's SetEquip - PartyEquip, a character's
    // starting kit); utils::GetAndSetItem: one more of it, then the same
    auto wear = [&state](int id, int ch) {
        if (ch <= 0) return;
        if (id >= 100000 && id < 200000) state.cr3Weapon[ch] = id - 100000;
        else if (id >= 200000 && id < 300000) state.cr3Armour[ch] = id - 200000;
        else if (id >= 300000 && id < 400000) state.cr3Accessory[ch] = id - 300000;
    };
    vm.setNative("Cr3System", "ItemSet", [wear](NativeCall& c) { wear(c.integer(0), c.integer(1)); });
    // utils::CheckWeaponFull / ArmorFull / AccessoryFull (CrxGameData::IsWeaponFull ...): more than 94
    // kinds held besides those the seven wear - no room for one more (quest 56 cancels then)
    auto full = [&state](int category, const std::map<int, int>& worn) {
        int kinds = 0;
        for (const auto& [id, n] : state.cr3Items)
            if (id / 100000 == category && n > 0) ++kinds;
        for (const auto& [ch, id] : worn)
            if (ch >= 1 && ch <= 7 && id >= 0)
                if (const auto it = state.cr3Items.find(category * 100000 + id); it != state.cr3Items.end() && it->second > 0) --kinds;
        return kinds > 94;
    };
    vm.setNative("Cr3System", "CheckWeaponFull", [&state, full](NativeCall& c) { c.result(full(1, state.cr3Weapon)); });
    vm.setNative("Cr3System", "CheckArmorFull", [&state, full](NativeCall& c) { c.result(full(2, state.cr3Armour)); });
    vm.setNative("Cr3System", "CheckAccessoryFull", [&state, full](NativeCall& c) { c.result(full(3, state.cr3Accessory)); });
    vm.setNative("Cr3System", "ItemGetAndSet", [&state, wear](NativeCall& c) {
        const int id = c.integer(0);
        if (id >= 100000) state.cr3Items[id] = std::min(state.cr3Items[id] + 1, 99);
        wear(id, c.integer(1));
    });
    // utils::SetGene(gene, character): a held gene of that kind no one wears - the last had - on
    // the character; GetEquipGene: its kind (-1 none); Unequip*: the slot emptied; GetEquip*: the
    // item's full id (-1 none)
    vm.setNative("Cr3System", "GeneSet", [&state](NativeCall& c) {
        const int master = c.integer(0), ch = c.integer(1);
        for (int k = int(state.cr3Genes.size()) - 1; k >= 0 && ch > 0; --k)
            if (state.cr3Genes[size_t(k)].master == master && !state.cr3Genes[size_t(k)].stocked && state.geneWearer(k) == 0) {
                state.cr3GeneOf[ch] = state.geneUid(state.cr3Genes[size_t(k)]);
                break;
            }
    });
    vm.setNative("Cr3System", "GetEquipGene", [&state](NativeCall& c) {
        const int k = state.wornGene(c.integer(0));
        c.result(k >= 0 ? state.cr3Genes[size_t(k)].master : -1);
    });
    vm.setNative("Cr3System", "UnequipGene", [&state](NativeCall& c) { state.cr3GeneOf.erase(c.integer(0)); });
    for (const auto& [name, slots, base] : {std::tuple<const char*, std::map<int, int>*, int>{"Weapon", &state.cr3Weapon, 100000},
                                            {"Armor", &state.cr3Armour, 200000}, {"Accessory", &state.cr3Accessory, 300000}}) {
        std::map<int, int>* m = slots;
        const int b = base;
        vm.setNative("Cr3System", std::string("GetEquip") + name, [m, b](NativeCall& c) {
            const auto it = m->find(c.integer(0));
            c.result(it != m->end() && it->second > 0 ? b + it->second : -1);
        });
        vm.setNative("Cr3System", std::string("Unequip") + name, [m](NativeCall& c) { m->erase(c.integer(0)); });
    }
    // (utils::CheckDisposeMenu 0x0092e5bc: GameMain::GetCurrentMode - 0x16 < 3, the disposal menu
    // utils::Unequip* opens - DisposeControlTask, CrxModeFactory 0x16 .. 0x18 - when the bag was
    // already full - IsWeaponFull: more than 94 held besides those worn. CR3-U's bags have no such
    // limit, so an unequip never opens it and the scripts' wait ends at once)
    vm.setNative("Cr3System", "CheckDisposeMenu", [](NativeCall& c) { c.result(false); });
    // (utils::SetLastAttackLevel 0x00930040 / SetFinestArtsLevel 0x00930060: the character's
    // CrxCharacterData +0x14 / +0x18 - crx_game_data +0x15ba0, 0x2c a character -, no check; read by
    // CrxCharacter::GetLastAttackCommandId 0x00931b20 / GetFinestArtsCommandId 0x00931d7c: the
    // LastAttack / FinestArts rows - command_para.mbe - of a required level no higher)
    vm.setNative("Cr3System", "SetBloom", [&state](NativeCall& c) {
        state.bloom = c.boolean(0);
        // (in hundredths; a value past the int's range held at its end, NaN 0 - never an unchecked conversion)
        const auto hundredths = [&c](int k) {
            const double v = double(c.number(k)) * 100.0;
            return v != v ? 0 : v >= 2147483647.0 ? INT_MAX : v <= -2147483648.0 ? INT_MIN : int(v);
        };
        state.bloomOffset = hundredths(1), state.bloomLimit = hundredths(2), state.bloomScale = hundredths(3);
    });
    vm.setNative("Cr3System", "SetLastAttackLevel", [&state](NativeCall& c) { state.cr3LastAttackLevel[c.integer(0)] = c.integer(1); });
    vm.setNative("Cr3System", "SetFinestArtsLevel", [&state](NativeCall& c) { state.cr3FinestArtsLevel[c.integer(0)] = c.integer(1); });
    vm.setNative("Cr3System", "ItemCheck", [&state](NativeCall& c) {
        const int id = c.integer(0);
        c.result(id > 0 && state.cr3Items.count(id) ? state.cr3Items.at(id) : 0);
    });
    vm.setNative("Cr3System", "MPFullRecovery", [&state](NativeCall&) {
        for (int& m : state.mp) m = -1;
        state.cr3Mp.clear();
    });
    vm.setNative("Cr3System", "MPFullRecovery2", [&state](NativeCall& c) {
        const int ch = c.integer(0);
        if (ch >= 0 && ch < 9) state.mp[ch] = -1;
        state.cr3Mp.erase(ch);
    });
    vm.setNative("Cr3System", "SetPopPoint", [&next](NativeCall& c) { next.popPoint = c.string(0); }); // (FldUtilSetPopPoint)
    vm.setNative("Cr3System", "SetPopPoint2", [&state](NativeCall& c) { state.popPoint2 = c.string(0); });
    vm.setNative("Cr3System", "ReserveTownMove", [&next](NativeCall&) { next.townMove = true; });
    // (BuildNPC - Fld2TaskGimmick::BuildNPC: each Fld2NPC's model built once, placed, its idle
    // animation and texture variation; CR3-U builds an area's people as it loads it - nothing left)
    vm.setNative("Cr3GimmickData", "BuildNPC", [](NativeCall&) {});
    vm.setNative("Cr3GimmickData", "Disp", [&state](NativeCall& c) { state.gimmickShown[c.string(0)] = c.boolean(1); });
    for (const bool loop : {true, false})
        vm.setNative("Cr3FieldMapEffectResident", loop ? "EffectResidentPlay" : "EffectResidentPlayOnce", [&state, loop](NativeCall& c) {
            GameState::FieldEffect e;
            e.model = c.string(0), e.target = e.name = c.string(1), e.loop = loop;
            for (int k = 0; k < 3; ++k) e.scale[size_t(k)] = c.number(2 + k, 1), e.offset[size_t(k)] = c.number(5 + k, 0);
            e.serial = ++state.fieldEffectSerial;
            state.fieldEffects.push_back(e);
        });
    vm.setNative("Cr3System", "PlayMovie", [&state](NativeCall& c) { state.movieRequest = c.string(0), state.moviePlaying = true; });
    vm.setNative("Cr3System", "IsPlayingMovie", [&state](NativeCall& c) { c.result(state.moviePlaying); });
    vm.setNative("Cr3FieldMapEffectResident", "EnvironmentEffectPlay", [&state](NativeCall& c) {
        GameState::FieldEffect e;
        e.model = e.name = c.string(0), e.screen = c.boolean(1, true), e.serial = ++state.fieldEffectSerial; // (looped: SetLoop(0, 1))
        state.fieldEffects.push_back(e);
    });
    vm.setNative("Cr3FieldMapEffectResident", "EnvironmentPlayerPlay", [&state](NativeCall& c) {
        GameState::FieldEffect e; // (name, joint - 'RootLocator' -, turned with it, offset xyz, rotation xyz)
        e.model = e.name = c.string(0), e.target = "player", e.serial = ++state.fieldEffectSerial;
        for (int k = 0; k < 3; ++k) e.offset[size_t(k)] = c.number(3 + k, 0);
        state.fieldEffects.push_back(e);
    });
    // (Cr3GimmickData.AllClearFlagMark: FldUtilAllClearFlagMark - empty in the game; Cr3System.
    // SendFriendMessage: DBSystem::DispatchMessage, the server's - no server here)
    vm.setNative("Cr3GimmickData", "AllClearFlagMark", [](NativeCall&) {});
    vm.setNative("Cr3System", "SendFriendMessage", [](NativeCall&) {});
    vm.setNative("Cr3TabMenu", "AddGoodsButton", [&state](NativeCall& c) { state.goodsButtons.insert(c.integer(0)); });
    vm.setNative("Cr3TabMenu", "DelGoodsButton", [&state](NativeCall& c) { state.goodsButtons.erase(c.integer(0)); });
    vm.setNative("Cr3TabMenu", "AddTabMenu", [&state](NativeCall& c) { state.tabButtons |= 1u << (c.integer(0) & 31); }); // (Fld2TabMenu::AddTabButton)
    vm.setNative("Cr3TabMenu", "DelTabMenu", [&state](NativeCall& c) { state.tabButtons &= ~(1u << (c.integer(0) & 31)); }); // (DelTabButton)
    vm.setNative("Cr3FieldMapEffectResident", "EffectResidentOut", [&state](NativeCall& c) {
        const std::string name = c.string(0);
        state.fieldEffects.erase(std::remove_if(state.fieldEffects.begin(), state.fieldEffects.end(),
                                                [&](const GameState::FieldEffect& e) { return e.name == name; }),
                                 state.fieldEffects.end());
    });
    vm.setNative("Cr3GimmickData", "SetMove", [&state](NativeCall& c) { state.moveRequests[c.string(0)] = {c.number(1), c.number(2)}; });
    vm.setNative("Cr3GimmickData", "SwitchOn", [&state](NativeCall& c) { // (Fld2PhysicalSwitch::SetOnFlag: its other model, no sound)
        if (c.integer(1, 1)) state.switchesOn.insert(c.string(0));
        else state.switchesOn.erase(c.string(0));
    });
    vm.setNative("Cr3GimmickData", "BoxOpen", [&state](NativeCall& c) {
        state.fieldBoxes[c.string(0)] = std::max(state.fieldBoxes[c.string(0)], 1);
        for (GameState::Cr3Box& b : state.cr3Boxes) // (a drawn box: not there again - Fld2Box::Create's +0x2c)
            if (b.area == state.area && b.name == c.string(0)) b.opened = true;
    });
    // the box being opened (Fld2TBoxList::SetOpenBox: Fld2GetTBoxName / ItemType / ItemID)
    auto openBox = [&state]() -> const GameState::Cr3Box* {
        return state.cr3OpenBox >= 0 && size_t(state.cr3OpenBox) < state.cr3Boxes.size() ? &state.cr3Boxes[size_t(state.cr3OpenBox)] : nullptr;
    };
    vm.setNative("Cr3GimmickData", "GetOpenBoxName", [openBox](NativeCall& c) { c.result(openBox() ? openBox()->name : std::string()); });
    vm.setNative("Cr3GimmickData", "GetItemType", [openBox](NativeCall& c) { c.result(openBox() ? openBox()->category : 0); });
    vm.setNative("Cr3GimmickData", "GetItemID", [openBox](NativeCall& c) { c.result(openBox() ? openBox()->id : 0); });
    vm.setNative("Cr3GimmickData", "TBoxBattleIn", [&state](NativeCall& c) { state.cr3BoxBattle = c.integer(0); }); // (Fld2TaskEncount::TBoxBattleIn)
    // a gold box: Fld2OpenGBoxRequest - DBSystem::OpenGBox(the dungeon's sheet: its number less 6,
    // less 7 for d16) - DBEmu::OpenItemSheet with a gold key; OpenGBox(true) the field's sheet shown
    vm.setNative("Cr3GimmickData", "OpenGBoxRequest", [&state, &db](NativeCall&) {
        const int sheet = state.dungeon - (state.dungeon == 20 ? 7 : 6);
        if (db && sheet >= 0 && size_t(sheet) < db->itemSheets().size()) db->openItemSheet(state, db->itemSheets()[size_t(sheet)].id, true, 0);
        else if (db) db->finish(kDbBad);
    });
    vm.setNative("Cr3GimmickData", "OpenGBox", [&state](NativeCall& c) { state.cr3GBoxShow = c.boolean(0); });
    // utils::GetCollectCount / GetCollectMaxCount(sheet): its entries won / all with a prize
    auto collect = [&state, &db](const std::string& sheet, bool won) {
        int n = 0;
        if (db)
            for (const Cr3ItemSheet& t : db->itemSheets()) {
                if (t.id != sheet) continue;
                const auto p = state.cr3Sheets.find(sheet);
                for (size_t e = 0; e < t.entries.size(); ++e)
                    if (t.entries[e].item > 0 && (!won || (p != state.cr3Sheets.end() && e < p->second.opened.size() && p->second.opened[e] > 0))) ++n;
            }
        return n;
    };
    vm.setNative("Cr3System", "GetCollectCount", [collect](NativeCall& c) { c.result(collect(c.string(0), true)); });
    vm.setNative("Cr3System", "GetCollectMaxCount", [collect](NativeCall& c) { c.result(collect(c.string(0), false)); });
    vm.setNative("Cr3GimmickData", "DeleteBox", [&state](NativeCall& c) {
        if (state.fieldBoxes[c.string(0)] >= 1) state.fieldBoxes[c.string(0)] = 2; // (Fld2Box::Update: an opened one fades)
    });
    vm.setNative("Cr3System", "SetComeFromBattleToField", [&next](NativeCall&) { next.fieldMode = 1; });
    vm.setNative("Cr3System", "ReserveWorldSelect", [&next](NativeCall&) { next.worldSelect = true; }); // (FldUtilReserveWorldSelect)
    vm.setNative("Cr3System", "ReserveShop", [&next](NativeCall&) { next.shop = true; });
    vm.setNative("Cr3System", "ReserveParty", [&next](NativeCall&) { next.party = true; });
    vm.setNative("Cr3System", "ReserveChapter", [&next](NativeCall&) { next.chapter = true; });
    vm.setNative("InterfaceWindow", "GetChapterID", [&state](NativeCall& c) { c.result(state.selectChapter); }); // (CR3InterfaceEvent_GetSelectChapterID)
    vm.setNative("Cr3System", "GetDungeonNum", [&state](NativeCall& c) { c.result(state.dungeon); });
    vm.setNative("Cr3System", "GetAreaNum", [&state](NativeCall& c) { c.result(state.area); });
    vm.setNative("Cr3System", "GetRandom", [](NativeCall& c) { // (utils::GetRandom: CrxRandom's, modulo |n| - 0 none)
        const int64_t m = c.integer(0); // (widened: |INT_MIN| fits)
        const uint32_t r = uint32_t(std::rand()) << 16 ^ uint32_t(std::rand()), n = uint32_t(m < 0 ? -m : m);
        c.result(int(n ? r % n : r));
    });
    // the character change (FldChangeCharacter): its button allowed, the leader, a change at once
    // (FldMain::ChangeCharacterQuick: the other of the two, unless it leads already); the tab
    vm.setNative("Cr3ChangeCharacter", "SetEnable", [&state](NativeCall& c) { state.changeEnable = c.boolean(0); });
    vm.setNative("Cr3TabMenu", "SetEnable", [&state](NativeCall& c) { state.tabEnable = c.boolean(0); }); // (FldUtilSetTabMenuEnable)
    vm.setNative("Cr3TabMenu", "GetEnable", [&state](NativeCall& c) { c.result(state.tabEnable); });
    vm.setNative("Cr3TabMenu", "SetMinimapEnable", [&state](NativeCall& c) { state.minimapEnable = c.boolean(0); }); // (Fld2SetMinimapEnable)
    vm.setNative("Cr3ChangeCharacter", "GetEnable", [&state](NativeCall& c) { c.result(state.changeEnable); });
    vm.setNative("Cr3ChangeCharacter", "GetActive", [&state](NativeCall& c) { c.result(state.active); });
    vm.setNative("Cr3ChangeCharacter", "ExeQuick", [&state](NativeCall& c) {
        if (c.integer(0) != state.active) state.active = state.active == 0 ? 1 : 0;
    });
    vm.setNative("Cr3System", "SetBGColor", [&state](NativeCall& c) {
        for (int k = 0; k < 3; ++k) state.bgColor[k] = c.number(k);
    });
    vm.setNative("Cr3System", "BattleInColor", [&state](NativeCall& c) {
        state.battleInColorSet = true;
        for (int k = 0; k < 3; ++k) state.battleInColor[k] = c.number(k);
    });
    vm.setNative("Cr3System", "SetViewportEnable", [&state](NativeCall& c) { state.viewportEnable = c.boolean(0); });
    vm.setNative("Cr3System", "SetViewportPosition", [&state](NativeCall& c) {
        state.viewportPos[0] = c.number(0, 0.52f), state.viewportPos[1] = c.number(1, 0.27f);
    });
    vm.setNative("Cr3System", "SetViewportSize", [&state](NativeCall& c) {
        state.viewportSize[0] = c.number(0, 0.46f), state.viewportSize[1] = c.number(1, 0.46f);
    });
    vm.setNative("Cr3System", "SetDungeonLevel", [&state](NativeCall& c) { state.dungeonLevel = c.integer(0); });
    vm.setNative("Cr3System", "GetDungeonLevel", [&state](NativeCall& c) { c.result(state.dungeonLevel); });
    vm.setNative("Cr3System", "SetMotionBlur", [&state](NativeCall& c) { state.motionBlur = c.boolean(0), state.zoomBlur = c.boolean(1); });
    vm.setNative("Cr3System", "SetSpecialBlur", [&state](NativeCall& c) { state.specialBlur = c.boolean(0); });
    vm.setNative("Cr3System", "SetGlassEffectPattern", [&state](NativeCall& c) {
        state.glassPattern = std::clamp(c.integer(0, 1), 0, 5);
    });
    vm.setNative("Cr3GimmickData", "Setup", [&state](NativeCall&) { state.gimmickSetupRequested = true; });
    vm.setNative("Cr3System", "ReserveLibrary", [&next](NativeCall&) { next.library = true; });
    vm.setNative("Cr3System", "ReserveCamp", [&next](NativeCall&) { next.camp = true; });
    vm.setNative("Cr3System", "ReservePUB", [&next](NativeCall&) { next.pub = true; });
    vm.setNative("Cr3System", "ReserveTitle", [&next](NativeCall&) { next.title = true; });
    vm.setNative("Cr3System", "ChangeDungeon", [&next](NativeCall& c) { next.changeDungeon = c.integer(0), next.changeArea = c.integer(1); });
    vm.setNative("Cr3System", "ChangeArea", [&next, &state](NativeCall& c) { next.changeDungeon = state.dungeon, next.changeArea = c.integer(0); });
    // the Oz (Cr3UtilSetOZ: held at 0 .. 9,999,999) and the encounters' switch
    vm.setNative("Cr3System", "OZSet", [&state](NativeCall& c) { state.oz = std::clamp(c.integer(0), 0, 9999999); });
    vm.setNative("Cr3System", "OZCheck", [&state](NativeCall& c) { c.result(state.oz); });
    vm.setNative("Cr3System", "SetEncountEnable", [&state](NativeCall& c) { state.encountEnable = c.boolean(0); });
    vm.setNative("Cr3System", "ReserveCredit", [&next](NativeCall& c) { next.credit = c.integer(0); }); // (FldUtilReserveCredit)
    vm.setNative("InterfaceWindow", "SetArchiveID", [&state](NativeCall& c) { state.libraryArchive = c.integer(0); });
    vm.setNative("InterfaceWindow", "GetLibraryID", [&state](NativeCall& c) { c.result(state.libraryId); });
    // (CR3's world select - WorldSelectMenu: InterfaceMain +0xa0 / +0xa4, EndCheckMapSelect /
    // CheckMapLevelSelect - the point + 1, -1 none, and the level)
    vm.setNative("InterfaceWindow", "GetSelectDungeonNum", [&state](NativeCall& c) { c.result(state.selectDungeon); });
    vm.setNative("InterfaceWindow", "GetSelectDungeonLevel", [&state](NativeCall& c) { c.result(state.selectLevel); });
    vm.setNative("Cr3System", "SetComeFromVistaToField", [&next](NativeCall&) { next.fieldMode = 2; });
}

} // namespace cr3

namespace cr3 {

int GameState::geneUid(Cr3Gene& g) {
    if (g.uid > 0) return g.uid;
    if (cr3GeneUid < INT_MAX) return g.uid = ++cr3GeneUid;
    // (the counter at its end - a damaged save's uid of INT_MAX: the lowest one nothing holds, no
    // gene, present or wearer's, never ++ past INT_MAX)
    std::set<int> used;
    for (const Cr3Gene& h : cr3Genes) used.insert(h.uid);
    for (const Cr3Present& p : cr3Presents)
        if (p.gene) used.insert(p.geneData.uid);
    for (const auto& [ch, uid] : cr3GeneOf) used.insert(uid);
    int uid = 1;
    while (used.count(uid)) ++uid;
    return g.uid = uid;
}

bool GameState::makeNewGamePlus(GameState& out, std::string* error) const {
    if (!canNewGamePlus()) {
        if (error) *error = "Complete the main story before starting New Game Plus.";
        return false;
    }
    // Begin with fresh story, quest, party, field and script state. Copy earned
    // progression explicitly so new transient fields also get their defaults.
    GameState fresh;
    fresh.cr3Db = cr3Db;
    fresh.onSync = onSync;
    fresh.cr3NewGamePlus = std::clamp(cr3NewGamePlus, 0, 9998) + 1;
    // PartyEquip uses these kit-initialization flags at each hero's introduction.
    // Keeping them prevents the tower scene from replacing carried outfits/genes.
    for (int ch = 1; ch <= 5; ++ch)
        if (flag(1020 + ch) || cr3Armour.count(ch) || cr3Weapon.count(ch) || cr3Accessory.count(ch) || cr3GeneOf.count(ch))
            fresh.setFlag(1020 + ch, true);
    fresh.cr3TeamLevel = cr3TeamLevel;
    fresh.cr3ProfileValue = cr3ProfileValue;
    fresh.cr3Items = cr3Items;
    fresh.cr3Weapon = cr3Weapon;
    fresh.cr3Armour = cr3Armour;
    fresh.cr3Accessory = cr3Accessory;
    fresh.cr3Attachments = cr3Attachments;
    fresh.cr3GeneOf = cr3GeneOf;
    fresh.cr3Genes = cr3Genes;
    fresh.cr3GeneUid = cr3GeneUid;
    fresh.cr3GeneBook = cr3GeneBook;
    fresh.cr3GeneSeen = cr3GeneSeen;
    fresh.cr3GeneStock = cr3GeneStock;
    fresh.cr3Sheets = cr3Sheets;
    fresh.cr3Presents = cr3Presents;
    fresh.cr3Records = cr3Records;
    fresh.cr3Money = cr3Money;
    fresh.cr3Coins = cr3Coins;
    fresh.cr3CoinsSpent = cr3CoinsSpent;
    fresh.cr3GP = cr3GP;
    fresh.cr3GPSpent = cr3GPSpent;
    fresh.cr3Names = cr3Names;
    // Login rewards remain claimed; New Game Plus is not a new daily login.
    fresh.cr3Daily = cr3Daily;
    fresh.cr3VipDays = cr3VipDays;
    fresh.cr3VipTrial = cr3VipTrial;
    fresh.cr3LastLogin = cr3LastLogin;
    fresh.cr3Cheer = cr3Cheer;
    fresh.cr3Vs.boosts = cr3Vs.boosts; // keep held items, restart the tournaments
    out = std::move(fresh); // also safe when out is this object
    return true;
}

bool GameState::lifelineItemsDue() const {
    if (!flag(3508)) return false; // (s910_t01_00705's: the lesson that announces them)
    if (!cr3Vs.lifelineGiven) return true;
    if (flag(3509)) return false; // (s910_t01_00706's: four chosen - the lesson over)
    for (const auto& [id, n] : cr3Vs.boosts)
        if (n > 0) return false;
    return true; // (the lesson goes on only with four chosen: never left without any)
}

bool GameState::giveLifelineItems(const std::vector<int>& ids, int each, int most) {
    if (ids.empty() || !lifelineItemsDue()) return false;
    for (const int id : ids) cr3Vs.boosts[id] = std::clamp(cr3Vs.boosts[id] + each, 0, most);
    cr3Vs.lifelineGiven = true;
    return true;
}

std::string GameState::save(const std::map<std::string, std::string>& extra) const {
    std::ostringstream o;
    o << "CR3-U save 1\n";
    o << "flags";
    for (size_t k = 0; k < flags.size(); ++k)
        if (flags[k]) o << ' ' << k;
    o << '\n';
    o << "party " << party[0] << ' ' << party[1] << '\n';
    o << "active " << active << ' ' << int(changeEnable) << ' ' << int(tabEnable) << ' ' << int(encountEnable) << '\n';
    o << "tabs " << tabButtons << '\n';
    for (int s = 0; s < 3; ++s) o << "pairs " << s << ' ' << partySets[s][0] << ' ' << partySets[s][1] << '\n';
    for (int id = 1; id < 300; ++id)
        if (itemCount[id]) o << "item " << id << ' ' << itemCount[id] << '\n';
    o << "oz " << oz << '\n';
    for (int c = 0; c < 9; ++c) {
        o << "chara " << c << ' ' << level[c] << ' ' << exp[c] << ' ' << mp[c];
        for (int e = 0; e < 8; ++e) o << ' ' << equip[c][e];
        for (int k = 0; k < 5; ++k) o << ' ' << seed[c][k];
        o << '\n';
    }
    for (int s = 0; s < 32; ++s) o << "sopia " << s << ' ' << int(sopiaLevel[s]) << ' ' << sopiaExp[s] << '\n';
    o << "owned " << sopiaOwned << '\n';
    o << "difficulty " << difficulty << '\n';
    o << "select " << selectDungeon << ' ' << selectLevel << ' ' << dungeonLevel << '\n'; // (the level: a dungeon's encounters' band on resuming - DAT_014bde04)
    o << "boxes " << boxes.table;
    for (int k = 0; k < 3; ++k)
        for (int n = 0; n < 10; ++n) o << ' ' << int(boxes.set[k][n]) * 1 + int(boxes.open[k][n]) * 2;
    o << '\n';
    o << "global";
    for (int v : globalWork) o << ' ' << v;
    o << '\n';
    // the offline database's (cr3Db: what the Vita's DBEmu keeps in its save) - the party, items,
    // equipment, money, genes, item sheets, presents, quests and the days' marks
    o << "cr3party";
    for (int c : cr3Party) o << ' ' << c;
    o << '\n';
    for (const auto& [id, n] : cr3Items) o << "cr3item " << id << ' ' << n << '\n';
    for (const auto& [c, a] : cr3Armour) o << "cr3armour " << c << ' ' << a << '\n';
    for (const auto& [c, a] : cr3Weapon) o << "cr3weapon " << c << ' ' << a << '\n';
    for (const auto& [c, a] : cr3Accessory) o << "cr3accessory " << c << ' ' << a << '\n';
    for (const auto& [c, a] : cr3GeneOf) o << "cr3geneof " << c << ' ' << a << '\n';
    o << "cr3geneuid " << cr3GeneUid << '\n';
    for (const Cr3Box& b : cr3Boxes)
        o << "cr3box " << b.area << ' ' << b.name << ' ' << b.kind << ' ' << b.type << ' ' << b.category << ' ' << b.id << ' ' << int(b.opened) << '\n';
    for (const auto& [id, a] : cr3Attachments) o << "cr3attach " << id << ' ' << a.first << ' ' << a.second << '\n';
    o << "cr3money " << cr3Money << ' ' << cr3Coins << ' ' << cr3CoinsSpent << ' ' << cr3GP << ' ' << cr3GPSpent << ' ' << cr3GeneStock << '\n';
    o << "cr3days " << cr3Daily << ' ' << cr3VipDays << ' ' << int(cr3VipTrial) << ' ' << cr3LastLogin << ' ' << cr3Cheer << '\n';
    auto gene = [&o](const Cr3Gene& g) {
        o << g.master << ' ' << g.exp << ' ' << int(g.locked) << ' ' << int(g.stocked) << ' ' << int(g.fresh);
        for (const auto& sl : g.slots) o << ' ' << sl[0] << ' ' << sl[1];
        for (int a : g.adds) o << ' ' << a;
        o << ' ' << g.uid;
    };
    for (const Cr3Gene& g : cr3Genes) {
        o << "cr3gene ";
        gene(g);
        o << '\n';
    }
    o << "cr3book";
    for (int id : cr3GeneBook) o << ' ' << id;
    o << '\n';
    o << "cr3seen";
    for (int id : cr3GeneSeen) o << ' ' << id;
    o << '\n';
    for (const auto& [name, p] : cr3Sheets) {
        o << "cr3sheet " << name << ' ' << p.completed << ' ' << int(p.completedNew) << ' ' << int(p.completedSeen) << ' ' << p.opened.size();
        for (size_t k = 0; k < p.opened.size(); ++k) o << ' ' << p.opened[k] << ' ' << int(k < p.mark.size() && p.mark[k]);
        o << '\n';
    }
    for (const Cr3Present& p : cr3Presents) {
        o << "cr3present " << p.item << ' ' << p.count << ' ' << p.from << ' ' << int(p.gene);
        if (p.gene) o << ' ', gene(p.geneData);
        o << '\n';
    }
    o << "cr3quests " << cr3Quests.state << ' ' << cr3Quests.endedCount << ' ' << cr3Quests.selected << '\n';
    for (const auto& [key, ids] : {std::pair<const char*, const std::set<int>*>{"cr3begun", &cr3Quests.begun}, {"cr3ended", &cr3Quests.ended}}) {
        o << key;
        for (int id : *ids) o << ' ' << id;
        o << '\n';
    }
    o << "cr3offered";
    for (int id : cr3Quests.offered) o << ' ' << id;
    o << '\n';
    const Cr3Vs& v = cr3Vs;
    o << "cr3vs " << v.score << ' ' << v.weekScore << ' ' << v.weekRewarded << ' ' << v.weekFrom << ' ' << v.mission << ' ' << v.missionTally << ' '
      << v.missionTotal << ' ' << v.missionGoal << ' ' << v.missionLevel << ' ' << v.missionType << ' ' << v.missionBoost << ' '
      << int(v.missionCleared) << ' ' << v.missionRank[0] << ' ' << v.missionRank[1] << ' ' << v.missionBest[0] << ' ' << v.missionBest[1] << ' '
      << v.missionsCleared << ' ' << v.season << ' ' << v.seasonPoints << ' ' << v.seasonCount << ' ' << int(v.seasonDrop) << ' ' << int(v.playing)
      << ' ' << int(v.rewarded) << ' ' << v.battles << ' ' << v.last[0] << ' ' << v.last[1] << ' ' << v.seasonLevel << '\n';
    o << "cr3vsboosts";
    for (const auto& [id, n] : v.boosts) o << ' ' << id << ' ' << n;
    o << '\n';
    if (v.lifelineGiven) o << "cr3vslifeline 1\n";
    o << "cr3vscleared";
    for (int id : v.cleared) o << ' ' << id;
    o << '\n';
    o << "cr3mp";
    for (const auto& [ch, mp] : cr3Mp) o << ' ' << ch << ' ' << mp;
    o << '\n';
    if (!cr3AceLevels.empty()) {
        o << "cr3aces";
        for (const auto& [id, lv] : cr3AceLevels) o << ' ' << id << ' ' << lv;
        o << '\n';
    }
    for (const auto& [key, levels] : {std::pair<const char*, const std::map<int, int>*>{"cr3lastattack", &cr3LastAttackLevel}, {"cr3finestarts", &cr3FinestArtsLevel}}) {
        if (levels->empty()) continue;
        o << key;
        for (const auto& [ch, lv] : *levels) o << ' ' << ch << ' ' << lv;
        o << '\n';
    }
    const Cr3Records& r = cr3Records;
    // (the seconds held in range before the conversion: a damaged or non-finite value written as 0 or the most)
    const long long seconds = !(r.playSeconds > 0) ? 0 : r.playSeconds >= kMostPlaySeconds ? (long long)kMostPlaySeconds : (long long)r.playSeconds;
    o << "cr3records " << seconds << ' ' << r.kills << ' ' << r.maxDamage << ' ' << r.vsMatches << ' ' << r.genesObtained << ' '
      << r.merges << ' ' << r.fusions << '\n';
    o << "cr3ngplus " << cr3NewGamePlus << '\n';
    o << "cr3newmark";
    for (const bool m : newMark) o << ' ' << (m ? 1 : 0);
    o << '\n';
    o << "cr3team " << cr3TeamLevel << ' ' << cr3ProfileValue << '\n';
    for (const auto& [k, v] : cr3Names) o << "cr3name " << k << ' ' << v << '\n'; // (the rest of the line the name)
    for (const auto& [k, v] : extra) o << k << ' ' << v << '\n';
    o << "end\n"; // (the save whole to here - read back with no area or map too)
    return o.str();
}

// A save is taken whole or not at all: read into a copy, the game changed only by a complete one -
// a file cut short (written before saves were staged, a copy or sync gone wrong) would otherwise
// leave a mix of it and the session before
bool GameState::load(const std::string& text, std::map<std::string, std::string>* extra, std::string* error) {
    GameState parsed = *this;
    std::map<std::string, std::string> found;
    if (!parsed.parse(text, &found, error)) return false;
    *this = std::move(parsed);
    if (extra)
        for (auto& [key, value] : found) (*extra)[key] = std::move(value);
    return true;
}

bool GameState::parse(const std::string& text, std::map<std::string, std::string>* extra, std::string* error) {
    std::istringstream in(text);
    std::string line;
    // (a line's \r gone: a save passed through a Windows text stream - cr3tool save-import's stdout)
    const auto getLine = [&in, &line] {
        if (!std::getline(in, line)) return false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        return true;
    };
    if (!getLine() || line != "CR3-U save 1") {
        if (error) *error = "not a CR3-U save";
        return false;
    }
    flags.clear();
    cr3Items.clear(), cr3Armour.clear(), cr3Attachments.clear(), cr3Genes.clear(), cr3GeneBook.clear(), cr3GeneSeen.clear();
    cr3Weapon.clear(), cr3Accessory.clear(), cr3GeneOf.clear(), cr3Mp.clear(), cr3GeneUid = 0;
    cr3Records = Cr3Records();
    cr3Boxes.clear();
    cr3TeamLevel = 1, cr3ProfileValue = 0, cr3NewGamePlus = 0;
    cr3Sheets.clear(), cr3Presents.clear(), cr3Quests = Cr3Quests(), cr3Vs = Cr3Vs();
    cr3AceLevels.clear(), cr3LastAttackLevel.clear(), cr3FinestArtsLevel.clear(); // (written only when held: none in the save, none)
    // (every save's gene line has its slots and adds - the uid alone is an older save's lack)
    auto readGene = [](std::istringstream& l, Cr3Gene& g) {
        int locked = 0, stocked = 0, fresh = 0;
        if (!(l >> g.master >> g.exp >> locked >> stocked >> fresh)) return false;
        g.locked = locked != 0, g.stocked = stocked != 0, g.fresh = fresh != 0;
        for (auto& sl : g.slots) l >> sl[0] >> sl[1];
        for (int& a : g.adds) l >> a;
        if (!l) return false;
        if (!(l >> g.uid)) g.uid = 0, l.clear(); // (an older save's: none)
        g.uid = std::max(g.uid, 0);
        return true;
    };
    bool located = false, ended = false;
    std::vector<std::pair<int, int>> oldWork;
    bool tabsRead = false;
    tabButtons = 0;
    for (short& n : itemCount) n = 0;
    while (getLine()) {
        std::istringstream l(line);
        std::string key;
        if (!(l >> key)) continue;
        if (key == "flags") {
            for (int n; l >> n;) // (the flag table grows to fit: past any game's, a damaged number)
                if (n < 0x10000) setFlag(n, true);
        } else if (key == "work") {
            int k = 0, v = 0;
            if (l >> k >> v && k >= 0 && k < kGlobalWork) oldWork.push_back({k, v}); // (an older save's: the same values, set after)
        } else if (key == "party") {
            l >> party[0] >> party[1];
        } else if (key == "active") {
            int e = 1, t = 1, encounters = 1;
            l >> active >> e >> t;
            if (!(l >> encounters)) encounters = 1; // saves before encounter state was kept
            active = active == 1 ? 1 : 0, changeEnable = e != 0, tabEnable = t != 0, encountEnable = encounters != 0;
        } else if (key == "tabs") {
            l >> tabButtons;
            tabsRead = true;
        } else if (key == "pairs") {
            int s = -1;
            if (l >> s && s >= 0 && s < 3) l >> partySets[s][0] >> partySets[s][1];
        } else if (key == "item") {
            int id = 0, n = 0;
            if (l >> id >> n && id > 0 && id < 300) itemCount[id] = static_cast<short>(n);
        } else if (key == "oz") {
            l >> oz;
        } else if (key == "chara") {
            int c = -1;
            if (!(l >> c) || c < 0 || c >= 9) continue;
            l >> level[c] >> exp[c] >> mp[c];
            // (far past any game's, so a damaged number can't overflow the sums it goes into; mp -1: full)
            level[c] = std::clamp(level[c], 0, 999), exp[c] = std::clamp(exp[c], 0, 99999999); // (level 200's: 39703470)
            mp[c] = std::clamp(mp[c], -1, 9999999);
            for (short& e : equip[c]) l >> e;
            for (short& k : seed[c]) l >> k;
        } else if (key == "sopia") {
            int s = -1, lv = 0, e = 0;
            if (l >> s >> lv >> e && s >= 0 && s < 32) sopiaLevel[s] = static_cast<signed char>(lv), sopiaExp[s] = std::clamp(e, 0, 99999999);
        } else if (key == "owned") {
            l >> sopiaOwned;
        } else if (key == "select") {
            l >> selectDungeon;
            if (!(l >> selectLevel)) selectLevel = 0;
            if (!(l >> dungeonLevel)) dungeonLevel = 0;
            selectDungeon = std::clamp(selectDungeon, 0, 999), selectLevel = std::clamp(selectLevel, -1, 999);
            dungeonLevel = std::clamp(dungeonLevel, 0, 999);
        } else if (key == "difficulty") {
            l >> difficulty;
            difficulty = std::clamp(difficulty, 0, 999);
        } else if (key == "boxes") {
            l >> boxes.table;
            for (int k = 0; k < 3; ++k)
                for (int n = 0; n < 10; ++n) {
                    int v = 0;
                    l >> v;
                    boxes.set[k][n] = v & 1, boxes.open[k][n] = (v & 2) != 0;
                }
        } else if (key == "global") { // (an older save's 32: the rest 0)
            for (int& v : globalWork)
                if (!(l >> v)) v = 0;
        } else if (key == "cr3party") {
            for (int& c : cr3Party) l >> c;
        } else if (key == "cr3item") {
            int id = 0, n = 0;
            if (l >> id >> n) cr3Items[id] = n;
        } else if (key == "cr3armour" || key == "cr3weapon" || key == "cr3accessory" || key == "cr3geneof") {
            int c = 0, a = 0;
            std::map<int, int>& m = key == "cr3armour" ? cr3Armour : key == "cr3weapon" ? cr3Weapon : key == "cr3accessory" ? cr3Accessory : cr3GeneOf;
            if (l >> c >> a && (&m == &cr3GeneOf || (a >= 0 && a < 100000))) m[c] = a; // (a table id: a full id is 100000 x its kind + this)
        } else if (key == "cr3box") {
            Cr3Box b;
            int opened = 0;
            if (l >> b.area >> b.name >> b.kind >> b.type >> b.category >> b.id >> opened) {
                b.opened = opened != 0;
                cr3Boxes.push_back(b);
            }
        } else if (key == "cr3geneuid") {
            l >> cr3GeneUid;
        } else if (key == "cr3attach") {
            int id = 0, m = 0, lv = 0;
            if (l >> id >> m >> lv) cr3Attachments[id] = {m, lv};
        } else if (key == "cr3money") {
            l >> cr3Money >> cr3Coins >> cr3CoinsSpent >> cr3GP >> cr3GPSpent >> cr3GeneStock;
        } else if (key == "cr3days") {
            int trial = 0;
            l >> cr3Daily >> cr3VipDays >> trial >> cr3LastLogin >> cr3Cheer;
            cr3VipTrial = trial != 0;
        } else if (key == "cr3gene") {
            Cr3Gene g;
            if (!readGene(l, g)) { // (not a gene left out - the next save would lose it: the save refused, kept as it is)
                if (error) *error = "a gene's line is damaged";
                return false;
            }
            cr3Genes.push_back(g);
        } else if (key == "cr3book") {
            for (int id; l >> id;) cr3GeneBook.insert(id);
        } else if (key == "cr3seen") {
            for (int id; l >> id;) cr3GeneSeen.insert(id);
        } else if (key == "cr3sheet") {
            std::string name;
            Cr3SheetProgress p;
            int cn = 0, cs = 0;
            size_t n = 0;
            if (!(l >> name >> p.completed >> cn >> cs >> n) || n > 10000) continue;
            p.completedNew = cn != 0, p.completedSeen = cs != 0;
            p.opened.resize(n), p.mark.resize(n);
            for (size_t k = 0; k < n; ++k) {
                int m = 0;
                l >> p.opened[k] >> m;
                p.mark[k] = m != 0;
            }
            cr3Sheets[name] = p;
        } else if (key == "cr3present") {
            Cr3Present p;
            int g = 0;
            if (!(l >> p.item >> p.count >> p.from >> g)) continue;
            p.gene = g != 0;
            if (p.gene && !readGene(l, p.geneData)) {
                if (error) *error = "a present's gene is damaged";
                return false;
            }
            cr3Presents.push_back(p);
        } else if (key == "cr3quests") {
            l >> cr3Quests.state >> cr3Quests.endedCount >> cr3Quests.selected;
        } else if (key == "cr3begun" || key == "cr3ended") {
            for (int id; l >> id;) (key == "cr3begun" ? cr3Quests.begun : cr3Quests.ended).insert(id);
        } else if (key == "cr3vs") {
            Cr3Vs& v = cr3Vs;
            int mc = 0, sd = 0, pl = 0, rw = 0;
            l >> v.score >> v.weekScore >> v.weekRewarded >> v.weekFrom >> v.mission >> v.missionTally >> v.missionTotal >> v.missionGoal >>
                v.missionLevel >> v.missionType >> v.missionBoost >> mc >> v.missionRank[0] >> v.missionRank[1] >> v.missionBest[0] >>
                v.missionBest[1] >> v.missionsCleared >> v.season >> v.seasonPoints >> v.seasonCount >> sd >> pl >> rw >> v.battles >> v.last[0] >> v.last[1];
            if (!(l >> v.seasonLevel)) v.seasonLevel = 0;
            v.missionCleared = mc != 0, v.seasonDrop = sd != 0, v.playing = pl != 0, v.rewarded = rw != 0;
        } else if (key == "cr3vsboosts") {
            for (int id, n; l >> id >> n;) cr3Vs.boosts[id] = n;
        } else if (key == "cr3vslifeline") {
            int given = 0;
            l >> given;
            cr3Vs.lifelineGiven = given != 0;
        } else if (key == "cr3vscleared") {
            for (int id; l >> id;) cr3Vs.cleared.insert(id);
        } else if (key == "cr3mp") {
            for (int ch, mp; l >> ch >> mp;) cr3Mp[ch] = mp;
        } else if (key == "cr3aces") {
            for (int id, lv; l >> id >> lv;) cr3AceLevels[id] = std::clamp(lv, 1, 999);
        } else if (key == "cr3lastattack" || key == "cr3finestarts") {
            std::map<int, int>& levels = key == "cr3lastattack" ? cr3LastAttackLevel : cr3FinestArtsLevel;
            for (int ch, lv; l >> ch >> lv;) levels[ch] = lv;
        } else if (key == "cr3name") {
            std::string k;
            l >> k;
            const size_t at = line.find(' ', line.find(k, 8));
            cr3Names[k] = at == std::string::npos ? std::string() : line.substr(at + 1);
        } else if (key == "cr3newmark") {
            for (bool& m : newMark) {
                int v = 0;
                if (l >> v) m = v != 0;
            }
        } else if (key == "cr3ngplus") {
            l >> cr3NewGamePlus;
            cr3NewGamePlus = std::clamp(cr3NewGamePlus, 0, 9999);
        } else if (key == "cr3team") {
            l >> cr3TeamLevel >> cr3ProfileValue;
            cr3TeamLevel = std::clamp(cr3TeamLevel, 1, 9999);
        } else if (key == "cr3records") {
            Cr3Records& r = cr3Records;
            long long seconds = 0;
            l >> seconds >> r.kills >> r.maxDamage >> r.vsMatches >> r.genesObtained >> r.merges >> r.fusions;
            r.playSeconds = double(std::clamp<long long>(seconds, 0, (long long)kMostPlaySeconds)); // (a damaged number: one save() can write back)
        } else if (key == "cr3offered") {
            for (int id; l >> id;) cr3Quests.offered.push_back(id);
        } else if (key == "end") {
            ended = true;
        } else {
            located = located || key == "area" || key == "map";
            if (extra) {
                std::string rest;
                std::getline(l >> std::ws, rest);
                (*extra)[key] = rest;
            }
        }
    }
    for (const auto& [k, v] : oldWork) globalWork[k] = v;
    if (!tabsRead) tabButtons = (flag(4107) ? 1u : 0u) | (flag(4106) ? 2u : 0u); // (an older save's: as MenuTabAddALL would make them)
    // (every line ends in a newline, and every save closes with "end" - an older one with its extras,
    // area first, map in the older field saves and cr3tool's imports: with that line here, nothing
    // before it was lost)
    if (text.empty() || text.back() != '\n' || (!ended && !located)) {
        if (error) *error = "the save is incomplete";
        return false;
    }
    // (the uid counter past every uid held: the next gene given never shares one - GetEquipGene's)
    cr3GeneUid = std::max(cr3GeneUid, 0); // (a damaged negative counter: from 0)
    for (const Cr3Gene& g : cr3Genes) cr3GeneUid = std::max(cr3GeneUid, g.uid);
    for (const Cr3Present& p : cr3Presents)
        if (p.gene) cr3GeneUid = std::max(cr3GeneUid, p.geneData.uid);
    itemsReady = equipReady = sopiaReady = true; // (a new game's set-up not over it)
    return true;
}

} // namespace cr3
