#include <random>
#include "Engine/Objects/Mm6Ids.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Data/HouseEnumFunctions.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "Utility/GameVariant.h"
#include "Engine/Evt/EvtEnumFunctions.h"
#include "Engine/Objects/Mm8Roster.h"
#include "GUI/UI/UIGame.h"
#include "CtrTexture.h"
#include <new>
#include "CtrDisk.h"
// The game itself.
#include "../src/CtrSprites.h"
#include <3ds.h>
#include <cstring>
#include <malloc.h>
#include <sys/stat.h>
#include <unistd.h>
#include "Engine/Graphics/Vis.h"
#include <cstdio>
#include <string>
#include "../src/CtrAudio.h"
#include "../src/CtrProfile.h"
#include "../src/CtrLog.h"
#include <unistd.h>
#include "../src/CtrRenderer.h"
#include "../src/CtrGuide.h"
#include "Engine/EngineGlobals.h"
#include "Media/Audio/AudioPlayer.h"
#include "Application/Startup/GameStarter.h"
#include "Engine/Engine.h"
#include "Engine/Party.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/GUIMessageQueue.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Chest.h"
#include "Engine/AssetsManager.h"
#include "GUI/GUIFont.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Spells/Mm6Spells.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Tables/DecorationTable.h"
#include "Media/Audio/SoundList.h"
#include "Media/Audio/SoundInfo.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/ObjectList.h"
#include "Engine/Tables/TileTable.h"
#include "Engine/mm7_data.h"
#include "Io/Mouse.h"
#include "GUI/GUIProgressBar.h"
#include "Engine/SaveLoad.h"
#include "Engine/Graphics/Outdoor.h"
#include <algorithm>
#include <set>
#include "Engine/Evt/Processor.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Objects/Decoration.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/UIGameOver.h"
#include "Arcomage/Arcomage.h"
#include "../src/CtrPlatform.h"
#include <3ds/allocator/mappable.h>
#include <3ds/env.h>
#include <fmt/format.h>
extern "C" {
extern char *fake_heap_start, *fake_heap_end;
extern u32 __ctru_heap, __ctru_linear_heap, __ctru_heap_size, __ctru_linear_heap_size;
u32 __stacksize__ = 1024 * 1024;

// The installed version gets more memory than the one from the Homebrew Launcher. Everything small takes about 10 MB, the rest is for maps and pictures.
static u32 memoryMost = 0, memoryUsed = 0;
void __system_allocateHeaps(void) {
    Handle limits = 0; s64 most = 0, used = 0; ResourceLimitType type = RESLIMIT_COMMIT;
    if (R_FAILED(svcGetResourceLimit(&limits, CUR_PROCESS_HANDLE))) svcBreak(USERBREAK_PANIC);
    svcGetResourceLimitLimitValues(&most, limits, &type, 1);
    svcGetResourceLimitCurrentValues(&used, limits, &type, 1);
    svcCloseHandle(limits);
    u32 free = u32(most - used) & ~0xFFF, mb = 1 << 20;
    memoryMost = most; memoryUsed = used;
    __ctru_linear_heap_size = std::max(free > 22 * mb ? free - 22 * mb : 0, free / 2) & ~0xFFF; // Large blocks go there, too, see CtrMemory.cpp.
    __ctru_heap_size = std::min<u32>(free - __ctru_linear_heap_size, OS_HEAP_AREA_END - OS_HEAP_AREA_BEGIN);
    if (R_FAILED(svcControlMemory(&__ctru_heap, OS_HEAP_AREA_BEGIN, 0, __ctru_heap_size, MEMOP_ALLOC, MEMPERM_READWRITE))) svcBreak(USERBREAK_PANIC);
    // Has to be in one piece, so take a bit less if there's no such gap.
    while (R_FAILED(svcControlMemory(&__ctru_linear_heap, 0, 0, __ctru_linear_heap_size, MEMOP_ALLOC_LINEAR, MEMPERM_READWRITE))) {
        if (__ctru_linear_heap_size < 20 * mb) svcBreak(USERBREAK_PANIC);
        __ctru_linear_heap_size -= mb;
    }
    mappableInit(OS_MAP_AREA_BEGIN, OS_MAP_AREA_END);
    fake_heap_start = (char *)__ctru_heap;
    fake_heap_end = fake_heap_start + __ctru_heap_size;
}
}

static bool tourFile = false, withMovies = false; static std::vector<std::string> tour; static size_t tourStop = 0; static u64 tourNext = 0; static int tourTurn = 0;

static u64 walkUntil = 0; static int walkFrames = 0, walkSlow[3] = {}; // See `lauf`.
extern "C" void ctrReserveState(size_t *, size_t *);
extern "C" void ctrMemoryStarted();
// see below
static int whirl = 0;
static void statistics() {
    if (GetCurrentMenuID() == MENU_MAIN || uGameState == GAME_STATE_PLAYING && current_screen_type == SCREEN_GAME) ctrMemoryStarted();
    static double gpu = 0, processing = 0; gpu += C3D_GetDrawingTime(); processing += C3D_GetProcessingTime();
    static int frames = 0; static u64 last = svcGetSystemTick(), before = last, longest = 0; static int slow = 0;
    // Measures the same view several times, each time without some part of it. The first period of each is skipped, it has a bit of the one before.
    static int step = -1, periods = 0, sampled = 0; static constexpr int order[] = {0, 5, 1, 3, 0}; static const char *const names[] = {"normal", "ohne Welt", "kleine Flaeche", "ohne Figuren", "ohne unten", "Figuren wie frueher"};
    if (std::exchange(CtrRenderer::probeStart, 0) && step < 0) { step = 0; periods = 0; frames = sampled = 0; gpu = processing = 0; last = svcGetSystemTick(); for (CtrProfile *p = CtrProfile::all; p; p = p->next) p->ticks = 0; printf("MESSUNG Anfang\n"); }
    if (whirl && uGameState == GAME_STATE_PLAYING && !pActors.empty() && current_screen_type == SCREEN_GAME && !pGameLoadingUI_ProgressBar->IsActive()) { static int n = 0; if (++n % 40 == 0) { const Actor &a = pActors[n / 40 * 7 % pActors.size()]; if (a.aiState != Removed && a.aiState != Disabled) { pParty->pos = a.pos + Vec3f(0, 0, 20); pParty->velocity = {}; } } pParty->_viewYaw = (pParty->_viewYaw + 23) & 2047; for (Character &c : pParty->pCharacters) { c.health = std::max(c.health, 200); c.conditions.resetAll(); } }
    frames++;
    if (u64 t = svcGetSystemTick(); true) { if (t - before > 250 * CPU_TICKS_PER_MSEC) { printf("LUECKE %.0f ms", (t - before) / CPU_TICKS_PER_MSEC); if (t - before > 1000 * CPU_TICKS_PER_MSEC) for (CtrProfile *p = CtrProfile::all; p; p = p->next) if (p->ticks > 40 * CPU_TICKS_PER_MSEC) printf(" %s %.0f", p->name, p->ticks / CPU_TICKS_PER_MSEC); printf("\n"); } longest = std::max(longest, t - before); slow += t - before > 40 * CPU_TICKS_PER_MSEC; before = t; }
    if (walkUntil) {
        static u64 was = 0; static std::map<CtrProfile *, u64> parts; const u64 t = svcGetSystemTick(); const double took = was ? (t - was) / CPU_TICKS_PER_MSEC : 0; was = t;
        walkFrames++; walkSlow[0] += took > 20; walkSlow[1] += took > 34; walkSlow[2] += took > 60;
        std::string why; for (CtrProfile *p = CtrProfile::all; p; p = p->next) { u64 &old = parts[p]; if (p->ticks >= old && (p->ticks - old) > 0.6 * CPU_TICKS_PER_MSEC) why += fmt::format(" {} {:.1f}", p->name, (p->ticks - old) / CPU_TICKS_PER_MSEC); old = p->ticks; }
        if (took > 20) printf("STOCKT %.0f ms:%s\n", took, why.c_str());
    }
    // In test versions everything is recorded, not only while it can be seen. Asking for the time that often takes time as well, so only every seventh picture (nothing else has that rhythm) is looked at closely.
    sampled += CtrProfile::enabled; CtrProfile::enabled = walkUntil || step >= 0 || frames % 7 == 0 || uGameState != GAME_STATE_PLAYING;
    u64 now = svcGetSystemTick(); double ms = (now - last) / CPU_TICKS_PER_MSEC;
    if (ms < 2000) return;
    double fps = frames * 1000 / ms, waited = 0; CtrRenderer *r = dynamic_cast<CtrRenderer *>(render);
    std::string line;
    for (CtrProfile *p = CtrProfile::all; p; p = p->next) {
        double part = p->ticks / CPU_TICKS_PER_MSEC / std::max(1, sampled); p->ticks = 0; char b[48];
        if (!strcmp(p->name, "Warten")) { waited += part; continue; }
        if (part >= 0.05) { snprintf(b, sizeof b, " %s %.1f", p->name, part); line += b; }
    }
    if (tourFile) { extern int ctrMovieFrames; if (int n = std::exchange(ctrMovieFrames, 0)) line += fmt::format(" BILDER {} in {:.0f} ms", n, ms); static CtrDisk before; line += fmt::format(" SD {}x {} KB", (ctrDisk.reads - before.reads) , (ctrDisk.bytes - before.bytes) / 1024); before = ctrDisk; size_t a, b; ctrReserveState(&a, &b); if (a || b) line += fmt::format(" RESERVE {} {}", a, b); } if (pMapTable && uGameState == GAME_STATE_PLAYING && engine->_currentLoadedMapId != MAP_INVALID) line += fmt::format(" Karte {} mit {} Schirm {}", pMapTable->pInfos[engine->_currentLoadedMapId].fileName, pActors.size(), int(current_screen_type)); line += fmt::format(" Musik Kern {} aus {}", ctrAudioStats().musicCore, ctrAudioStats().underruns); char most[48]; snprintf(most, sizeof most, " | laengstes %.0f ms, %d ueber 40", longest / CPU_TICKS_PER_MSEC, slow); line += most; longest = 0; slow = 0;
    double heap = mallinfo().uordblks / 1048576.0, linear = linearSpaceFree() / 1048576.0;
    printf("%5.1f FPS, CPU %.1f ms, GPU %.1f ms, Heap %.1f MB, Texturen %.1f MB (%d, %d raus), linear frei %.1f, %d Dreiecke, %d Befehle |%s\n", fps, ms / frames - waited, gpu / frames,
           heap, CtrTexture::totalBytes / 1048576.0, CtrTexture::totalCount, r ? r->evicted : 0, linear, r ? r->world.triangles : 0, r ? r->world.batches : 0, line.c_str());
    if (r) snprintf(CtrRenderer::overlay, sizeof CtrRenderer::overlay, "FPS\n%.0f\n%s\nCPU\n%.0f\n\nGPU\n%.0f\n\nHeap\n%.1f\n\nVRAM\n%.1f\n/%.0f", fps, tourStop ? tour.empty() ? "" : tour[tourStop - 1].substr(0, 6).c_str() : "", ms / frames - waited, C3D_GetDrawingTime(), heap, linear, __ctru_linear_heap_size / 1048576.0);
    if (step >= 0) {
        printf("MESSUNG %s%s: %.1f FPS, CPU %.1f, GPU %.2f, Verarbeitung %.2f\n", names[order[step]], periods ? "" : " (Uebergang)", fps, ms / frames - waited, gpu / frames, processing / frames);
        if (++periods == 2) { periods = 0; if (++step == int(std::size(order))) { step = -1; printf("MESSUNG Ende\n"); fflush(stdout); } }
        CtrRenderer::probe = step < 0 ? 0 : order[step];
        snprintf(CtrRenderer::overlay, sizeof CtrRenderer::overlay, step < 0 ? "Fertig" : "Mess-\nung\n%d/%d", step + 1, int(std::size(order)));
    }
    gpu = processing = 0; sampled = 0;
    static int lines = 0; if (tourFile || ++lines % 5 == 0) fflush(stdout); // Writing takes a while, so not too often.
    last = svcGetSystemTick(); frames = 0;
}

// Fight tests.
static int sinceCast = 1000, shots = 0;
static int wantTarget = -1;
static int fightLeft = 0, fightTarget = 0, fightSpell = 0; static char fightKind = 0; static bool heal = true;
static void spawn(int id, float distance, float side) {
    if (id > int(std::to_underlying(MONSTER_LAST)) || pMonsterStats->infos[static_cast<MonsterId>(id)].name.empty() || pMonsterList->monsters[static_cast<MonsterId>(id)].spriteNames[ANIM_Standing].empty()) return; // The other games have fewer.
    Actor *a = AllocateActor(); if (!a) { printf("Kein Platz fuer Gegner\n"); return; }
    MonsterId monster = static_cast<MonsterId>(id); float yaw = pParty->_viewYaw * float(M_PI) / 1024;
    a->attributes |= ACTOR_AGGRESSOR; a->hp = pMonsterStats->infos[monster].hp; a->monsterInfo = pMonsterStats->infos[monster]; a->monsterId = monster;
    a->radius = pMonsterList->monsters[monster].monsterRadius; a->height = pMonsterList->monsters[monster].monsterHeight; a->moveSpeed = pMonsterList->monsters[monster].movementSpeed;
    a->pos = a->initialPosition = pParty->pos + Vec3f(std::cos(yaw) * distance - std::sin(yaw) * side, std::sin(yaw) * distance + std::cos(yaw) * side, 30);
    a->sectorId = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->GetSector(a->pos) : 0;
    a->PrepareSprites(0); a->monsterInfo.hostilityType = HOSTILITY_LONG; a->hostilityGroup = monsterTypeForMonsterId(monster);
    a->group = 0; a->currentActionTime = 0_ticks; a->aiState = Standing; a->currentActionLength = 0_ticks; a->UpdateAnimation();
    fightTarget = a->id;
}
static bool alive(int id) { return id < int(pActors.size()) && pActors[id].hp > 0 && pActors[id].aiState != Dead && pActors[id].aiState != Removed; }
static bool fight() { // Every 400 ms. False if done.
    if (fightLeft-- <= 0) { if (pParty->bTurnBasedModeOn) { pParty->bTurnBasedModeOn = false; pTurnEngine->End(true); } return false; }
    for (Character &c : pParty->pCharacters) { if (heal) { c.health = c.GetMaxHealth(); c.mana = 500; c.timeToRecovery = 0_ticks; } }
    mouse->setPosition({238, 170 + fightLeft % 4 * 15}); // Pointing at monsters used to fill up the memory.
    if (!alive(fightTarget)) { spawn(fightKind == 'z' ? 25 : 73 + fightLeft % 3, 500, fightLeft % 5 * 60 - 120); return true; }
    if (fightKind == 'z') {
        if (fightLeft % 2) return true;
        CastSpellInfoHelpers::cancelSpellCastInProgress();
        if (current_screen_type != SCREEN_GAME) { printf("Fenster %d\n", int(current_screen_type)); engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0); return true; }
        if (fightSpell >= 99) fightLeft = 0;
        if (fightSpell < 99) { fightSpell++; if (isMm6() && fightSpell == 96) fightSpell++; /* Sacrifice, MM6 has no such spell. */ sinceCast = 0; pParty->setActiveCharacterIndex(fightSpell % pParty->pCharacters.size()); printf("Zauber %d\n", fightSpell); fflush(stdout);
            pushSpellOrRangedAttack(static_cast<SpellId>(fightSpell), fightSpell % pParty->pCharacters.size(), CombinedSkillValue(10, MASTERY_GRANDMASTER), ON_CAST_CastViaQuickSpell, Pid(OBJECT_Actor, fightTarget)); }
    } else engine->_messageQueue->addMessageCurrentFrame(UIMSG_Attack, 0, 0);
    return true;
}

// The same for MM6, which has other classes, skills & items.
#include "Engine/Objects/Mm6CharacterRules.h"
static void prepareMm6Party(int level) {
    const int skill = level >= 50 ? 12 : 8;
    const bool top = level >= 50;
    static constexpr int classes[4] = {11, 14, 5, 8}; // Hero, warrior mage, high priest, arch mage.
    for (int i = 0; i < 4; i++) {
        Character &c = pParty->pCharacters[i];
        c.classType = classFromMm6(classes[i]);
        c.uLevel = level; c.experience = uint64_t(level) * (level - 1) / 2 * 1000; c.uSkillPoints = level;
        for (int &stat : c._stats) stat = std::max(stat, 15 + level);
        auto learn = [&](Skill id) { c.pActiveSkills[id] = CombinedSkillValue(skill, top ? MASTERY_MASTER : MASTERY_EXPERT); };
        auto wear = [&](ItemSlot slot, int id) { Item item; item.itemId = static_cast<ItemId>(id); item.SetIdentified(); if (c.inventory.entry(slot)) c.inventory.take(c.inventory.entry(slot)); c.inventory.tryEquip(slot, item); }; // Weapons and armor have the same numbers in both games.
        for (Skill id : {SKILL_BOW, SKILL_ITEM_ID, SKILL_REPAIR, SKILL_BODYBUILDING, SKILL_PERCEPTION, SKILL_TRAP_DISARM, SKILL_MERCHANT, SKILL_LEARNING, SKILL_LEATHER}) learn(id);
        if (i < 2) learn(SKILL_CHAIN);
        if (i == 0) { learn(SKILL_SWORD); learn(SKILL_PLATE); learn(SKILL_SHIELD); }
        if (i == 1) learn(SKILL_DAGGER);
        if (i == 2) learn(SKILL_MACE);
        if (i >= 2) {
            learn(SKILL_MEDITATION);
            for (int school = i == 3 ? 12 : 16; school <= (i == 3 ? 15 : 18); school++) learn(static_cast<Skill>(school));
            for (int spell = i == 3 ? 1 : 45; spell <= (i == 3 ? 44 : 77); spell++) if ((spell - 1) % 11 < (top ? 11 : 7)) c.bHaveSpell[static_cast<SpellId>(spell)] = true;
            if (top) { learn(i == 3 ? SKILL_DARK : SKILL_LIGHT); for (int spell = i == 3 ? 89 : 78; spell <= (i == 3 ? 99 : 88); spell++) c.bHaveSpell[static_cast<SpellId>(spell)] = true; }
            c.uQuickSpell = i == 3 ? SPELL_FIRE_FIREBALL : SPELL_BODY_HARM;
        }
        wear(ITEM_SLOT_BOW, top ? 46 : 43);
        wear(ITEM_SLOT_ARMOUR, i == 0 ? (top ? 78 : 76) : i == 1 ? (top ? 75 : 72) : top ? 70 : 67);
        wear(ITEM_SLOT_MAIN_HAND, i == 0 ? (top ? 5 : 2) : i == 1 ? 18 : i == 2 ? (top ? 54 : 51) : 18);
        if (i == 0) wear(ITEM_SLOT_OFF_HAND, top ? 83 : 80);
        wear(ITEM_SLOT_HELMET, i == 3 ? 96 : top ? 93 : 90); wear(ITEM_SLOT_BOOTS, top ? 119 : 116); wear(ITEM_SLOT_CLOAK, top ? 109 : 106);
        c.conditions.resetAll(); c.health = c.GetMaxHealth(); c.mana = c.GetMaxMana(); c.timeToRecovery = 0_ticks;
    }
    pParty->SetGold(level * 2000, true); pParty->SetFood(14); pParty->setActiveCharacterIndex(0);
}

// MM8: everybody keeps their class and skills, just with more experience.
static void prepareMm8Party(int level) {
    const bool top = level >= 50;
    for (Character &c : pParty->pCharacters) {
        c.uLevel = level; c.experience = uint64_t(level) * (level - 1) / 2 * 1000; c.uSkillPoints = level;
        for (int &stat : c._stats) stat = std::max(stat, 15 + level);
        for (Skill id : c.pActiveSkills.indices()) if (c.pActiveSkills[id]) c.pActiveSkills[id] = CombinedSkillValue(std::max(c.pActiveSkills[id].level(), top ? 12 : 8), std::max(c.pActiveSkills[id].mastery(), top ? MASTERY_MASTER : MASTERY_EXPERT));
        for (int school = 0; school < 9; school++) if (c.pActiveSkills[static_cast<Skill>(12 + school)]) for (int spell = 0; spell < (top ? 10 : 7); spell++) c.bHaveSpell[static_cast<SpellId>(school * 11 + spell + 1)] = true;
        c.conditions.resetAll(); c.health = c.GetMaxHealth(); c.mana = c.GetMaxMana(); c.timeToRecovery = 0_ticks;
    }
    pParty->SetGold(level * 2000, true); pParty->SetFood(14); pParty->setActiveCharacterIndex(0);
}

// Test parties, for saves that can be handed out.
static void prepareParty(int level) {
    if (isMm6()) return prepareMm6Party(level);
    if (isMm8()) return prepareMm8Party(level);
    Mastery mastery = level >= 50 ? MASTERY_GRANDMASTER : level >= 30 ? MASTERY_MASTER : MASTERY_EXPERT; int skill = level >= 50 ? 12 : level >= 30 ? 8 : 5;
    static constexpr Class classes[4] = {CLASS_CHAMPION, CLASS_SPY, CLASS_PRIEST_OF_SUN, CLASS_ARCHAMGE};
    for (int i = 0; i < 4; i++) {
        Character &c = pParty->pCharacters[i];
        if (level >= 30) c.classType = classes[i];
        c.uLevel = level; c.experience = uint64_t(level) * (level - 1) / 2 * 1000; c.uSkillPoints = level;
        for (int &stat : c._stats) stat = std::max(stat, 15 + level);
        auto learn = [&](Skill id) { c.pActiveSkills[id] = CombinedSkillValue(skill, mastery); };
        learn(SKILL_BOW); learn(SKILL_ITEM_ID); learn(SKILL_REPAIR); learn(SKILL_BODYBUILDING); learn(SKILL_PERCEPTION); learn(SKILL_TRAP_DISARM); learn(SKILL_MONSTER_ID); learn(i < 2 ? SKILL_CHAIN : SKILL_LEATHER);
        if (i == 0) { learn(SKILL_SWORD); learn(SKILL_ARMSMASTER); learn(SKILL_PLATE); }
        if (i == 1) { learn(SKILL_DAGGER); learn(SKILL_STEALING); }
        int first = i == 3 ? 1 : 45, last = i == 3 ? 44 : 77; // Elements for the sorcerer, self for the cleric.
        if (i >= 2) {
            learn(SKILL_MEDITATION);
            for (int school = i == 3 ? 12 : 16; school <= (i == 3 ? 15 : 18); school++) learn(static_cast<Skill>(school));
            int perSchool = level >= 50 ? 11 : level >= 30 ? 10 : 7;
            for (int spell = first; spell <= last; spell++) if ((spell - 1) % 11 < perSchool) c.bHaveSpell[static_cast<SpellId>(spell)] = true;
            if (level >= 50) { learn(i == 3 ? SKILL_DARK : SKILL_LIGHT); for (int spell = i == 3 ? 89 : 78; spell <= (i == 3 ? 99 : 88); spell++) c.bHaveSpell[static_cast<SpellId>(spell)] = true; }
            c.uQuickSpell = i == 3 ? level >= 30 ? SPELL_FIRE_FIREBALL : SPELL_FIRE_FIRE_BOLT : level >= 30 ? SPELL_MIND_MIND_BLAST : SPELL_SPIRIT_SPIRIT_LASH;
        }
        auto wear = [&](ItemSlot slot, ItemId id) { Item item; item.itemId = id; item.SetIdentified(); if (c.inventory.entry(slot)) c.inventory.take(c.inventory.entry(slot)); c.inventory.tryEquip(slot, item); };
        wear(ITEM_SLOT_BOW, level >= 30 ? ITEM_GRIFFIN_BOW : ITEM_COMPOSITE_BOW);
        wear(ITEM_SLOT_ARMOUR, i == 0 ? ITEM_SPLENDID_PLATE_ARMOR : i == 1 ? ITEM_FINE_CHAIN_MAIL : ITEM_LEATHER_ARMOR);
        if (i == 0) wear(ITEM_SLOT_MAIN_HAND, ITEM_KEEN_LONGSWORD);
        c.conditions.resetAll(); c.health = c.GetMaxHealth(); c.mana = c.GetMaxMana(); c.timeToRecovery = 0_ticks;
    }
    pParty->SetGold(level * 2000, true); pParty->SetFood(14); pParty->setActiveCharacterIndex(0);
}

// Test: visits all maps that are listed in a file, if there is one, and turns around on each of them.
#include <map>
#include "quests.inc"
// Tries everything that can be clicked, to find crashes.
static int itemAt = 100000;
static const std::array allMm6 = {CLASS_KNIGHT, CLASS_CLERIC, CLASS_SORCERER, CLASS_PALADIN, CLASS_ARCHER, CLASS_DRUID};
/** Puts it onto the first character in place of all else and prints what changes. */
static void wear(int id) {
    static const char *names[] = {"Kraft", "Intelligenz", "Persoenlichkeit", "Ausdauer", "Zielen", "Tempo", "Glueck", "TP", "SP", "RK", "Feuer", "Luft", "Wasser", "Erde", "Geist", "Verstand", "Koerper"};
    Character &c = pParty->pCharacters[0];
    auto values = [&] { return std::array<int, 17>{c.GetActualMight(), c.GetActualIntelligence(), c.GetActualPersonality(), c.GetActualEndurance(), c.GetActualAccuracy(), c.GetActualSpeed(), c.GetActualLuck(), c.GetMaxHealth(), c.GetMaxMana(), c.GetActualAC(),
        c.GetActualResistance(ATTRIBUTE_RESIST_FIRE), c.GetActualResistance(ATTRIBUTE_RESIST_AIR), c.GetActualResistance(ATTRIBUTE_RESIST_WATER), c.GetActualResistance(ATTRIBUTE_RESIST_EARTH), c.GetActualResistance(ATTRIBUTE_RESIST_SPIRIT), c.GetActualResistance(ATTRIBUTE_RESIST_MIND), c.GetActualResistance(ATTRIBUTE_RESIST_BODY)}; };
    c.inventory.clear();
    const std::array<int, 17> before = values();
    const Duration quick = c.GetAttackRecoveryTime(false);
    Item item; item.itemId = static_cast<ItemId>(id); item.SetIdentified();
    if (id > int(ITEM_LAST_VALID) || pItemTable->items[item.itemId].name.empty() || itemSlotsForItemType(item.type()).begin() == itemSlotsForItemType(item.type()).end()) return;
    c.inventory.equip(*itemSlotsForItemType(item.type()).begin(), item);
    const std::array<int, 17> after = values();
    std::string line = fmt::format("TRAGE {} {}:", id, item.GetIdentifiedName());
    for (int i = 0; i < 17; ++i) if (after[i] != before[i]) line += fmt::format(" {}{:+}", names[i], after[i] - before[i]);
    DamageType type; bool drain; const int more = item._439DF3_get_additional_damage(&type, &drain);
    line += fmt::format(" | Schaden+{} Art {}{} Pause {} statt {}", more, int(type), drain ? " saugt" : "", c.GetAttackRecoveryTime(false).ticks(), quick.ticks());
    puts(line.c_str());
}
static int monkeyLeft = 0, houseAt = 0, houseEnd = -1; static std::vector<std::pair<int, Pid>> events; static size_t eventAt = 0; static MapId eventMap = MAP_INVALID; static u32 dice = 12345;
static int roll(int n) { dice = dice * 1103515245 + 12345; return (dice >> 16) % n; }
static void keepAlive() { for (Character &c : pParty->pCharacters) { c.health = std::max(c.health, 200); c.mana = 200; c.conditions.resetAll(); c.timeToRecovery = 0_ticks; } if (pParty->GetGold() < 5000) pParty->SetGold(50000); if (pParty->GetFood() < 5) pParty->SetFood(20); }
static bool click(bool dialogue) {
    static const std::set<UIMessageType> never = {UIMSG_Quit, UIMSG_ExitToWindows, UIMSG_StartNewGame, UIMSG_SaveGame, UIMSG_LoadGame, UIMSG_Game_OpenLoadGameDialog, UIMSG_SelectLoadSlot, UIMSG_QuickLoad, UIMSG_QuickSave, UIMSG_ChangeKeyButton, UIMSG_ShowCredits, UIMSG_PlayArcomage, UIMSG_0, UIMSG_OnTravelByFoot, UIMSG_MainMenu_ShowLoadWindow, UIMSG_MainMenu_ShowPartyCreationWnd, UIMSG_SaveLoadBtn};
    static const std::set<UIMessageType> talk = {UIMSG_SelectHouseNPCDialogueOption, UIMSG_SelectProprietorDialogueOption, UIMSG_ClickHouseNPCPortrait, UIMSG_SelectNPCDialogueOption};
    std::vector<std::pair<UIMessageType, int>> choices;
    for (GUIWindow *w : lWindowList) for (GUIButton *b : w->vButtons) if (!never.contains(b->msg) && (!dialogue || talk.contains(b->msg))) choices.push_back({b->msg, int(b->msg_param)});
    if (choices.empty()) return false;
    auto [message, param] = choices[roll(choices.size())];
    if (message == UIMSG_SelectProprietorDialogueOption && param == int(DIALOGUE_TAVERN_ARCOMAGE_RESULT)) return true;
    mouse->setPosition({roll(460) + 10, roll(330) + 10});
    printf("  Klick %d %d (Fenster %d)\n", int(message), param, int(current_screen_type)); fflush(stdout);
    engine->_messageQueue->addMessageCurrentFrame(message, param, 0);
    return true;
}
// Like a finger on the screen: covered buttons can't be hit.
static bool touch() {
    std::vector<Pointi> places; for (GUIWindow *w : lWindowList) for (GUIButton *b : w->vButtons) if (b->rect.w > 0 && b->rect.h > 0) places.push_back(b->rect.center());
    if (places.empty()) return false;
    Pointi at = roll(4) ? places[roll(places.size())] : Pointi(roll(640), roll(480));
    static const std::set<UIMessageType> never = {UIMSG_Quit, UIMSG_ExitToWindows, UIMSG_StartNewGame, UIMSG_SaveGame, UIMSG_LoadGame, UIMSG_Game_OpenLoadGameDialog, UIMSG_SelectLoadSlot, UIMSG_ChangeKeyButton, UIMSG_ShowCredits, UIMSG_PlayArcomage, UIMSG_SaveLoadBtn};
    for (GUIWindow *w : lWindowList) if (w->Contains(at.x, at.y)) {
        for (GUIButton *b : w->vButtons) if (b->Contains(at.x, at.y)) { if (never.contains(b->msg)) return true; printf("  Klick %d %d", int(b->msg), int(b->msg_param)); break; }
        break;
    }
    printf("  (%d %d) Fenster %d\n", at.x, at.y, int(current_screen_type)); fflush(stdout);
    mouse->setPosition(at); mouse->UI_OnMouseLeftClick(false);
    return true;
}

// Whether every button on the bottom screen has something behind it. Nothing gets pressed.
static void checkButtons() {
    const CtrPanelLayout layout = CtrPanel::layout();
    if (layout < LAYOUT_SAVES || layout == LAYOUT_PARTY || layout == LAYOUT_TITLE || pGUIWindow_CastTargetedSpell) return;
    const Pointi before = mouse->position();
    for (const CtrRenderer::Slab &slab : CtrRenderer::slabs()) {
        if (ctrGuide::isOffered() && slab.screen == ctrGuide::BUTTON) continue;
        const Pointi at = CtrPanel::toCanvas(slab.screen.center());
        engine->_messageQueue->clear();
        mouse->setPosition(at);
        mouse->UI_OnMouseLeftClick(false);
        if (!engine->_messageQueue->haveMessages()) printf("KNOPF TOT Seite %d Schirm %d: %s bei %d,%d\n", int(layout), int(current_screen_type), slab.label.c_str(), at.x, at.y);
        engine->_messageQueue->clear();
    }
    mouse->setPosition(before);
    fflush(stdout);
}

// Plays at random: moves around, fights, casts, talks, buys, travels, saves & loads in any order.
static int randomLeft = 0;
static bool randomPlay(u64 now) {
    if (randomLeft <= 0) return false;
    if (pGameLoadingUI_ProgressBar->IsActive() || uGameState != GAME_STATE_PLAYING) return true;
    randomLeft--; tourNext = now + (60 + roll(200)) * CPU_TICKS_PER_MSEC; keepAlive();
    if (randomLeft % 500 == 0) { printf("ZUFALL noch %d\n", randomLeft); fflush(stdout); }
    auto send = [](UIMessageType m, int a = 0) { engine->_messageQueue->addMessageCurrentFrame(m, a, 0); };
    if (current_screen_type != SCREEN_GAME) {
        if (int r = roll(100); r < 8 || !touch()) send(UIMSG_Escape, 1);
        return true;
    }
    checkButtons();
    int what = roll(100); printf("  Z %d", what); fflush(stdout);
    bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    if (what < 22) touch();
    else if (what < 34) { // Next to somebody or something.
        Vec3f to = pParty->pos; if (roll(2) && !pActors.empty()) to = pActors[roll(pActors.size())].pos; else if (!pLevelDecorations.empty()) to = pLevelDecorations[roll(pLevelDecorations.size())].vPosition;
        if (!indoor || pIndoor->GetSector(to)) { pParty->pos = to + Vec3f(0, 0, 20); pParty->uFallStartZ = pParty->pos.z; pParty->_viewYaw = roll(2048); }
    } else if (what < 48) { mouse->setPosition({roll(460) + 10, roll(330) + 10}); send(UIMSG_Attack); }
    else if (what < 56) { mouse->setPosition({roll(460) + 10, roll(330) + 10}); send(UIMSG_Game_Action); }
    else if (what < 68) { int spell = 1 + roll(99), c = roll(int(pParty->pCharacters.size())); printf(" Zauber %d", spell); const SpellId source = isMm6() ? static_cast<SpellId>(spell) : SPELL_NONE; if (isMm6()) spell = int(mm6SpellEffect(static_cast<SpellId>(spell))); pushSpellOrRangedAttack(static_cast<SpellId>(spell), c, CombinedSkillValue(10, MASTERY_GRANDMASTER), ON_CAST_CastViaQuickSpell, pActors.empty() ? Pid() : Pid(OBJECT_Actor, roll(pActors.size())), source); }
    else if (what < 74) { for (int n = roll(8); n >= 0 && pActors.size() < 450; n--) spawn(1 + roll(250), 250 + roll(900), roll(600) - 300); }
    else if (what < 80) { HouseId house = static_cast<HouseId>(1 + roll(524)); if (int(house) == 53) house = static_cast<HouseId>(52); HouseType type = houseTable[house].uType; printf(" Haus %d", int(house)); fflush(stdout);
        if (type != HOUSE_TYPE_MERCENARY_GUILD && type != HOUSE_TYPE_INVALID && !(type >= HOUSE_TYPE_ELEMENTAL_GUILD && type <= HOUSE_TYPE_MIRRORED_PATH_GUILD) && enterHouse(house)) createHouseUI(house); }
    else if (what < 87) { std::vector<std::pair<int, Pid>> all;
        for (auto [id, pid] : facesWithEvents()) all.push_back({id, pid});
        for (size_t i = 0; i < pLevelDecorations.size(); i++) if (int id = pLevelDecorations[i].uEventID) all.push_back({id, Pid(OBJECT_Decoration, i)});
        if (!all.empty()) { auto [id, pid] = all[roll(all.size())]; printf(" %s skript%d", pMapTable->pInfos[engine->_currentLoadedMapId].fileName.c_str(), id); fflush(stdout); runEvent(EvtContext(EVT_SOURCE_MAP, id, pid)); } }
    else if (what < 90) { if (pParty->bTurnBasedModeOn) { pTurnEngine->End(true); pParty->bTurnBasedModeOn = false; } else if (!pParty->bTurnBasedModeOn) { pParty->bTurnBasedModeOn = true; pTurnEngine->Start(); } }
    else if (what < 92) pParty->GetPlayingTime() += Duration::fromHours(roll(30));
    else if (what < 94 && !isMm6() && !isMm8()) { pParty->alignment = std::array{PartyAlignment::PartyAlignment_Good, PartyAlignment::PartyAlignment_Neutral, PartyAlignment::PartyAlignment_Evil}[roll(3)]; SetUserInterface(pParty->alignment); }
    else if (what < 96 && roll(3) == 0) { std::vector<MapId> maps; for (MapId m : pMapTable->pInfos.indices()) if (!pMapTable->pInfos[m].fileName.empty()) maps.push_back(m); MapId m = maps[roll(maps.size())]; printf(" nach %s", pMapTable->pInfos[m].fileName.c_str()); if (pParty->bTurnBasedModeOn) { pTurnEngine->End(true); pParty->bTurnBasedModeOn = false; } startMapTransition(MapDestination(m, MAP_START_POINT_PARTY)); tourNext = now + 1500 * CPU_TICKS_PER_MSEC; }
    else if (what < 98 && roll(3) == 0) { printf(" sichern"); if (!pParty->bTurnBasedModeOn) doSavegame("test9.mm7", "Zufall"); }
    else if (what == 98 && roll(3) == 0) { printf(" laden"); engine->_lastLoadedSaveFileName = "test9.mm7"; pGameLoadingUI_ProgressBar->Initialize(GUIProgressBar::TYPE_Fullscreen); loadGame(engine->_lastLoadedSaveFileName); uGameState = GAME_STATE_LOADING_GAME; }
    else if (what == 99 && roll(6) == 0) { printf(" tot"); for (Character &c : pParty->pCharacters) c.receiveDamage(5000, DAMAGE_PHYSICAL); tourNext = now + 3000 * CPU_TICKS_PER_MSEC; }
    printf("\n"); fflush(stdout);
    return true;
}
static bool monkey(u64 now) { // True as long as it's busy.
    extern const char *ctrAnswer; ctrAnswer = "123";
    if (pGameLoadingUI_ProgressBar->IsActive() || uGameState != GAME_STATE_PLAYING) return itemAt <= int(ITEM_LAST_VALID) || monkeyLeft || houseAt <= houseEnd || eventAt < events.size();
    if (itemAt <= int(ITEM_LAST_VALID)) { // Uses every item once, and looks at it.
        if (current_screen_type != SCREEN_GAME) { engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0); tourNext = now + 60 * CPU_TICKS_PER_MSEC; return true; }
        keepAlive();
        const ItemId id = static_cast<ItemId>(itemAt++);
        if (pItemTable->items[id].iconName.empty()) return true;
        printf(" Ding %d\n", int(id)); fflush(stdout);
        for (Character &c : pParty->pCharacters) { c.timeToRecovery = 0_ticks; c.mana = c.GetMaxMana(); }
        pParty->setActiveCharacterIndex(0);
        Item item; item.itemId = id; item.flags = ITEM_IDENTIFIED; item.potionPower = 5;
        pParty->setHoldingItem(item);
        const int who = itemAt % int(pParty->pCharacters.size());
        pParty->activeCharacter().useItem(who, true);
        if (pParty->pPickedItem.itemId != ITEM_NULL) pParty->takeHoldingItem();
        tourNext = now + 120 * CPU_TICKS_PER_MSEC;
        return true;
    }
    if (monkeyLeft > 0) {
        monkeyLeft--; keepAlive(); tourNext = now + 250 * CPU_TICKS_PER_MSEC;
        bool dialogue = current_screen_type == SCREEN_HOUSE || current_screen_type == SCREEN_NPC_DIALOGUE;
        if (roll(6) == 0 || !click(dialogue && roll(4))) engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        return true;
    }
    if (houseAt <= houseEnd || eventAt < events.size()) {
        if (current_screen_type != SCREEN_GAME) { engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0); tourNext = now + 150 * CPU_TICKS_PER_MSEC; return true; }
        keepAlive();
        if (houseAt <= houseEnd) {
            if (houseTable[static_cast<HouseId>(houseAt)].uType <= HOUSE_TYPE_ALCHEMY_SHOP && houseTable[static_cast<HouseId>(houseAt)].uType != HOUSE_TYPE_INVALID && !isShop(static_cast<HouseId>(houseAt))) { houseAt++; return true; } // The last one doesn't have a place in the lists, and nobody ever gets there.
            HouseId house = static_cast<HouseId>(houseAt++); printf(" Haus %d\n", int(house)); fflush(stdout);
            if (houseTable[house].uType >= HOUSE_TYPE_ELEMENTAL_GUILD && houseTable[house].uType <= HOUSE_TYPE_MIRRORED_PATH_GUILD) { printf("  Gilde aus MM6: %s\n", houseTable[house].name.c_str()); return true; }
            if (houseTable[house].uType != HOUSE_TYPE_MERCENARY_GUILD && houseTable[house].uType != HOUSE_TYPE_INVALID && enterHouse(house)) { /* The others are the entrances of dungeons. */ createHouseUI(house); monkeyLeft = 8; }
            tourNext = now + 300 * CPU_TICKS_PER_MSEC;
        } else {
            if (engine->_currentLoadedMapId != eventMap) { startMapTransition(MapDestination(eventMap, MAP_START_POINT_PARTY)); tourNext = now + 1500 * CPU_TICKS_PER_MSEC; return true; }
            auto [id, pid] = events[eventAt++]; printf(" Ereignis %d\n", id); fflush(stdout);
            runEvent(EvtContext(EVT_SOURCE_MAP, id, pid)); monkeyLeft = 2;
            tourNext = now + 200 * CPU_TICKS_PER_MSEC;
        }
        return true;
    }
    return false;
}
static void noMemory() { // Who asked for it: everything on the stack that looks like code.
    if (pTurnEngine && pParty) { printf("RUNDEN %d Stufe %d Schlange %d:", int(pParty->bTurnBasedModeOn), int(pTurnEngine->turn_stage), int(pTurnEngine->pQueue.size())); for (const auto &q : pTurnEngine->pQueue) printf(" %d.%d", int(q.uPackedID.type()), int(q.uPackedID.id())); printf("\nAktiv %d", pParty->hasActiveCharacter() ? int(pParty->activeCharacterIndex()) : -1); for (Character &c : pParty->pCharacters) printf(" | %d %d Klasse %d Stimme %d Gesicht %d Bild %d", int(c.CanAct()), int(c.health), int(c.classType), int(c.uVoiceID), int(c.portrait), int(c.portraitImageIndex)); printf("\n"); }
    int here; unsigned *p = reinterpret_cast<unsigned *>(&here); printf("STAPEL"); for (int i = 0, n = 0; i < 900 && n < 40; i++) if (p[i] > 0x100000 && p[i] < 0x500000 && p[i] % 4 == 0) { printf(" %x", p[i]); n++; }
    printf("\n"); fflush(stdout);
}
extern void (*ctrMemoryFailed)(size_t), (*ctrMemoryTaken)(size_t);
static void whatFailed(size_t size) {
    static bool inside = false; if (std::exchange(inside, true)) return;
    size_t big = 0, linear = 0; for (size_t n = 8 << 20; n >= 1024; n /= 2) { if (!big) if (void *p = malloc(n)) { big = n; free(p); } if (!linear) if (void *p = linearAlloc(n)) { linear = n; linearFree(p); } }
    printf("KEIN SPEICHER fuer %u: Heap %u belegt, %u frei, groesstes %u; linear %lu frei, groesstes %u; Texturen %u in %d\n", unsigned(size), unsigned(mallinfo().uordblks), unsigned(mallinfo().fordblks), unsigned(big), linearSpaceFree(), unsigned(linear), unsigned(CtrTexture::totalBytes), CtrTexture::totalCount);
    fflush(stdout); noMemory(); inside = false;
}
static int storyHeld = -1;
static void camera() { // Every new picture of the whole window, 640 x 480.
    static int n = 0; static uint32_t before = 0;
    CtrRenderer *r = dynamic_cast<CtrRenderer *>(render);
    if (!r || ++n % 100) return;
    RgbaImage image = r->ReadScreenPixels(); uint32_t sum = 0;
    for (int y = 0; y < 480; y += 8) for (int x = 0; x < 640; x += 8) sum = sum * 31 + (image[y][x].r >> 4);
    if (std::exchange(before, sum) == sum) return;
    if (FILE *f = fopen(fmt::format("{}/kamera{:04}.ppm", ctrTestFolder, n / 10).c_str(), "wb")) {
        fprintf(f, "P6 640 480 255\n"); std::vector<u8> row(640 * 480 * 3);
        for (int y = 0; y < 480; y++) for (int x = 0; x < 640; x++) { Color c = image[y][x]; u8 *o = &row[(y * 640 + x) * 3]; o[0] = c.r; o[1] = c.g; o[2] = c.b; }
        fwrite(row.data(), 1, row.size(), f); fclose(f); }
}

void ctrMissing(const char *kind, const std::string &name);
static void travel() {
    extern bool ctrPlain; if (ctrPlain) camera();
    if (storyHeld >= 0 && window_SpeakInHouse) current_npc_text = pNPCTopics[storyHeld].pText;
    if (tourFile && engine && engine->config && !withMovies) { engine->config->debug.NoIntro.setValue(true); engine->config->debug.NoLogo.setValue(true); }
    static bool full = false; if (tourFile && tour.empty()) { static int n = 0; CtrWorld::draft = !full && n++ % 12 > 1; }
    { extern bool ctrTightMemory; extern void ctrCheckBuried(); if (ctrTightMemory) { static int n = 0; ctrCheckBuried(); if (++n % 7 == 0 && CtrTexture::makeAllRoom) CtrTexture::makeAllRoom(); } }
    if (tourFile) { static int n = 0; if (++n % 600 == 0) { printf(" Balken %d Zustand %d Schirm %d\n", pGameLoadingUI_ProgressBar ? int(pGameLoadingUI_ProgressBar->IsActive()) : 9, int(uGameState), int(current_screen_type)); fflush(stdout); } }
    if (tourFile && uGameState == GAME_STATE_FINAL_WINDOW && questTest::busy()) { static int n = 0; if (++n % 20 == 0) engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0); return; }
    if (tourFile && pArcomageGame->_gameInProgress) return;
    if (tour.empty() || uGameState != GAME_STATE_PLAYING || !pMapTable || engine->_currentLoadedMapId == MAP_INVALID) return;
    if (heal) for (Character &c : pParty->pCharacters) { c.health = c.GetMaxHealth(); c.conditions.resetAll(); }
    sinceCast++;
    static int counter = 0; counter++; CtrWorld::draft = !full && current_screen_type == SCREEN_GAME && counter % 200 > 2 && (sinceCast < 9 || sinceCast > 10); // The emulator needs ages for 3D.
    if (sinceCast == 10) if (CtrRenderer *r = dynamic_cast<CtrRenderer *>(render)) {
        RgbaImage image = r->ReadScreenPixels(); char n[64]; snprintf(n, sizeof n, "%s/bild%03d.ppm", ctrTestFolder.c_str(), shots++);
        if (FILE *f = fopen(n, "wb")) { fprintf(f, "P6 320 240 255\n"); std::vector<u8> row(320 * 240 * 3); for (int y = 0; y < 240; y++) for (int x = 0; x < 320; x++) { Color c = image[y * 2][x * 2]; u8 *o = &row[(y * 320 + x) * 3]; o[0] = c.r; o[1] = c.g; o[2] = c.b; } fwrite(row.data(), 1, row.size(), f); fclose(f); }
    }
    u64 now = svcGetSystemTick();
    if (!tourNext) tourNext = now + 3000 * CPU_TICKS_PER_MSEC;
    if (now < tourNext || pGameLoadingUI_ProgressBar->IsActive()) return;
    if (tourStop && ++tourTurn < 2) { pParty->_viewYaw = (pParty->_viewYaw + 700) % 2048; tourNext = now + 1000 * CPU_TICKS_PER_MSEC; return; }
    if (questTest::busy()) { static int n = 0; if (++n % 600 == 0) { printf(" Balken %d Zustand %d Schirm %d\n", int(pGameLoadingUI_ProgressBar->IsActive()), int(uGameState), int(current_screen_type)); fflush(stdout); } }
    if (!pGameLoadingUI_ProgressBar->IsActive() && questTest::run(now, tourNext)) return;
    if (walkUntil) { // Across the land like somebody who plays, to find out where it stutters.
        if (now >= walkUntil || current_screen_type != SCREEN_GAME || uCurrentlyLoadedLevelType != LEVEL_OUTDOOR) { walkUntil = 0; printf("LAUF: %d Bilder, ueber 20 ms: %d, ueber 34: %d, ueber 60: %d\n", walkFrames, walkSlow[0], walkSlow[1], walkSlow[2]); }
        else {
            static u64 before = 0; const float dt = before && now - before < 200 * CPU_TICKS_PER_MSEC ? (now - before) / CPU_TICKS_PER_MSEC / 1000 : 0.0f; before = now;
            static float turn = 0; static u64 nextTurn = 0; static unsigned seed = 5;
            if (now >= nextTurn) { seed = seed * 1103515245 + 12345; turn = int(seed >> 16) % 3 ? 0 : (int(seed >> 20) % 2 ? 420 : -420); nextTurn = now + (600 + (seed >> 18) % 1400) * CPU_TICKS_PER_MSEC; }
            static float yaw = 0; yaw += turn * dt; if (std::abs(pParty->pos.x) > 20000 || std::abs(pParty->pos.y) > 20000) yaw = std::atan2(-pParty->pos.y, -pParty->pos.x) * 1024 / float(M_PI);
            pParty->_viewYaw = int(yaw) & 2047;
            bool water; int face; Vec3f to = pParty->pos + Vec3f(std::cos(yaw * float(M_PI) / 1024), std::sin(yaw * float(M_PI) / 1024), 0) * (700 * dt); to.z = ODM_GetFloorLevel(Vec3f(to.x, to.y, 8000), &water, &face);
            pParty->pos = to; pParty->uFallStartZ = to.z; pParty->velocity = {};
            for (Character &c : pParty->pCharacters) c.health = c.GetMaxHealth();
            return;
        }
    }
    if (randomPlay(now) || monkey(now)) return;
    if (tourStop < tour.size() && tour[tourStop].starts_with("bleib")) { tourStop++; tourNext = now + 1500 * CPU_TICKS_PER_MSEC; return; }
    if (tourStop < tour.size() && tour[tourStop].starts_with("wahl")) { // One of the answers in a dialogue.
        int n = atoi(tour[tourStop++].c_str() + 4);
        for (GUIWindow *w : lWindowList) for (GUIButton *b : w->vButtons) if (b->msg == UIMSG_SelectHouseNPCDialogueOption || b->msg == UIMSG_SelectProprietorDialogueOption || b->msg == UIMSG_ClickHouseNPCPortrait || b->msg == UIMSG_SelectNPCDialogueOption)
            if (n-- == 0) { printf("  Wahl: %s\n", b->label.c_str()); engine->_messageQueue->addMessageCurrentFrame(b->msg, b->msg_param, 0); }
        tourNext = now + 900 * CPU_TICKS_PER_MSEC; tourTurn = 3; return;
    }
    static int stuck = 0; stuck = current_screen_type != SCREEN_GAME ? stuck + 1 : 0; if (stuck && stuck % 20 == 0) printf("Fenster %d geht nicht zu, Spielzustand %d, Menue %d\n", int(current_screen_type), int(uGameState), int(GetCurrentMenuID()));
    if (wantTarget >= 0) { if (pGUIWindow_CastTargetedSpell) engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpell_TargetCharacter, wantTarget, 0); else printf("KEIN ZIELFENSTER\n"); wantTarget = -1; tourNext = now + 800 * CPU_TICKS_PER_MSEC; return; }
    static bool stay = false; if (!stay && current_screen_type != SCREEN_GAME && !(tourStop < tour.size() && (tour[tourStop].starts_with("bild") || tour[tourStop].starts_with("melde") || tour[tourStop].starts_with("tipp") || tour[tourStop].starts_with("zust") || tour[tourStop].starts_with("buffliste") || tour[tourStop].starts_with("aktiv") || tour[tourStop] == "werte" || tour[tourStop].starts_with("bleib") || tour[tourStop].starts_with("hier")))) { engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0); tourNext = now + 300 * CPU_TICKS_PER_MSEC; return; }
    if (fightLeft && fight()) { tourNext = now + 400 * CPU_TICKS_PER_MSEC; return; }
    fightLeft = 0;
    tourTurn = 0;
    if (tourStop == tour.size()) { printf("Rundreise fertig\n"); fflush(stdout); tour.clear(); return; }
    const std::string &name = tour[tourStop++];
    printf("KARTE %s\n", name.c_str()); fflush(stdout);
    if (name == "reden") { branchless_dialogue_str = "Good day to you, strangers!"; startBranchlessDialogue(0, 0, EVENT_Invalid); tourNext = now + 25000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; } // Somebody outdoors who has nothing to ask.
    if (name.starts_with("buch")) { for (Character &c : pParty->pCharacters) c.timeToRecovery = 0_ticks; pParty->setActiveCharacterIndex(atoi(name.c_str() + 4)); engine->_messageQueue->addMessageCurrentFrame(UIMSG_SpellBookWindow, 0, 0); tourNext = now + 25000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("messung")) { whirl = atoi(name.c_str() + 7); CtrRenderer::probeStart = whirl; tourNext = now + 21000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; } // Among all of the monsters, turning.
    if (name.starts_with("heuern")) { // Hires somebody in that house: heuern<house>,<how many live there>. Without a number, tells which houses lead somewhere else.
        int id = 0, many = 1; sscanf(name.c_str() + 6, "%d,%d", &id, &many);
        if (!id) { for (HouseId h : houseTable.indices()) if (houseTable[h].uExitPicID) printf("AUSGANG %d %s, Quest %d\n", int(h), houseTable[h].name.c_str(), int(int16_t(std::to_underlying(houseTable[h]._quest_bit)))); fflush(stdout); tourTurn = 3; return; }
        for (NPCData &one : pParty->pHirelings) one = NPCData();
        pParty->SetGold(100000);
        const HouseId house = static_cast<HouseId>(id);
        for (int i = 1; i < pNPCStats->uNumNewNPCs; i++) { NPCData &one = pNPCStats->pNPCData[i]; if (one.house == house) one.house = HOUSE_INVALID; }
        for (int i = 1; i < pNPCStats->uNumNewNPCs && many; i++) { NPCData &one = pNPCStats->pNPCData[i]; if (one.canJoin && one.profession != NpcProfession(0) && !one.Hired() && !one.name.empty()) { one.house = house; many--; } }
        if (enterHouse(house)) createHouseUI(house);
        if (houseNpcs.size() > 1) updateHouseNPCTopics(0);
        printf("HEUERN %s, Leute %d\n", houseTable[house].name.c_str(), int(houseNpcs.size())); fflush(stdout);
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectHouseNPCDialogueOption, std::to_underlying(DIALOGUE_13_hiring_related), 0);
        engine->_messageQueue->addMessageNextFrame(UIMSG_SelectHouseNPCDialogueOption, std::to_underlying(DIALOGUE_HIRE_FIRE), 0);
        tourNext = now + 2000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return;
    }
    if (name == "wohnt") { printf("BLEIBT Schirm %d, Leute %d, bei %d, Begleiter '%s', Zustand %d\n", int(current_screen_type), int(houseNpcs.size()), currentHouseNpc, pParty->pHirelings[0].name.c_str(), int(uGameState)); fflush(stdout); tourTurn = 3; return; }
    if (name.starts_with("dreh")) { pParty->_viewYaw = atoi(name.c_str() + 4); tourTurn = 3; return; }
    if (name == "bogen") { Item item; item.itemId = ITEM_COMPOSITE_BOW; item.SetIdentified(); pParty->setHoldingItem(item, {0, 0}); mouse->setPosition({150, 100}); tourTurn = 3; return; }
    if (name.starts_with("karten")) { extern bool ctrArcomageAuto; ctrArcomageAuto = true; HouseId house = name.size() > 6 ? static_cast<HouseId>(atoi(name.c_str() + 6)) : HOUSE_TAVERN_HARMONDALE; Item deck; deck.itemId = ITEM_QUEST_ARCOMAGE_DECK; deck.SetIdentified(); pParty->pCharacters[0].inventory.tryAdd(deck); if (enterHouse(house)) createHouseUI(house); engine->_messageQueue->addMessageNextFrame(UIMSG_PlayArcomage, 0, 0); tourNext = now + 3000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "gilden") { for (Character &c : pParty->pCharacters) for (int i = int(AWARD_FIRST); i <= int(AWARD_LAST); i++) c._achievedAwardsBits.set(static_cast<AwardId>(i)); tourTurn = 3; return; }
    if (name == "schwach") { for (Character &c : pParty->pCharacters) { c.uLevel = 3; c.experience = 500000; } tourTurn = 3; return; }
    if (name.starts_with("truhe")) { printf("  Truhe %d\n", int(Chest::open(atoi(name.c_str() + 5), Pid()))); tourNext = now + 700 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "texte") { // Which ones don't fit on the top screen.
        auto check = [](const char *kind, int i, const std::string &text) { if (text.empty()) return; int a = assets->pFontArrus->CalcTextHeight(text, pViewport.w, 12) + 7, b = assets->pFontCreate->CalcTextHeight(text, pViewport.w, 12) + 7; if (a > 265) printf("LANG %s %d: %d, klein %d\n", kind, i, a, b); };
        for (int i = 0; i < int(std::size(pNPCTopics)); i++) check("Thema", i, pNPCTopics[i].pText);
        for (int i = 0; i < int(std::size(pNPCStats->pNPCGreetings)); i++) { check("Gruss", i, pNPCStats->pNPCGreetings[i].pGreeting1); check("Gruss2", i, pNPCStats->pNPCGreetings[i].pGreeting2); }
        fflush(stdout); tourTurn = 3; return;
    }
    if (name.starts_with("thema")) { storyHeld = atoi(name.c_str() + 5); if (enterHouse(static_cast<HouseId>(186))) createHouseUI(static_cast<HouseId>(186)); if (window_SpeakInHouse) updateHouseNPCTopics(0); if (window_SpeakInHouse) selectHouseNPCDialogueOption(DIALOGUE_SCRIPTED_LINE_1); current_npc_text = pNPCTopics[atoi(name.c_str() + 5)].pText; tourNext = now + 5200 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "zurueck") { printf("  Schirm %d, Haus %d\n", int(current_screen_type), window_SpeakInHouse ? int(window_SpeakInHouse->houseId()) : 0); engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0); tourNext = now + 500 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "raus") { PartyPlacement place; place.pos = Vec3f(13839, 16367, 169); place.yaw = 1; startMapTransition(MapDestination(pMapTable->GetMapInfo("out01.odm"), place)); tourNext = now + 4000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("schlacht")) { int n = atoi(name.c_str() + 8); for (int i = 0; i < n; i++) { spawn(i % 3 == 2 ? int(MONSTER_SWORDSMAN_A) : 73 + i % 2, 500 + i % 5 * 300, (i % 7 - 3) * 200); if (i % 3 == 2) pActors[fightTarget].monsterInfo.hostilityType = HOSTILITY_FRIENDLY; } tourNext = now + 1000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("horde")) { // horde60x3: 60 monsters of 3 kinds around the party.
        static const int kinds[] = {27, 105, 93, 219, 213, 24, 102, 12, 15, 201, 81, 90};
        int n = 40, k = 6; sscanf(name.c_str() + 5, "%dx%d", &n, &k); int made = 0, tries = 0;
        bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
        while (made < n && tries++ < n * 60) {
            float distance = 250 + roll(indoor ? 1300 : 2200), side = roll(int(distance) * 2) - distance; if (tries % 4 == 0) distance = -distance;
            if (indoor) { float yaw = pParty->_viewYaw * float(M_PI) / 1024; if (!pIndoor->GetSector(pParty->pos + Vec3f(std::cos(yaw) * distance - std::sin(yaw) * side, std::sin(yaw) * distance + std::cos(yaw) * side, 60))) continue; }
            spawn(kinds[made % std::clamp(k, 1, 12)], distance, side); made++;
        }
        printf("Horde: %d\n", made); fflush(stdout); tourNext = now + 1000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return;
    }
    if (name == "menge") { // Where most monsters are.
        int best = -1, count = 0;
        for (Actor &a : pActors) if (a.aiState != Dead && a.aiState != Removed && a.aiState != Disabled) { int n = 0; for (Actor &b : pActors) n += b.aiState != Dead && b.aiState != Removed && b.aiState != Disabled && (a.pos - b.pos).length() < 2000; if (n > count) { count = n; best = a.id; } }
        printf("Menge: %d von %d\n", count, int(pActors.size()));
        if (best >= 0) { pParty->pos = pActors[best].pos + Vec3f(0, 0, 20); pParty->uFallStartZ = pParty->pos.z; for (Character &c : pParty->pCharacters) c.health = 30000; }
        tourNext = now + 1500 * CPU_TICKS_PER_MSEC; return;
    }
    if (name == "heldenzeigen") { for (int i = 1; i < 12; i++) if (!isMm8RosterCharacterInParty(i)) sendMm8RosterCharacterToInn(i); tourTurn = 3; return; }
    if (name.starts_with("held")) { const auto result = joinMm8RosterCharacter(atoi(name.c_str() + 4)); printf("HELD %d, jetzt %d\n", int(result), int(pParty->pCharacters.size())); const int i = pParty->pCharacters.size() - 1; GameUI_ReloadPlayerPortraits(i, pParty->pCharacters[i].uCurrentFace); tourNext = now + 500 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "gasthaeuser") { for (const auto &house : houseTable.indices()) if (houseTable[house].uType == HOUSE_TYPE_ADVENTURERS_INN) printf("GASTHAUS %d %s\n", int(house), houseTable[house].name.c_str()); fflush(stdout); tourTurn = 3; return; }
    if (name.starts_with("hauser")) { sscanf(name.c_str() + 6, "%d-%d", &houseAt, &houseEnd); houseEnd = std::min(houseEnd, int(HOUSE_LAST)); tourTurn = 3; return; }
    if (name.starts_with("zufall")) { extern bool ctrArcomageAuto; ctrArcomageAuto = true; unsigned seed = 1; sscanf(name.c_str() + 6, "%u,%d", &seed, &randomLeft); dice = seed * 7919; tourTurn = 3; return; } // zufall<seed>,<steps>
    if (name == "boden") { std::map<std::string, int> all; if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) for (int y = 0; y < 127; y++) for (int x = 0; x < 127; x++) all[pOutdoor->pTerrain.tileDataByGrid({x, y}).textureName.substr(0, 5)]++; printf("BODEN %d:", int(engine->_currentLoadedMapId)); for (auto &[n, c] : all) printf(" %s %d", n.c_str(), c); printf("\n"); tourTurn = 3; return; }
    if (name.starts_with("global")) { int id = atoi(name.c_str() + 6); for (const EvtInstruction &i : engine->_globalEventMap.function(id)) printf("    %.140s\n", i.toString().c_str()); fflush(stdout); tourTurn = 3; return; }
    if (name == "fehlt") { // Looks up everything that this map and the items need.
        static bool once = false;
        if (!once) { once = true; for (const auto &d : pDecorationTable->decorations) pSpriteFrameTable->InitializeSprite(d.uSpriteID); for (const auto &o : pObjectList->pObjects) if (!(o.uFlags & OBJECT_DESC_NO_SPRITE)) pSpriteFrameTable->InitializeSprite(o.uSpriteID); }
        for (Actor &a : pActors) { for (uint16_t id : a.spriteIds) { if (!id) ctrMissing("Animation", std::to_string(int(a.monsterInfo.id))); else pSpriteFrameTable->InitializeSprite(id); } for (SoundId id : a.soundSampleIds) if (id != SOUND_Invalid && !pSoundList->soundInfo(id)) ctrMissing("Tonnummer", std::to_string(int(id))); }
        printf("FEHLT-Suche %d: %d Figuren\n", int(engine->_currentLoadedMapId), int(pActors.size())); fflush(stdout); tourTurn = 3; return; }
    if (name.starts_with("skript")) { int id = atoi(name.c_str() + 6); // Shows an event, then runs it.
        if (engine->_localEventMap.hasEvent(id)) for (const EvtInstruction &i : engine->_localEventMap.function(id)) printf("    %.140s\n", i.toString().c_str());
        fflush(stdout); runEvent(EvtContext(EVT_SOURCE_MAP, id, Pid())); printf("  Skript fertig, Schirm %d\n", int(current_screen_type)); fflush(stdout); tourNext = now + 1500 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("melde")) { int m = 0, a = 0; sscanf(name.c_str() + 5, "%d,%d", &m, &a); engine->_messageQueue->addMessageCurrentFrame(static_cast<UIMessageType>(m), a, 0); tourNext = now + 500 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "knoepfe") { checkButtons(); tourTurn = 3; return; }
    if (name.starts_with("guide")) { extern bool ctrNoGuide; ctrNoGuide = false; ctrGuide::open(atoi(name.c_str() + 5)); if (name == "guide0") ctrGuide::close(); tourNext = now + 1500 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("ziel")) { heal = false; for (Character &c : pParty->pCharacters) c.health = 5; pParty->setActiveCharacterIndex(0); pushSpellOrRangedAttack(static_cast<SpellId>(atoi(name.c_str() + 4)), 0, CombinedSkillValue(10, MASTERY_GRANDMASTER), {}, Pid()); tourNext = now + 700 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "stimmen") { // Which voices the game knows, which of them have no sound, and which ones nobody ever says.
        auto name = [](int id) { SoundInfo *info = pSoundList->soundInfo(static_cast<SoundId>(id)); return info ? info->name : std::string(); };
        auto good = [&](int id) { SoundInfo *info = pSoundList->soundInfo(static_cast<SoundId>(id)); return info && !info->name.empty() && pAudioPlayer->loadSoundDataSource(info); };
        int all = 0, broken = 0;
        for (int id = 1; id < 70000; id++) if (!name(id).empty()) { all++; if (!good(id)) { broken++; printf("  OHNE TON %d %s\n", id, name(id).c_str()); } }
        printf("TOENE %d, ohne Datei %d\n", all, broken);
        std::set<int> used;
        for (int speech = 1; speech <= int(SPEECH_LAST); speech++) for (int v : speechVariants[static_cast<SpeechId>(speech)]) if (v) used.insert(v);
        for (int voice = 0; voice < 60; voice++) {
            std::string unused, silent; int lines = 0;
            for (int v = 1; v <= 50; v++) { const int id = 2 * (v + 50 * voice) + 4998; const bool any = good(id) || good(id + 1); lines += any; if (any && !used.contains(v)) unused += fmt::format(" {}", v); if (!any && used.contains(v)) silent += fmt::format(" {}", v); }
            if (lines) printf("STIMME %d: %d Saetze, nie gesagt:%s, stumm:%s\n", voice, lines, unused.c_str(), silent.c_str());
        }
        std::map<int, std::set<int>> rooms;
        for (const auto &house : houseTable.indices()) if (int room = pAnimatedRooms[houseTable[house].uAnimationID].uRoomSoundId) rooms[room].insert(int(houseTable[house].uType));
        for (auto &[room, types] : rooms) { std::string line; for (int i = 1; i < 10; i++) if (good(100 * (room + 300) + i)) line += fmt::format(" {}", i); std::string kinds; for (int t : types) kinds += fmt::format(" {}", t); printf("RAUM %d Art%s:%s\n", room, kinds.c_str(), line.c_str()); }
        std::string left; for (int room = 1; room < 256; room++) if (!rooms.contains(room) && good(100 * (room + 300) + 1)) left += fmt::format(" {}", room);
        printf("RAEUME ohne Haus:%s\n", left.c_str()); fflush(stdout); tourTurn = 3; return;
    }
    if (name == "werte") { printf("WERTE"); for (Character &c : pParty->pCharacters) printf(" %d", c.health); printf(" Fenster %d\n", pGUIWindow_CastTargetedSpell != nullptr); fflush(stdout); return; }
    if (name.starts_with("zustand")) { // The condition on everyone but the first, who can still act.
        heal = false; const Condition c = static_cast<Condition>(atoi(name.c_str() + 7)); auto &all = pParty->pCharacters;
        for (Character &one : all) { one.conditions.resetAll(); one.health = one.GetMaxHealth(); one.mana = 500; one.timeToRecovery = 0_ticks; }
        for (size_t i = 1; i < all.size(); i++) { if (c == CONDITION_ZOMBIE) all[i].SetCondition(CONDITION_DEAD, 0); all[i].SetCondition(c, 0); }
        pParty->setActiveCharacterIndex(0); tourNext = now + 1500 * CPU_TICKS_PER_MSEC; tourTurn = 3; return;
    }
    if (name.starts_with("heile")) { // With the spell for it, on the last one.
        const int c = atoi(name.c_str() + 5), last = int(pParty->pCharacters.size()) - 1; static constexpr int spells[] = {49, 67, 23, 56, 0, 64, 72, 74, 72, 74, 72, 74, 61, 68, 53, 40, 55, 0};
        if (spells[c]) { const int spell = isMm8() && c == 3 ? 57 : spells[c]; /* Its mind spells have another order. */ pParty->pCharacters[0].mana = 500; pushSpellOrRangedAttack(static_cast<SpellId>(spell), 0, CombinedSkillValue(10, MASTERY_GRANDMASTER), {}, Pid()); if (c != 2) wantTarget = last; }
        tourNext = now + 1500 * CPU_TICKS_PER_MSEC; tourTurn = 3; return;
    }
    if (name.starts_with("aktiv")) { pParty->setActiveCharacterIndex(atoi(name.c_str() + 5)); tourTurn = 3; return; }
    if (name.starts_with("zust")) { printf("ZUST %s", name.c_str() + 4); for (Character &c : pParty->pCharacters) printf(" | %d Bild %d HP %d", int(c.GetMajorConditionIdx()), int(c.portrait), c.health); printf(" | Ziel %d\n", pGUIWindow_CastTargetedSpell != nullptr); fflush(stdout); return; }
    if (name.starts_with("wirk")) { // A spell of the first one, on the last one if it asks for somebody.
        for (Character &c : pParty->pCharacters) c.timeToRecovery = 0_ticks;
        for (auto &b : pParty->pPartyBuffs) b.Reset();
        for (Character &c : pParty->pCharacters) for (auto &b : c.pCharacterBuffs) b.Reset();
        pParty->pCharacters[0].mana = 500; pushSpellOrRangedAttack(static_cast<SpellId>(atoi(name.c_str() + 4)), 0, CombinedSkillValue(10, MASTERY_GRANDMASTER), {}, Pid());
        if (pGUIWindow_CastTargetedSpell) wantTarget = int(pParty->pCharacters.size()) - 1;
        tourNext = now + 1200 * CPU_TICKS_PER_MSEC; tourTurn = 3; return;
    }
    if (name.starts_with("allebuffs")) {
        const Duration d = Duration::fromHours(1);
        for (PartyBuff b : pParty->pPartyBuffs.indices()) if (b != PARTY_BUFF_INVISIBILITY || name == "allebuffsu") pParty->pPartyBuffs[b].Apply(pParty->GetPlayingTime() + d, MASTERY_GRANDMASTER, 5, 0, 0);
        for (Character &c : pParty->pCharacters) for (CharacterBuff b : c.pCharacterBuffs.indices()) c.pCharacterBuffs[b].Apply(pParty->GetPlayingTime() + d, MASTERY_GRANDMASTER, 5, 0, 0);
        tourNext = now + 500 * CPU_TICKS_PER_MSEC; tourTurn = 3; return;
    }
    if (name == "zauber") { for (PartyBuff b : pParty->pPartyBuffs.indices()) pParty->pPartyBuffs[b].Apply(pParty->GetPlayingTime() + Duration::fromHours(20), MASTERY_MASTER, 5, 0, 0); tourTurn = 3; return; }
    if (name.starts_with("buffliste")) { printf("BUFFS %s Gruppe", name.c_str() + 9); for (PartyBuff b : pParty->pPartyBuffs.indices()) if (pParty->pPartyBuffs[b].Active()) printf(" %d(%d)", int(b), pParty->pPartyBuffs[b].power);
        for (Character &c : pParty->pCharacters) { printf(" |"); for (CharacterBuff b : c.pCharacterBuffs.indices()) if (c.pCharacterBuffs[b].Active()) printf(" %d(%d)", int(b), c.pCharacterBuffs[b].power); }
        printf(" | Leben %d Ruestung %d Staerke %d FeuerR %d\n", pParty->pCharacters[pParty->pCharacters.size() - 1].GetMaxHealth(), pParty->pCharacters[pParty->pCharacters.size() - 1].GetActualAC(), pParty->pCharacters[pParty->pCharacters.size() - 1].GetActualMight(), pParty->pCharacters[pParty->pCharacters.size() - 1].GetActualResistance(ATTRIBUTE_RESIST_FIRE)); fflush(stdout); return; }
    if (name.starts_with("tempel")) { int n = atoi(name.c_str() + 6); pParty->SetGold(100000); for (HouseId h : houseTable.indices()) if (houseTable[h].uType == HOUSE_TYPE_TEMPLE && n-- == 0) { printf("TEMPEL %d\n", int(h)); if (enterHouse(h)) createHouseUI(h); break; } tourNext = now + 1000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("tipp")) { int x = 0, y = 0; sscanf(name.c_str() + 4, "%d,%d", &x, &y); mouse->setPosition({x, y}); mouse->UI_OnMouseLeftClick(false); tourNext = now + 700 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("bild")) { if (CtrRenderer *r = dynamic_cast<CtrRenderer *>(render)) { RgbaImage image = r->ReadScreenPixels(); std::string file = ctrTestFolder + "/" + name + ".ppm";
        if (FILE *f = fopen(file.c_str(), "wb")) { fprintf(f, "P6 640 480 255\n"); std::vector<u8> row(640 * 480 * 3); for (int y = 0; y < 480; y++) for (int x = 0; x < 640; x++) { Color c = image[y][x]; u8 *o = &row[(y * 640 + x) * 3]; o[0] = c.r; o[1] = c.g; o[2] = c.b; } fwrite(row.data(), 1, row.size(), f); fclose(f); } } tourTurn = 3; return; }
    if (name.starts_with("affe")) { monkeyLeft = atoi(name.c_str() + 4); tourTurn = 3; return; }
    if (name == "ereignisse") {
        events.clear(); eventAt = 0; eventMap = engine->_currentLoadedMapId; std::set<int> known;
        for (auto [id, pid] : facesWithEvents()) if (known.insert(id).second) events.push_back({id, pid});
        for (size_t i = 0; i < pLevelDecorations.size(); i++) if (int id = pLevelDecorations[i].uEventID; id && known.insert(id).second) events.push_back({id, Pid(OBJECT_Decoration, i)});
        printf("%d Ereignisse\n", int(events.size())); tourTurn = 3; return;
    }
    if (name == "pruefen") { extern bool ctrCheckHeap; ctrCheckHeap = true; ctrMemoryFailed = whatFailed; ctrMemoryTaken = [](size_t size) { if (size == 1105920) noMemory(); }; tourTurn = 3; return; }
    if (name == "zaun") { tourTurn = 3; return; } // See below.
    if (name == "knapp") { extern bool ctrTightMemory; ctrTightMemory = true; tourTurn = 3; return; }
    if (name == "mitvideo") { withMovies = true; tourTurn = 3; return; }
    if (name == "gut" || name == "boese") { pParty->alignment = name == "gut" ? PartyAlignment::PartyAlignment_Good : PartyAlignment::PartyAlignment_Evil; SetUserInterface(pParty->alignment); tourTurn = 3; return; }
    if (name.starts_with("ab")) { questTest::from = atoi(name.c_str() + 2); tourTurn = 3; return; }
    if (name == "wege") { std::set<int> ids; for (int i = 1; i < 2000; i++) ids.insert(i); questTest::plan(EVT_SOURCE_GLOBAL, ids); tourTurn = 3; return; }
    if (name == "wegekarte") {
        std::set<int> ids; for (int i = 1; i < 1200; i++) ids.insert(i);
        questTest::triggers.clear();
        for (auto [id, pid] : facesWithEvents()) questTest::triggers.insert({id, pid});
        for (size_t i = 0; i < pLevelDecorations.size(); i++) if (int id = pLevelDecorations[i].uEventID) questTest::triggers.insert({id, Pid(OBJECT_Decoration, i)});
        questTest::plan(EVT_SOURCE_MAP, ids); tourTurn = 3; return;
    }
    static decltype(pParty->_questBits) keptQuests; static decltype(pParty->pCharacters[0]._achievedAwardsBits) keptAwards[4]; static int keptGold; static decltype(pParty->_autonoteBits) keptNotes;
    if (name == "merken") { keptQuests = pParty->_questBits; keptNotes = pParty->_autonoteBits; keptGold = pParty->GetGold(); for (int i = 0; i < 4; i++) keptAwards[i] = pParty->pCharacters[i]._achievedAwardsBits; tourTurn = 3; return; }
    if (name == "vergleich") { bool ok = keptQuests == pParty->_questBits && keptNotes == pParty->_autonoteBits && keptGold == pParty->GetGold(); for (int i = 0; i < 4; i++) ok = ok && keptAwards[i] == pParty->pCharacters[i]._achievedAwardsBits; printf("Gold %d/%d, Notizen %d\n", keptGold, pParty->GetGold(), int(keptNotes == pParty->_autonoteBits)); for (int i = 1; i < 512; i++) if (keptQuests[static_cast<QuestBit>(i)] != pParty->_questBits[static_cast<QuestBit>(i)]) printf(" Quest %d\n", i); for (int c = 0; c < 4; c++) for (int i = 1; i < 105; i++) if (keptAwards[c][static_cast<AwardId>(i)] != pParty->pCharacters[c]._achievedAwardsBits[static_cast<AwardId>(i)]) printf(" Auszeichnung %d %d\n", c, i); printf("Vergleich nach dem Laden: %s\n", ok ? "gleich" : "ANDERS"); fflush(stdout); tourTurn = 3; return; }
    if (name.starts_with("eng")) { // Leave only so many KB, in pieces as after hours of playing.
        static std::vector<void *> held; for (void *h : held) linearFree(h); held.clear();
        while (linearSpaceFree() > unsigned(atoi(name.c_str() + 3)) * 1024) { void *h = linearAlloc(192 * 1024); if (!h) break; held.push_back(h); }
        for (size_t i = 0; i < held.size(); i += 12) { linearFree(held[i]); held[i] = nullptr; }
        printf("eng: frei %lu\n", linearSpaceFree()); tourTurn = 3; return;
    }
    if (name == "alleszauber") { engine->config->debug.AllMagic.setValue(true); tourTurn = 3; return; }
    if (name == "voll") { full = true; tourTurn = 3; return; }
    if (name == "schnell") { full = false; tourTurn = 3; return; }
    if (name == "feuer") { pushSpellOrRangedAttack(SPELL_FIRE_FIREBALL, 3, CombinedSkillValue(10, MASTERY_GRANDMASTER), ON_CAST_CastViaQuickSpell, Pid()); tourNext = now + 1500 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "blut") { spawn(int(MONSTER_TROGLODYTE_A), 400, 0); Actor::Die(fightTarget); tourNext = now + 2000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("gruppe")) { prepareParty(atoi(name.c_str() + 6)); tourTurn = 3; return; }
    if (name.starts_with("ort")) { float x = 0, y = 0; int yaw = 0; sscanf(name.c_str() + 3, "%f,%f,%d", &x, &y, &yaw); bool water; int face; pParty->pos = Vec3f(x, y, 0); pParty->pos.z = ODM_GetFloorLevel(Vec3f(x, y, 5000), &water, &face); pParty->uFallStartZ = pParty->pos.z; pParty->_viewYaw = yaw; tourNext = now + 2000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("karte")) { std::vector<MapId> maps; for (MapId m : pMapTable->pInfos.indices()) if (!pMapTable->pInfos[m].fileName.empty()) maps.push_back(m); MapId m = maps[atoi(name.c_str() + 5) % maps.size()]; printf(" nach %s von %d\n", pMapTable->pInfos[m].fileName.c_str(), int(maps.size())); startMapTransition(MapDestination(m, MAP_START_POINT_PARTY)); tourNext = now + 3000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("laden")) { engine->_lastLoadedSaveFileName = fmt::format("test{}.mm7", name[5]); pGameLoadingUI_ProgressBar->Initialize(GUIProgressBar::TYPE_Fullscreen); loadGame(engine->_lastLoadedSaveFileName); uGameState = GAME_STATE_LOADING_GAME; tourNext = now + 5000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "stand") { printf("Karte %d, %.0f %.0f %.0f, Gold %d\n", int(engine->_currentLoadedMapId), pParty->pos.x, pParty->pos.y, pParty->pos.z, pParty->GetGold()); for (Character &c : pParty->pCharacters) { int spells = 0; for (bool b : c.bHaveSpell) spells += b; printf("  %s Stufe %d, TP %d/%d, ZP %d, Zauber %d, Schnellzauber %d\n", c.name.c_str(), c.uLevel, c.health, c.GetMaxHealth(), c.mana, spells, int(c.uQuickSpell)); } tourTurn = 3; return; }
    if (name.starts_with("tuer")) { // In front of the door of the first house between these two numbers.
        int low = 0, high = 0; if (sscanf(name.c_str() + 4, "%d-%d", &low, &high) < 2) high = low;
        bool found = false; float lowest = 1e9f; // The door is what's closest to the ground.
        auto look = [&](int id, const Vec3f &middle, const Vec3f &normal, const auto &box) {
            const float wide = std::hypot(float(box.x2 - box.x1), float(box.y2 - box.y1)), high1 = box.z2 - box.z1;
            if (!id || std::abs(normal.z) > 0.5f || !engine->_localEventMap.hasEvent(id)) return;
            for (const EvtInstruction &i : engine->_localEventMap.function(id)) if (i.opcode == EVENT_SpeakInHouse && int(i.data.house_id) >= low && int(i.data.house_id) <= high) {
                printf("  Flaeche %.0fx%.0f bei %.0f %.0f %.0f\n", wide, high1, middle.x, middle.y, middle.z); if (middle.z + (wide > 260 ? 1000 : 0) >= lowest) return; lowest = middle.z + (wide > 260 ? 1000 : 0); Vec3f at = middle + normal * 330; bool water; int face; at.z = ODM_GetFloorLevel(Vec3f(at.x, at.y, middle.z + 100), &water, &face);
                pParty->pos = at; pParty->uFallStartZ = at.z; pParty->_viewYaw = int(std::atan2(-normal.y, -normal.x) * 1024 / float(M_PI)) & 2047; pParty->_viewPitch = 0; found = true;
                printf("Tuer von Haus %d: %.0f %.0f %.0f\n", int(i.data.house_id), at.x, at.y, at.z); return;
            }
        };
        for (auto &m : pOutdoor->pBModels) for (auto &f : m.faces) if (f.attributes & FACE_CLICKABLE) look(f.eventId, f.boundingBox.center(), f.facePlane.normal, f.boundingBox);
        if (!found) printf("Keine Tuer\n"); tourNext = now + 1500 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "alletueren") { // Stands in front of every door that leads into a house, and looks what A would do there.
        static std::vector<std::tuple<int, Vec3f, int, Pid>> doors; static size_t at = 0; static int good = 0, bad = 0;
        if (at == 0) { doors.clear(); good = bad = 0; std::set<int> known;
            auto one = [&](auto &f, Pid pid) { int id = f.eventId; if (!id || !(f.attributes & FACE_CLICKABLE) || (f.attributes & FACE_EVENT_IS_HINT) || std::abs(f.facePlane.normal.z) > 0.5f || !engine->_localEventMap.hasEvent(id)) return;
                for (const EvtInstruction &i : engine->_localEventMap.function(id)) if (i.opcode == EVENT_SpeakInHouse) { if (!known.insert(id).second) return; Vec3f n = f.facePlane.normal, c = f.boundingBox.center(); doors.push_back({id, c + n * 280 + Vec3f(0, 0, f.boundingBox.z1 - c.z), int(std::atan2(-n.y, -n.x) * 1024 / float(M_PI)) & 2047, pid}); return; } };
            for (size_t m = 0; m < pOutdoor->pBModels.size(); m++) for (size_t i = 0; i < pOutdoor->pBModels[m].faces.size(); i++) one(pOutdoor->pBModels[m].faces[i], Pid::odmFace(m, i)); }
        else { auto &[id, place, yaw, pid] = doors[at - 1]; Pid p = engine->PickKeyboard(512, &vis_decoration_noevent_filter, &vis_door_filter).pid; bool ok = p.type() == OBJECT_Face; (ok ? good : bad)++; if (!ok) printf("  Tuer %d geht nicht auf: %.0f %.0f %.0f, greift %d %d\n", id, place.x, place.y, place.z, int(p.type()), int(p.id())); }
        if (at >= doors.size()) { printf("TUEREN %s: %d gut, %d nicht\n", pMapTable->pInfos[engine->_currentLoadedMapId].fileName.c_str(), good, bad); fflush(stdout); at = 0; tourTurn = 3; return; }
        auto &[id, place, yaw, pid] = doors[at++]; pParty->pos = place; pParty->uFallStartZ = place.z; pParty->velocity = {}; pParty->_viewYaw = yaw; pParty->_viewPitch = 0; tourNext = now + 150 * CPU_TICKS_PER_MSEC; tourStop--; tourTurn = 3; return; }
    if (name.starts_with("greifen")) { int want = atoi(name.c_str() + 7);
        for (size_t m = 0; m < pOutdoor->pBModels.size(); m++) for (size_t i = 0; i < pOutdoor->pBModels[m].faces.size(); i++) { auto &f = pOutdoor->pBModels[m].faces[i]; if (f.eventId == want) printf("  Flaeche %d/%d Attribute %x Mitte %.0f %.0f %.0f Groesse %.0f %.0f %.0f Normale %.2f %.2f %.2f\n", int(m), int(i), unsigned(std::to_underlying(FaceAttributes(f.attributes))), float(f.boundingBox.center().x), float(f.boundingBox.center().y), float(f.boundingBox.center().z), float(f.boundingBox.x2 - f.boundingBox.x1), float(f.boundingBox.y2 - f.boundingBox.y1), float(f.boundingBox.z2 - f.boundingBox.z1), f.facePlane.normal.x, f.facePlane.normal.y, f.facePlane.normal.z); }
        Pid p = engine->PickKeyboard(512, &vis_decoration_noevent_filter, &vis_door_filter).pid; printf("Greift: %d %d bei %.0f %.0f %.0f\n", int(p.type()), int(p.id()), pParty->pos.x, pParty->pos.y, pParty->pos.z); tourTurn = 3; return; }
    if (name.starts_with("umkreis")) { // From where on solid ground can this be reached?
        static int x = 0, y = 0; int want = 0, cx = 0, cy = 0; sscanf(name.c_str() + 7, "%d,%d,%d", &want, &cx, &cy); static bool set = false; static int good = 0, all = 0;
        if (set) { Pid p = engine->PickKeyboard(512, &vis_decoration_noevent_filter, &vis_door_filter).pid; all++; if (p.type() == OBJECT_Face) { good++; printf("  von %.0f %.0f %.0f: %d\n", pParty->pos.x, pParty->pos.y, pParty->pos.z, int(p.id())); } set = false; }
        for (;;) { if (x > 8) { x = 0; y++; } if (y > 8) { printf("UMKREIS %d: %d von %d\n", want, good, all); x = y = good = all = 0; tourTurn = 3; return; }
            const float px = cx + (x - 4) * 130, py = cy + (y - 4) * 130; x++; bool water; int face; const float z = ODM_GetFloorLevel(Vec3f(px, py, 5000), &water, &face);
            if (z < 40) continue;
            pParty->pos = Vec3f(px, py, z); pParty->uFallStartZ = z; pParty->velocity = {}; pParty->_viewYaw = int(std::atan2(cy - py, cx - px) * 1024 / float(M_PI)) & 2047; pParty->_viewPitch = 0; set = true; tourNext = now + 120 * CPU_TICKS_PER_MSEC; tourStop--; tourTurn = 3; return; } }
    if (name.starts_with("schalter")) { for (int id = 0; id < 2000; id++) if (engine->_localEventMap.hasEvent(id)) { bool any = false; for (const EvtInstruction &i : engine->_localEventMap.function(id)) { std::string t = i.toString(); any |= t.find("nvisible") != t.npos || t.find("SetFace") != t.npos || t.find("ShowFace") != t.npos; } if (any) { printf("SCHALTER %d\n", id); for (const EvtInstruction &i : engine->_localEventMap.function(id)) printf("    %.120s\n", i.toString().c_str()); } }
        for (auto &m : pOutdoor->pBModels) for (auto &f : m.faces) if (f.eventId == 199) printf("Gruppe %d\n", int(f.cogNumber)); tourTurn = 3; return; }
    if (name == "dasdeck") { Item deck; deck.itemId = static_cast<ItemId>(651); deck.SetIdentified(); printf("Karten %d\n", int(bool(pParty->pCharacters[0].inventory.tryAdd(deck)))); if (pParty->GetGold() < 20000) pParty->SetGold(20000); tourTurn = 3; return; }
    if (name.starts_with("stunde")) { pParty->GetPlayingTime() += Duration::fromHours(atoi(name.c_str() + 6)); tourTurn = 3; return; }
    if (name.starts_with("sichern")) { std::string title = name.substr(8); std::ranges::replace(title, '_', ' '); for (Character &c : pParty->pCharacters) { c.health = c.GetMaxHealth(); c.mana = c.GetMaxMana(); } CtrWorld::draft = false; doSavegame(fmt::format("test{}.mm7", name[7]), title); printf("Gesichert: %s bei %.0f %.0f %.0f\n", title.c_str(), pParty->pos.x, pParty->pos.y, pParty->pos.z); tourNext = now + 1000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    stay = false;
    if (name.starts_with("hier")) { stay = true; tourNext = now + atoi(name.c_str() + 4) * 1000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("warte")) { tourNext = now + atoi(name.c_str() + 5) * 1000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("kampf") || name.starts_with("runden") || name.starts_with("zauber")) {
        fightKind = name[0]; fightLeft = fightKind == 'z' ? 210 : 40; fightSpell = fightKind == 'z' ? atoi(name.c_str() + 6) : 0; tourTurn = 3; heal = true;
        for (int i = 0; i < 4; i++) spawn(fightKind == 'z' ? 25 : 73 + i % 3, 500, i * 150 - 225);
        if (fightKind == 'r') { pParty->bTurnBasedModeOn = true; pTurnEngine->Start(); }
        return;
    }
    if (name == "regeln") { // Random skills and equipment, to be compared with what MM6.exe makes of them.
        std::mt19937 dice(7); auto below = [&](int n) { return int(dice() % n); };
        Character &c = pParty->pCharacters[0]; const auto kept = c;
        for (int round = 0; round < 400; ++round) {
            c = kept; c.inventory.clear(); c.pCharacterBuffs.fill({}); for (auto &b : pParty->pPartyBuffs) b.Reset();
            std::string line = fmt::format("REGEL {} {} K", mm6HealthPerLevel(c.classType), mm6ManaPerLevel(c.classType));
            for (int i = 0; i <= 29; ++i) { const int level = below(5) ? 1 + below(40) : 0, mastery = level ? 1 + below(3) : 0; c.setSkillValue(static_cast<Skill>(i), CombinedSkillValue(level, static_cast<Mastery>(mastery))); line += fmt::format(" {}", level | (mastery == 2 ? 64 : mastery == 3 ? 128 : 0)); }
            line += " D";
            for (int slot = 0; slot < 10; ++slot) { if (below(3) == 0) continue;
                for (int tries = 0; tries < 400; ++tries) { const int id = below(12) ? 1 + below(130) : 400 + below(30); const ItemId item = itemIdFromMm6(id); if (item == ITEM_NULL || pItemTable->items[item].name.empty()) continue;
                    const auto fits = itemSlotsForItemType(pItemTable->items[item].type); if (fits.begin() == fits.end() || slot < int(*fits.begin()) || slot > int(fits.back())) continue;
                    Item i; i.itemId = item; if (below(6) == 0) i.flags |= ITEM_BROKEN; c.inventory.equip(static_cast<ItemSlot>(slot), i);
                    line += fmt::format(" {}:{}:{}:{}:{}", slot, id, int(pItemTable->items[item].type), int(pItemTable->items[item].skill), i.IsBroken() ? 1 : 0); break; } }
            line += fmt::format(" = {} {} {} {} {} {} {} {} {} {} {} {}", c.GetActualSpeed(), c.GetSkillBonus(ATTRIBUTE_HEALTH), c.GetSkillBonus(ATTRIBUTE_MANA), c.GetSkillBonus(ATTRIBUTE_AC_BONUS), c.GetSkillBonus(ATTRIBUTE_ATTACK), c.GetSkillBonus(ATTRIBUTE_MELEE_DMG_BONUS), c.GetSkillBonus(ATTRIBUTE_RANGED_ATTACK),
                c.GetAttackRecoveryTime(false).ticks(), c.inventory.functionalEntry(ITEM_SLOT_BOW) ? c.GetAttackRecoveryTime(true).ticks() : -1, PriceCalculator::playerMerchant(&c), c.GetDisarmTrap(), c.GetPerception());
            puts(line.c_str());
        }
        c = kept; tourTurn = 3; return;
    }
    if (name == "regeln2") { // The same for what's worn, hit and spell points.
        std::mt19937 dice(11); auto below = [&](int n) { return int(dice() % n); };
        Character &c = pParty->pCharacters[0]; const auto kept = c;
        for (int round = 0; round < 600; ++round) {
            c = kept; c.inventory.clear(); c.pCharacterBuffs.fill({}); for (auto &b : pParty->pPartyBuffs) b.Reset();
            for (int i = 0; i <= 29; ++i) c.setSkillValue(static_cast<Skill>(i), CombinedSkillValue());
            c._statBonuses.fill(0); c.uFullHealthBonus = c.uFullManaBonus = 0; c.uLevel = 1 + below(80); c.sLevelModifier = 0; c.sAgeModifier = 0;
            for (Attribute at : {ATTRIBUTE_MIGHT, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY, ATTRIBUTE_ENDURANCE, ATTRIBUTE_ACCURACY, ATTRIBUTE_SPEED, ATTRIBUTE_LUCK}) c._stats[at] = 5 + below(100);
            const Class cls = allMm6[below(int(allMm6.size()))]; c.classType = cls;
            std::string line = fmt::format("REGEL2 {} {} {} {} {} {} C{} E{} I{} P{} D", mm6HealthPerLevel(cls), mm6ManaPerLevel(cls), mm6BaseHealth(cls), mm6BaseMana(cls), c.uLevel, c.GetBaseAge(), int(std::to_underlying(cls)), int(c._stats[ATTRIBUTE_ENDURANCE]), int(c._stats[ATTRIBUTE_INTELLIGENCE]), int(c._stats[ATTRIBUTE_PERSONALITY]));
            for (int slot = 1; slot < 16; ++slot) { if (below(4)) continue;
                for (int tries = 0; tries < 400; ++tries) { const int id = below(12) ? 1 + below(160) : 400 + below(30); const ItemId item = itemIdFromMm6(id); if (item == ITEM_NULL || pItemTable->items[item].name.empty()) continue;
                    const auto fits = itemSlotsForItemType(pItemTable->items[item].type); if (fits.begin() == fits.end() || slot < int(*fits.begin()) || slot > int(fits.back())) continue;
                    Item i; i.itemId = item; if (below(8) == 0) i.flags |= ITEM_BROKEN; int st = 0, strength = 0, special = 0;
                    if (id < 400) { if (below(2)) { st = 1 + below(14); strength = 1 + below(25); } else special = 1 + below(59); }
                    static const Attribute standard[] = {ATTRIBUTE_MIGHT, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY, ATTRIBUTE_ENDURANCE, ATTRIBUTE_ACCURACY, ATTRIBUTE_SPEED, ATTRIBUTE_LUCK, ATTRIBUTE_HEALTH, ATTRIBUTE_MANA, ATTRIBUTE_AC_BONUS, ATTRIBUTE_RESIST_FIRE, ATTRIBUTE_RESIST_AIR, ATTRIBUTE_RESIST_WATER, ATTRIBUTE_RESIST_BODY};
                    if (st) { i.standardEnchantment = standard[st - 1]; i.standardEnchantmentStrength = strength; } if (special) i.specialEnchantment = static_cast<ItemEnchantment>(special);
                    c.inventory.equip(static_cast<ItemSlot>(slot), i); const ItemData &t = pItemTable->items[item];
                    line += fmt::format(" {}:{}:{}:{}:{}:{}:{}:{}:{}:{}:{}", slot, id, int(t.type), int(t.skill), i.IsBroken() ? 1 : 0, int(t.damageDice), int(t.damageRoll), int(t.damageMod), st, strength, special); break; } }
            line += " =";
            for (Attribute at : {ATTRIBUTE_MIGHT, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY, ATTRIBUTE_ENDURANCE, ATTRIBUTE_ACCURACY, ATTRIBUTE_SPEED, ATTRIBUTE_LUCK, ATTRIBUTE_HEALTH, ATTRIBUTE_MANA, ATTRIBUTE_AC_BONUS, ATTRIBUTE_RESIST_FIRE, ATTRIBUTE_RESIST_AIR, ATTRIBUTE_RESIST_WATER, ATTRIBUTE_RESIST_BODY,
                ATTRIBUTE_ATTACK, ATTRIBUTE_MELEE_DMG_BONUS, ATTRIBUTE_MELEE_DMG_MIN, ATTRIBUTE_MELEE_DMG_MAX, ATTRIBUTE_RANGED_ATTACK, ATTRIBUTE_RANGED_DMG_BONUS, ATTRIBUTE_RANGED_DMG_MIN, ATTRIBUTE_RANGED_DMG_MAX}) line += fmt::format(" {}", c.GetItemsBonus(at));
            line += fmt::format(" {} {}", c.GetMaxHealth(), c.GetMaxMana());
            puts(line.c_str());
        }
        c = kept; tourTurn = 3; return;
    }
    if (name.starts_with("nimm")) { Item item; item.itemId = static_cast<ItemId>(atoi(name.c_str() + 4)); item.SetIdentified(); pParty->setHoldingItem(item); tourNext = now + 2500 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "misch") { heal = false; // Two hirelings, and all kinds of health.
        for (int i = 0; i < 2; ++i) { pParty->pHirelings[i] = pNPCStats->pNPCData[3 + i]; pParty->pHirelings[i].profession = i ? Fool : Gypsy; }
        pParty->SetGold(123456, true); pParty->SetFood(120);
        pParty->pCharacters[0].conditions.set(CONDITION_POISON_WEAK, pParty->GetPlayingTime()); pParty->pCharacters[0].health /= 2; pParty->pCharacters[0].mana /= 3;
        pParty->pCharacters[1].conditions.set(CONDITION_DEAD, pParty->GetPlayingTime()); pParty->pCharacters[1].health = 0;
        pParty->pCharacters[2].health /= 5; pParty->pCharacters[3].timeToRecovery = Duration::fromTicks(100000);
        tourNext = now + 4000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return;
    }
    if (name.starts_with("lauf")) { walkUntil = now + atoi(name.c_str() + 4) * 1000 * CPU_TICKS_PER_MSEC; walkFrames = walkSlow[0] = walkSlow[1] = walkSlow[2] = 0; tourTurn = 3; return; }
    if (name == "artefakte") { for (int i = 500; i <= 542; ++i) wear(i); tourTurn = 3; return; }
    if (name.starts_with("trage")) { wear(atoi(name.c_str() + 5)); pParty->setActiveCharacterIndex(0); tourTurn = 3; return; }
    if (name == "benutzen") { itemAt = 1; tourTurn = 3; return; }
    if (name == "beute") { for (Actor &a : pActors) if (a.aiState == Dead) { pParty->pos = a.pos + Vec3f(60, 0, 0); break; } engine->_messageQueue->addMessageCurrentFrame(UIMSG_Game_Action, 0, 0); tourNext = now + 2000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "tod") { heal = false; for (Character &c : pParty->pCharacters) c.receiveDamage(5000, DAMAGE_PHYSICAL); tourNext = now + 4000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name == "ende") { pGameOverWindow = std::make_unique<GUIWindow_GameOver>(); uGameState = GAME_STATE_FINAL_WINDOW; tourNext = now + 8000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    if (name.starts_with("haus")) { HouseId house = static_cast<HouseId>(atoi(name.c_str() + 4)); if (enterHouse(house)) createHouseUI(house); tourNext = now + 1000 * CPU_TICKS_PER_MSEC; tourTurn = 3; return; }
    startMapTransition(MapDestination(pMapTable->GetMapInfo(name), MAP_START_POINT_PARTY));
    tourNext = now + 1000 * CPU_TICKS_PER_MSEC;
}

extern "C" void ctrMemoryInit();
int main(int, char **) {
    ctrMemoryInit();
    gfxInitDefault(); romfsInit(); chdir("sdmc:/");
    mkdir("/3ds", 0777); // Which game it is stands in the program itself, "mm6" or "mm8".
    char game[8] = "mm8"; if (FILE *f = fopen("romfs:/game.txt", "r")) { fscanf(f, "%7s", game); fclose(f); }
    ctrFolder = std::string("/3ds/") + game; ctrTestFolder = ctrFolder + "test";
    mkdir(ctrTestFolder.c_str(), 0777); mkdir(ctrFolder.c_str(), 0777); mkdir(ctrPath("user"), 0777);
    chdir(ctrTestFolder.c_str()); // The files below.
    ctrLogStart(ctrTestFolder, ctrPath("start3ds.txt"), access((ctrTestFolder + "/reise.txt").c_str(), F_OK) != 0);
    printf("Heap %.1f MB, linear %.1f MB, erlaubt %.1f MB, vorher belegt %.1f MB, Bereich %.1f MB\n", envGetHeapSize() / 1048576.0, linearSpaceFree() / 1048576.0, memoryMost / 1048576.0, memoryUsed / 1048576.0, osGetMemRegionSize(MEMREGION_APPLICATION) / 1048576.0);
    if (FILE *f = fopen("reise.txt", "r")) { tourFile = true; char l[64]; while (fscanf(f, "%63s", l) == 1) tour.push_back(l); fclose(f); if (std::ranges::find(tour, "zaun") != tour.end()) {
        extern bool ctrGuardMemory; extern void (*ctrGuardBroken)(size_t, size_t, bool);
        ctrGuardBroken = [](size_t size, size_t at, bool) { printf("KAPUTT: Block von %u, %u dahinter beschrieben\n", unsigned(size), unsigned(at)); noMemory(); };
        ctrGuardMemory = true;
    }
    if (!tour.empty() && tour[0] == "mitvideo") withMovies = true; if (!tour.empty() && tour[0] == "kamera") { extern bool ctrPlain; ctrPlain = true; tour.erase(tour.begin()); } extern bool ctrMovieCheck; ctrMovieCheck = tour.size() > 1 && tour[1] == "summe"; }
    { extern bool ctrNoGuide; ctrNoGuide = tourFile && !tour.empty(); extern bool ctrAnyParty; ctrAnyParty = tourFile; }
    chdir("sdmc:/");
    if (tourFile) setvbuf(stdout, nullptr, _IOLBF, 1024);
    CtrRenderer::overlayVisible = true;
    ctrMark("Programm");
    CtrRenderer::onFrame = [] { static int first = 0; if (first < 400 && (first++ % 50 == 0 || first == 2)) ctrMark("Bild"); if (tourFile && engine && engine->config) engine->config->debug.NoVideo.setValue(!withMovies); statistics(); travel(); };
    std::string error;
    try {
        GameStarterOptions o; o.dataPath = NativePath(ctrFolder); o.userPath = NativePath(ctrPath("user"));
        GameStarter *starter = new GameStarter(o); // Never deleted, that would only take time.
        starter->run();
        ctrQuit();
    } catch (const std::exception &e) { error = e.what(); } catch (...) { error = "Unknown error"; }
    if (!error.empty()) {
        printf("Fehler: %s\n", error.c_str()); fflush(stdout);
        gfxExit(); gfxInitDefault(); consoleInit(GFX_TOP, nullptr);
        fprintf(stderr, "Might and Magic on 3DS\n\n%s\n\nDetails: %s/spiel.txt\nSTART = Quit\n", error.c_str(), ctrTestFolder.c_str());
        while (aptMainLoop()) { gfxFlushBuffers(); gspWaitForVBlank(); hidScanInput(); if (hidKeysDown() & KEY_START) break; }
    }
    ctrSprites::close(); pAudioPlayer.reset(); ctrAudioExit();
    romfsExit(); gfxExit(); return 0;
}

#ifdef _GLIBCXX_ASSERTIONS
// Checked build for tests: every access past the end of an array ends up here.
extern "C" void __wrap_abort() __attribute__((noreturn, used));
extern "C" void __wrap_abort() { printf("GRENZE bei %x\n", unsigned(__builtin_return_address(0))); noMemory(); for (;;) svcSleepThread(100000000); }
#endif

// For tests: who throws.
extern "C" void __real___cxa_throw(void *, void *, void (*)(void *)) __attribute__((noreturn));
extern "C" void __wrap___cxa_throw(void *thrown, void *type, void (*destroy)(void *)) { if (tourFile) { printf("WIRFT "); noMemory(); } __real___cxa_throw(thrown, type, destroy); }
