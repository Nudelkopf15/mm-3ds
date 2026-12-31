// Goes through the scripts of the game: looks for a way to every single instruction, provides what the script asks for on that way
// (items, quests, gold and so on), runs it the way the game does, and compares the result with what the script says.
// That covers accepting, solving and rewarding of all quests, but not walking and fighting.
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtEnumFunctions.h"
#include "Engine/Tables/QuestTable.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Tables/ItemTable.h"

#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
// The engine for MM6 and MM8 is based on an older version.
enum EvtSource { EVT_SOURCE_GLOBAL, EVT_SOURCE_MAP };
struct EvtContext { EvtSource source; int event; Pid pid; };
static void runEvent(const EvtContext &c, int first = 0) { if (c.source == EVT_SOURCE_MAP) eventProcessor(c.event, c.pid, 1, first); else { EvtInterpreter i; i.prepare(engine->_globalEventMap, c.event, c.pid, true); i.executeRegular(first); } }
static bool compareEvtVariable(Character &c, EvtVariable t, int v) { return c.CompareVariable(t, v); }
static void setEvtVariable(Character &c, EvtVariable t, int v) { c.SetVariable(t, v); }
static bool subtractEvtVariable(Character &c, EvtVariable t, int v) { return c.SubtractVariable(t, v); }
static bool isSingleCharacter(EvtTargetCharacter who) { return who < CHOOSE_ACTIVE || who == CHOOSE_PLAYER5; }
struct MapFaces { std::vector<std::pair<int, Pid>> all; };
static std::vector<std::pair<int, Pid>> facesWithEvents() {
    std::vector<std::pair<int, Pid>> result;
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) { for (size_t i = 0; i < pIndoor->faces.size(); i++) if (int id = pIndoor->faces[i].eventId) result.push_back({id, Pid(OBJECT_Face, i)}); }
    else for (size_t m = 0; m < pOutdoor->pBModels.size(); m++) for (size_t i = 0; i < pOutdoor->pBModels[m].faces.size(); i++) if (int id = pOutdoor->pBModels[m].faces[i].eventId) result.push_back({id, Pid::odmFace(m, i)});
    return result;
}

extern std::vector<std::pair<int, int>> *ctrEvtTrace; // Event and step of all that's executed.

namespace questTest {
struct Decision { const EvtInstruction *ir; bool yes; EvtTargetCharacter who; };
struct Job { EvtSource source; int event; int target; };
static std::vector<Job> jobs; static size_t at = 0; static MapId home = MAP_INVALID;
static std::map<int, Pid> triggers;
static std::set<std::pair<int, int>> covered;
static std::vector<std::pair<int, int>> trace;
static int reached = 0, impossible = 0, wrong = 0, state = 0; static EvtTargetCharacter startWho = CHOOSE_ACTIVE;
static bool goldBefore = false; static int gold = 0; static uint64_t experience[5];
static Job job;

static const EvtProgram &program(EvtSource source) { return source == EVT_SOURCE_GLOBAL ? engine->_globalEventMap : engine->_localEventMap; }
static const EvtInstruction *find(const std::vector<EvtInstruction> &list, int step) { for (const EvtInstruction &i : list) if (i.step == step) return &i; return nullptr; }
static bool isCheck(const EvtInstruction &i) { return i.opcode == EVENT_Compare || i.opcode == EVENT_CheckSkill || i.opcode == EVENT_CheckSeason || i.opcode == EVENT_IsActorKilled; }

static bool same(const Decision &a, const Decision &b) {
    if (a.ir->opcode != b.ir->opcode) return false;
    if (a.ir->opcode == EVENT_Compare) return a.ir->data.variable_descr.type == b.ir->data.variable_descr.type && a.ir->data.variable_descr.value == b.ir->data.variable_descr.value && a.who == b.who;
    return false;
}

static void ways(const std::vector<EvtInstruction> &list, int step, int target, std::vector<Decision> &way, std::set<int> &seen, EvtTargetCharacter who, std::vector<std::vector<Decision>> &result) {
    if (result.size() >= 24 || seen.size() > 300 || !seen.insert(step).second) return;
    if (step == target) { result.push_back(way); seen.erase(step); return; }
    const EvtInstruction *ir = find(list, step);
    if (ir) {
        if (ir->opcode == EVENT_ForPartyMember) who = ir->who;
        if (isCheck(*ir)) {
            for (bool yes : {false, true}) {
                Decision decision{ir, yes, who};
                bool clash = false;
                for (const Decision &d : way) if (same(d, decision) && d.yes != yes) clash = true;
                if (clash) continue;
                way.push_back(decision);
                ways(list, yes ? ir->target_step : step + 1, target, way, seen, who, result);
                way.pop_back();
            }
        } else if (ir->opcode == EVENT_Jmp) ways(list, ir->target_step, target, way, seen, who, result);
        else if (ir->opcode == EVENT_RandomGoTo) { for (int i = 0; i < ir->data.random_goto_descr.random_goto_len; i++) ways(list, ir->data.random_goto_descr.random_goto[i], target, way, seen, who, result); }
        else if (ir->opcode != EVENT_Exit) ways(list, step + 1, target, way, seen, who, result);
    }
    seen.erase(step);
}

static std::vector<Character *> characters(EvtTargetCharacter who) {
    if (isSingleCharacter(who)) { size_t slot = who == CHOOSE_PLAYER5 ? 4 : std::to_underlying(who); if (slot >= pParty->pCharacters.size()) return {}; return {&pParty->pCharacters[slot]}; }
    if (who == CHOOSE_ACTIVE && pParty->hasActiveCharacter()) return {&pParty->activeCharacter()};
    std::vector<Character *> all; for (Character &c : pParty->pCharacters) all.push_back(&c); return all;
}

static bool holds(const Decision &d) {
    const EvtInstruction &i = *d.ir;
    if (i.opcode == EVENT_Compare) { std::vector<Character *> asked = characters(d.who); if (asked.empty() && (isPartyVariable(i.data.variable_descr.type) || i.data.variable_descr.type == VAR_PlayerItemInHands)) asked = {&pParty->pCharacters[0]}; for (Character *c : asked) { if (compareEvtVariable(*c, i.data.variable_descr.type, i.data.variable_descr.value)) return true; if (isPartyVariable(i.data.variable_descr.type)) break; } return false; }
    if (i.opcode == EVENT_IsActorKilled) return Actor::isActorKilled(i.data.actor_descr.policy, i.data.actor_descr.param, i.data.actor_descr.num);
    if (i.opcode == EVENT_CheckSkill) { for (Character *c : characters(d.who)) { CombinedSkillValue v = c->getSkillValue(i.data.check_skill_descr.skill_type); if (v.level() >= i.data.check_skill_descr.skill_level && (i.data.check_skill_descr.skill_mastery == MASTERY_NONE || v.mastery() == i.data.check_skill_descr.skill_mastery)) return true; } return false; }
    return d.yes; // Seasons.
}

static void dropItem(ItemId item) {
    if (pParty->pPickedItem.itemId == item) pParty->takeHoldingItem();
    for (Character &c : pParty->pCharacters) for (int guard = 0; guard < 20; guard++) { auto entry = c.inventory.find(item); if (!entry) break; c.inventory.take(entry); }
}

static void provide(const Decision &d) { // Makes it true or false.
    if (holds(d) == d.yes) return;
    const EvtInstruction &i = *d.ir;
    if (i.opcode == EVENT_IsActorKilled) {
        for (Actor &a : pActors) a.aiState = d.yes ? Dead : a.aiState == Dead ? Standing : a.aiState;
        return;
    }
    if (i.opcode == EVENT_CheckSkill) { for (Character *c : characters(d.who)) c->pActiveSkills[i.data.check_skill_descr.skill_type] = d.yes ? CombinedSkillValue(std::max(i.data.check_skill_descr.skill_level, 1), i.data.check_skill_descr.skill_mastery == MASTERY_NONE ? MASTERY_GRANDMASTER : i.data.check_skill_descr.skill_mastery) : CombinedSkillValue::novice(); return; }
    if (i.opcode != EVENT_Compare) return;
    EvtVariable type = i.data.variable_descr.type; int value = i.data.variable_descr.value;
    switch (type) {
    case VAR_QBits_QuestsDone: pParty->_questBits.set(static_cast<QuestBit>(value), d.yes); return;
    case VAR_Award: for (Character *c : characters(d.who)) c->_achievedAwardsBits.set(static_cast<AwardId>(value), d.yes); return;
    case VAR_PlayerItemInHands:
        if (!isSingleCharacter(d.who)) dropItem(static_cast<ItemId>(value));
        else for (int guard = 0; guard < 20; guard++) { Character &c = *(characters(d.who).empty() ? &pParty->pCharacters[0] : characters(d.who)[0]); auto entry = c.inventory.find(static_cast<ItemId>(value)); if (!entry) break; c.inventory.take(entry); }
        if (d.yes && value > 0 && value <= int(ITEM_LAST_VALID)) { Item item; item.Reset(); item.itemId = static_cast<ItemId>(value); item.flags = ITEM_IDENTIFIED;
            for (Character *c : characters(d.who)) { if (auto pos = c->inventory.findSpace(item)) { c->inventory.add(*pos, item); return; } }
            Character *c = (characters(d.who).empty() ? &pParty->pCharacters[0] : characters(d.who)[0]); for (int n = 0; n < 60 && !c->inventory.findSpace(item); n++) { auto entries = c->inventory.entries(); bool any = false; for (InventoryEntry e : entries) { c->inventory.take(e); any = true; break; } if (!any) break; }
            if (auto pos = c->inventory.findSpace(item)) c->inventory.add(*pos, item); }
        return;
    case VAR_FixedGold: pParty->SetGold(d.yes ? value + 1000 : std::max(0, value - 1)); return;
    case VAR_FixedFood: pParty->SetFood(d.yes ? value + 5 : std::max(0, value - 1)); return;
    case VAR_Class: for (Character *c : characters(d.who)) c->classType = static_cast<Class>(d.yes ? value : isMm8() ? (value == 4 ? 8 : 4) : value ? value - 1 : 1); return;
    case VAR_BaseLevel: for (Character *c : characters(d.who)) c->uLevel = d.yes ? value : std::max(1, value - 1); return;
    default: break;
    }
    if (type >= VAR_Counter1 && type <= VAR_Counter10) {
        Duration needed = Duration::fromHours(value + 1);
        if (pParty->GetPlayingTime() - Time() < needed + needed) pParty->GetPlayingTime() += needed + needed;
        pParty->PartyTimes.CounterEventValues[std::to_underlying(type) - std::to_underlying(VAR_Counter1)] = d.yes ? pParty->GetPlayingTime() - needed : pParty->GetPlayingTime();
        return;
    }
    if (type >= VAR_StaffSkill && type <= VAR_LearningSkill && !d.yes) { for (Character *c : characters(d.who)) setEvtVariable(*c, type, 0); return; }
    for (Character *c : characters(d.who)) { if (d.yes) setEvtVariable(*c, type, value); else if (type >= VAR_MapPersistentVariable_0 && type <= VAR_MapPersistentDecorVariable_24) setEvtVariable(*c, type, 0); else (void)subtractEvtVariable(*c, type, value); }
}

static int from = 0, until = 100000;
static void plan(EvtSource source, const std::set<int> &ids) {
    jobs.clear(); at = 0; covered.clear(); reached = impossible = wrong = 0; state = 0; home = engine->_currentLoadedMapId;
    for (int id : ids) if (id >= from && id <= until && program(source).hasEvent(id)) for (const EvtInstruction &i : program(source).function(id))
        if (!isCheck(i) && i.opcode != EVENT_Exit && i.opcode != EVENT_Jmp && i.opcode != EVENT_ForPartyMember && i.opcode != EVENT_RandomGoTo && i.opcode != EVENT_EndCanShowDialogItem && i.opcode != EVENT_OnCanShowDialogItemCmp && i.opcode != EVENT_SetCanShowDialogItem
            && i.opcode != EVENT_OnTimer && i.opcode != EVENT_OnLongTimer && i.opcode != EVENT_OnMapReload && i.opcode != EVENT_OnMapLeave) jobs.push_back({source, id, i.step});
    printf("Wege: %d Ereignisse, %d Anweisungen\n", int(ids.size()), int(jobs.size())); fflush(stdout);
}

static bool busy() { return at < jobs.size() || state; }

static const char *name(const EvtInstruction &i) { static std::string s; s = i.toString(); return s.c_str(); }

static void verify() { // Compares with what the executed instructions say.
    const std::vector<EvtInstruction> &list = program(job.source).function(job.event);
    std::map<int, bool> bits; std::map<std::pair<int, int>, bool> awards; std::map<int, int> items; int64_t goldDiff = 0; bool goldKnown = true, expKnown = true; int64_t exp[8] = {}; EvtTargetCharacter who = startWho;
    for (auto [event, step] : trace) {
        if (event != job.event) { goldKnown = expKnown = false; continue; }
        const EvtInstruction *i = find(list, step);
        if (!i) continue;
        covered.insert({event, step});
        if (i->opcode == EVENT_ForPartyMember) who = i->who;
        if (i->opcode != EVENT_Add && i->opcode != EVENT_Subtract && i->opcode != EVENT_Set) continue;
        int value = i->data.variable_descr.value; bool give = i->opcode != EVENT_Subtract;
        switch (i->data.variable_descr.type) {
        case VAR_QBits_QuestsDone: bits[value] = give; break;
        case VAR_Award: if (who != CHOOSE_RANDOM) for (Character *c : characters(who)) awards[{c->characterIndex(), value}] = give; break;
        case VAR_FixedGold: if (i->opcode == EVENT_Set) goldKnown = false; goldDiff += int64_t(give ? value : -value) * std::max<int>(1, who == CHOOSE_RANDOM ? 1 : characters(who).size()); break;
        case VAR_RandomGold: goldKnown = false; break;
        case VAR_Experience: if (i->opcode == EVENT_Set || who == CHOOSE_RANDOM) expKnown = false; else for (Character *c : characters(who)) exp[c->characterIndex()] += give ? value : -value; break;
        case VAR_PlayerItemInHands: items[value] += give ? 1 : -1; break;
        default: break;
        }
    }
    auto complain = [&](const std::string &what) { wrong++; printf("FALSCH %s %d Schritt %d: %s\n", job.source == EVT_SOURCE_GLOBAL ? "global" : "Karte", job.event, job.target, what.c_str()); };
    for (auto [bit, on] : bits) if (pParty->_questBits[static_cast<QuestBit>(bit)] != on) complain(fmt::format("Quest {} ist {}", bit, on ? "aus" : "an"));
    for (auto [key, on] : awards) if (pParty->pCharacters[key.first]._achievedAwardsBits[static_cast<AwardId>(key.second)] != on) complain(fmt::format("Auszeichnung {} bei {}", key.second, key.first));
    if (goldKnown && goldDiff != pParty->GetGold() - gold) complain(fmt::format("Gold {} statt {}", pParty->GetGold() - gold, goldDiff));
    if (expKnown) for (int c = 0; c < int(pParty->pCharacters.size()); c++) if (exp[c] != int64_t(pParty->pCharacters[c].experience) - int64_t(experience[c])) complain(fmt::format("Erfahrung {} statt {} bei {}", int64_t(pParty->pCharacters[c].experience) - int64_t(experience[c]), exp[c], c));
    for (auto [item, count] : items) { bool there = pParty->pPickedItem.itemId == static_cast<ItemId>(item); for (Character &c : pParty->pCharacters) if (c.inventory.find(static_cast<ItemId>(item))) there = true; if (count > 0 && !there) complain(fmt::format("Gegenstand {} fehlt", item)); }
    if (covered.contains({job.event, job.target})) reached++;
    else { impossible++; const EvtInstruction *i = find(list, job.target); printf("NICHT ERREICHT %d Schritt %d: %s\n", job.event, job.target, i ? name(*i) : "?");
        static int shown = -1; if (shown != job.event) { shown = job.event; printf("--- Skript %d\n", job.event); for (const EvtInstruction &k : list) printf("    %.110s\n", name(k)); printf("--- Weg:"); for (auto [e, st] : trace) printf(" %d.%d", e, st); printf("\n"); } }
    fflush(stdout);
}

static bool run(u64 now, u64 &next) {
    if (!busy()) return false;
    next = now + 60 * CPU_TICKS_PER_MSEC;
    if (state == 1) { verify(); state = 0; ctrEvtTrace = nullptr; }
    if (current_screen_type != SCREEN_GAME) { engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0); return true; }
    if (engine->_currentLoadedMapId != home) { startMapTransition(MapDestination(home, MAP_START_POINT_PARTY)); next = now + 800 * CPU_TICKS_PER_MSEC; return true; }
    while (at < jobs.size() && covered.contains({jobs[at].event, jobs[at].target})) { at++; reached++; }
    if (at >= jobs.size()) { printf("Wege fertig: %d erreicht, %d nicht, %d falsch\n", reached, impossible, wrong); fflush(stdout); return true; }
    job = jobs[at++]; if (job.source == EVT_SOURCE_GLOBAL) { if (const EvtInstruction *k = find(program(job.source).function(job.event), job.target)) printf(" J %d.%d %.80s\n", job.event, job.target, name(*k)); fflush(stdout); }
    if (pParty->pPickedItem.itemId != ITEM_NULL) pParty->takeHoldingItem();
    pParty->SetGold(60000);
    for (Character &c : pParty->pCharacters) { c.experience = 500000; c.health = 300; c.conditions.resetAll(); c.timeToRecovery = 0_ticks; }
    pParty->setActiveCharacterIndex(0);
    startWho = CHOOSE_ACTIVE;
    const std::vector<EvtInstruction> &list = program(job.source).function(job.event);
    int first = 0;
    for (const EvtInstruction &i : list) if (i.step < job.target && (i.opcode == EVENT_OnTimer || i.opcode == EVENT_OnLongTimer || i.opcode == EVENT_OnMapReload || i.opcode == EVENT_OnMapLeave)) first = i.step + 1;
    // If the event stops to show something, the rest of it is run right from there.
    for (const EvtInstruction &i : list) if (i.step < job.target && i.step >= first && i.opcode == EVENT_PressAnyKey) first = i.step + 1;
    std::vector<std::vector<Decision>> all; std::vector<Decision> way; std::set<int> seen;
    ways(list, first, job.target, way, seen, startWho, all);
    bool ok = false;
    for (const std::vector<Decision> &one : all) {
        for (int round = 0; round < 2 && !ok; round++) { for (const Decision &d : one) provide(d); ok = std::ranges::all_of(one, [](const Decision &d) { return holds(d) == d.yes; }); }
        if (ok) break;
    }
    trace.clear(); ctrEvtTrace = &trace;
    if (job.source == EVT_SOURCE_GLOBAL) { // Talk to whoever offers this, if they live somewhere.
        for (int n = 1; n < std::ssize(pNPCStats->pNPCData) && n <= 500; n++) {
            NPCData &npc = pNPCStats->pNPCData[n]; int e = job.event;
            if (npc.house != HOUSE_INVALID && npc.house != HOUSE_THRONEROOM_WIN_GOOD && npc.house != HOUSE_THRONEROOM_WIN_EVIL && (npc.dialogue_1_evt_id == e || npc.dialogue_2_evt_id == e || npc.dialogue_3_evt_id == e || npc.dialogue_4_evt_id == e || npc.dialogue_5_evt_id == e || npc.dialogue_6_evt_id == e)) { if (enterHouse(npc.house)) createHouseUI(npc.house); break; }
        }
    }
    gold = pParty->GetGold(); for (int c = 0; c < int(pParty->pCharacters.size()); c++) experience[c] = pParty->pCharacters[c].experience;
    Pid pid; if (auto pos = triggers.find(job.event); job.source == EVT_SOURCE_MAP && pos != triggers.end()) pid = pos->second;
    runEvent(EvtContext(job.source, job.event, pid), first);
    state = 1;
    verify(); state = 0; ctrEvtTrace = nullptr; // Right away, before anything else happens.
    if (at >= jobs.size()) printf("Wege fertig: %d erreicht, %d nicht, %d falsch\n", reached, impossible, wrong);
    if (at % 100 == 0) { printf(" %d von %d\n", int(at), int(jobs.size())); fflush(stdout); }
    return true;
}
} // namespace questTest
