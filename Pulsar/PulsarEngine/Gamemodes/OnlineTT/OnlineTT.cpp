#include <hooks.hpp>
#include <kamek.hpp>
#include <MarioKartWii/Race/RaceData.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/Kart/KartManager.hpp>
#include <MarioKartWii/Objects/ObjectsMgr.hpp>
#include <MarioKartWii/KMP/KMPManager.hpp>
#include <MarioKartWii/3D/Camera/CameraMgr.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Page/Other/Votes.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>
#include <MarioKartWii/UI/Page/Menu/DriftSelect.hpp>
#include <MarioKartWii/UI/Page/Menu/MultiDriftSelect.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceRankNum.hpp>
#include <MarioKartWii/Audio/Actors/KartActor.hpp>
#include <MarioKartWii/AI/AIManager.hpp>
#include <MarioKartWii/RKNet/SELECT.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceBalloon.hpp>
#include <PulsarSystem.hpp>
#include <Network/PulSELECT.hpp>
#include <Gamemodes/OnlineTT/OnlineTT.hpp>
#include <Gamemodes/KO/KOMgr.hpp>
#include <Settings/Settings.hpp>
#include <UI/ChangeCombo/ChangeCombo.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>
#include <core/rvl/OS/OS.hpp>
#include <Network/PacketExpansion.hpp> //the last of the headers: it leaves everything after it packed on single bytes

namespace Pulsar {

namespace OTT {
void CondCollisions(Kart::Collision& collision, const Kart::Player& other) {
    if (System::sInstance->IsContext(PULSAR_MODE_OTT)) return;
    collision.CheckKartCollision(other);
}
kmCall(0x80596dc8, CondCollisions);

void CondSlipstream(Kart::Movement& movement) {
    if (System::sInstance->IsContext(PULSAR_MODE_OTT)) return;
    movement.UpdateSlipstream();
}
kmCall(0x805798c0, CondSlipstream);

void CondTTObjects(u32 r3, u32 r4, u32 r5, u32 r6, bool isTT) {
    register ObjectsMgr* mgr;
    asm(mr mgr, r31;);
    if (System::sInstance->IsContext(PULSAR_MODE_OTT)) isTT = true;
    mgr->isTT = isTT;
}
kmCall(0x8082a4ec, CondTTObjects);

// TT Times 04840750 38000002
// Start with 3 shrooms part of "SetStartingItem" in MiscRace
// Display end times already part of Pulsar

void CondStartPos(KMP::Holder<KTPT>& holder, Vec3& position, Vec3& rotation, u32 playerPosition, u32 playerCount) {
    if (System::sInstance->IsContext(PULSAR_MODE_OTT)) {
        playerPosition = 1;
        playerCount = 1;
    }
    holder.CalcCoordinates_0Indexed(position, rotation, playerPosition, playerCount);
}
kmBranch(0x80514b2c, CondStartPos);

bool CondAIRelatedTTCheck(bool, const Racedata& racedata) {  // most notably the animation on overtake
    const GameMode mode = racedata.racesScenario.settings.gamemode;
    bool isTT = (mode == MODE_TIME_TRIAL || mode == MODE_GHOST_RACE);
    if (System::sInstance->IsContext(PULSAR_MODE_OTT)) isTT = true;
    return isTT;
}
kmBranch(0x807396b0, CondAIRelatedTTCheck);

/*
static const RaceinfoPlayer* GetCorrectRaceinfoPlayer(const Raceinfo& raceInfo) { //TTSplits::BeforeEntranceAnimations
    return raceInfo.players[Racedata::sInstance->racesScenario.settings.hudPlayerIds[0]];
}
kmCall(0x80855b90, GetCorrectRaceinfoPlayer);
kmWrite32(0x80855b98, 0x60000000);
*/

static bool CondTTCycles(const Raceinfo& raceInfo) {  // this function is only called for onlineModes, true = objects and entity get updated this frame
    if (System::sInstance->IsContext(PULSAR_MODE_OTT)) {
        const OpeningPan* pan = RaceCameraMgr::sInstance->cameras[0]->openingPan;
        if (pan->bitfield & 0x3) return true;  // Is the pan not finished yet? always update the objects
    }
    return raceInfo.IsAtLeastStage(RACESTAGE_COUNTDOWN);  // if the pan is finished but the countdown has not started, freeze the objects
}
kmCall(0x80554b8c, CondTTCycles);

/*Traffic cones in time trials: what one racer knocks over must stay where it was for the others. The game has a second set of them, for one ghost and only when there
is just that one: with two or three ghosts the first one hit none and the others the player's, and a ghost that hit cones when it was set didn't arrive
where it had. Now every ghost has its own set (owner = the racer's number), as in MKW-SP; those are drawn like the ghosts. More cones than the game's list had
places for: SlotExpansion/TrackGuards.cpp*/
static bool NeedsOwnPylon() {  // Objects::Pylon01's constructor, in a time trial: another one of this cone, for the next racer
    register u32 owner;
    asm(mr owner, r31;);
    if (System::sInstance->IsContext(PULSAR_MODE_OTT)) return false;  // the others are no ghosts there, and hit none
    const ObjectsMgr* objects = ObjectsMgr::sInstance;  // its lists have 200 places, and nothing looks whether one is left
    if (objects != nullptr && objects->arrays[OBJ_ARRAY_ALL].count >= 190) return false;
    return owner + 1 < Racedata::sInstance->racesScenario.playerCount && owner < 3;
}
kmCall(0x8082cbec, NeedsOwnPylon);
kmWrite32(0x8082cbf0, 0x2c030000);  // cmpwi r3, 0
kmWrite32(0x8082cbf4, 0x41820050);  // beq: none
kmWrite32(0x8082cbf8, 0x4800001c);  // b: make it
kmWrite32(0x8082cc28, 0x38bf0001);  // addi r5, r31, 1: for the next racer (was: 1)
kmWrite32(0x8082cc6c, 0x2c000000);  // cmpwi r0, 0 (was 1): drawn like a ghost...
kmWrite32(0x8082cc70, 0x4d820020);  // ...is every one but the first racer's (beqlr, was bnelr)

static bool IsOthersPylon(u32, u8 playerId) {  // Objects::Pylon01's collision with a kart, in a time trial
    register const u8* pylon;
    asm(mr pylon, r27;);
    if (System::sInstance->IsContext(PULSAR_MODE_OTT)) return Racedata::sInstance->racesScenario.players[playerId].playerType != PLAYER_REAL_LOCAL;
    return *reinterpret_cast<const u32*>(pylon + 0x108) != playerId;
}
kmCall(0x8082dc5c, IsOthersPylon);
kmWrite32(0x8082dc60, 0x2c030000);  // cmpwi r3, 0
kmWrite32(0x8082dc64, 0x4182002c);  // beq: a hit
kmWrite32(0x8082dc68, 0x4800000c);  // b: nothing

static bool CondPoihanaStopOnHit(const Kart::Player& player) {  // disables the poihana animating on hit if returns false
    const u32 bitfield = player.pointers.kartStatus->bitfield4;
    if (System::sInstance->IsContext(PULSAR_MODE_OTT))
        return !(bitfield & 0x2);  // return false if player is local, as that is the only situation where the cataquack should stop
    else
        return bitfield & 0x40;  // return false if player is not a ghost
}
kmCall(0x807493e4, CondPoihanaStopOnHit);

static void CondTTSeed(RacedataScenario& scenario) {  // real non-ghost count is stored in system
    const GameMode old = scenario.settings.gamemode;
    if (System::sInstance->IsContext(PULSAR_MODE_OTT)) scenario.settings.gamemode = MODE_TIME_TRIAL;
    scenario.InitRNG();
    scenario.settings.gamemode = old;
}
kmCall(0x8052fe18, CondTTSeed);

static void CondAIMgrIsTT(u32, u32, bool isTT) {
    register AI::Manager* mgr;
    asm(mr mgr, r31;);
    if (System::sInstance->IsContext(PULSAR_MODE_OTT)) isTT = true;
    mgr->isTT = isTT;
}
kmCall(0x80738f64, CondAIMgrIsTT);

static void CondRaceinfoRandom(Random& random) {
    if (System::sInstance->IsContext(PULSAR_MODE_OTT)) {
        const RaceStage stage = Raceinfo::sInstance->stage;
        const OpeningPan* pan = RaceCameraMgr::sInstance->cameras[0]->openingPan;
        if (stage == RACESTAGE_INTRO && (pan->bitfield & 0x8)) return;  // do not update random if the pan has ended but the countdown hasn't started yet
    }
    random.Next();
}
kmCall(0x80554cf8, CondRaceinfoRandom);

void CondOpacity() {
    if (!System::sInstance->IsContext(PULSAR_MODE_OTT)) return;
    Kart::Manager* kartMgr = Kart::Manager::sInstance;
    for (int i = 0; i < kartMgr->playerCount; ++i) {
        Kart::Pointers& pointers = kartMgr->players[i]->pointers;
        u32 scnObjDrawOptionsIdx = (pointers.kartStatus->bitfield4 & 0x2) ? 0xA : 1;  // is the player local?

        // MAKE SHARED FUNC WITH ENHANCED REPLAY with bool istransparent and driver as args
        DriverController* driver = pointers.driverController;
        pointers.kartBody->UpdateModelDrawPriority(scnObjDrawOptionsIdx);
        if (driver->driverModel != nullptr) driver->driverModel->UpdateDrawPriority(scnObjDrawOptionsIdx);
        if (driver->driverModel_lod != nullptr) driver->driverModel_lod->UpdateDrawPriority(scnObjDrawOptionsIdx);
        if (driver->miiHeads != nullptr) driver->miiHeads->UpdateDrawPriority(scnObjDrawOptionsIdx);
        if (driver->ticoModel != nullptr) driver->ticoModel->tico->UpdateDrawPriority(scnObjDrawOptionsIdx);
        if (driver->toadetteHair != nullptr && driver->toadetteHair->cb != 0) driver->toadetteHair->cb->hair->UpdateDrawPriority(scnObjDrawOptionsIdx);
        for (int j = 0; j < pointers.values->wheelCount0; ++j) {
            pointers.wheels[j]->UpdateModelDrawPriority(scnObjDrawOptionsIdx);
            pointers.suspensions[j]->UpdateModelDrawPriority(scnObjDrawOptionsIdx);
        }
    }
}
RaceLoadHook opacity(CondOpacity);

static void EnableOpacityFunctionality(EGG::ScnRenderer& renderer, u32 enabledEffectsFlag) {
    if (System::sInstance->IsContext(PULSAR_MODE_OTT)) enabledEffectsFlag |= 1;
    renderer.CreatePath(enabledEffectsFlag, nullptr);
}
kmCall(0x805b15e0, EnableOpacityFunctionality);

// static UnkType PreventBurnOuts(Kart::Status& status, s32 startBoostIdx) {
//     if(startBoostIdx == -1 && System::sInstance->IsContext(PULSAR_MODE_OTT)) {
//         startBoostIdx = 1;
//         status.startBoostIdx = 1;
//     }
//     return status.ApplyStartBoost(startBoostIdx);
// }
// kmCall(0x80595ad4, PreventBurnOuts);

//---------------- Combo Change After Vote ----------------

/*
The host's setting; every room follows it: the host's SELECT packets say if this vote has it, and in the same byte every console says how far it is
(Network::SELECTComboStatus). It was made for Online TT and only ran there, while the host page offers it for every Game Mode since 2026-12-10: in a Normal,
KO, Mogi or Battle room it did nothing (the user, 2026-12-20: "did not activate when it was enabled properly according to some players"). From Beta 132 it
ran in every friend room mode (the host offering it there only while everyone's packets had the mark, comboAfterVoteMark, as an older beta knows it in
Online TT only). Since 2026-12-21 (Beta 142) it is Online TT's again, in its rooms and worldwides, with Beta 132's fixes (two players on a console, the
time limits, a host knocked out); a guest of a Beta 132-141 host that offers it in another mode still goes along (IsComboOffered)
*/

static SectionId sectionAfterVote = SECTION_NONE; //the race's, as the vote page asked for it
static u64 voteEnd = 0, startGiven = 0; //OS time
static const u32 mostSelection = 25; //seconds from the vote's end: 10 on the clock, then the pages pick by themselves. Who isn't done then keeps the old combo
static const u32 mostStart = 10; //seconds the host waits for the others to leave for the race

static u32 SecondsSince(u64 time) { return OS::TicksToMilliseconds(OS::GetTime() - time) / 1000; }

static const RKNet::ControllerSub& GetSub() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    return controller->subs[controller->currentSub];
}

static bool IsFriendRoom() {
    const RKNet::RoomType type = RKNet::Controller::sInstance->roomType;
    return type == RKNet::ROOMTYPE_FROOM_HOST || type == RKNet::ROOMTYPE_FROOM_NONHOST;
}

static const Network::PulSELECT& GetHostPacket() {
    const RKNet::ControllerSub& sub = GetSub();
    const Network::ExpSELECTHandler& handler = Network::ExpSELECTHandler::Get();
    return sub.hostAid == sub.localAid || sub.hostAid >= 12 ? handler.toSendPacket : handler.receivedPackets[sub.hostAid];
}

//Does this vote's host have it? An older beta's host says so in every mode, but goes on to the race in all but Online TT
bool IsComboOffered() {
    const Network::PulSELECT& host = GetHostPacket();
    if (host.allowChangeComboStatus == Network::SELECT_COMBO_DISABLED) return false;
    return System::sInstance->IsContext(PULSAR_MODE_OTT) || (IsFriendRoom() && host.comboMark == Network::comboAfterVoteMark);
}

//Since 2026-12-21 a host offers it in Online TT only (the user: "make change combo after vote only show up for online tt"; the host page shows
//its row only for Online TT): InitPatch (PulSELECT.cpp) decides it, from the setting there, and a host in any other mode never offers it. A guest
//still follows a host that does (Betas 132-141 offered it in every friend room mode), so nobody goes on to the race alone

//Every frame after the vote (twice per frame on the "please wait" screen, which is this page once more): to the next state
static void UpdateCombo(Mgr& mgr) {
    const RKNet::ControllerSub& sub = GetSub();
    Network::ExpSELECTHandler& handler = Network::ExpSELECTHandler::Get();
    const u32 others = sub.availableAids & ~(1 << sub.localAid);
    mgr.aidsInRace |= handler.hasNewRACEHEADER_1; //whoever sends race packets has gone on
    const bool isHost = sub.hostAid == sub.localAid;
    bool isEveryoneDone = true, isEveryoneWaiting = true;
    for (u32 aid = 0; aid < 12; ++aid) {
        if ((others & ~mgr.aidsInRace & (1 << aid)) == 0) continue;
        const u8 status = handler.receivedPackets[aid].allowChangeComboStatus;
        if (status < Network::SELECT_COMBO_SELECTED) isEveryoneDone = false;
        if (status < Network::SELECT_COMBO_WAITING_FOR_START) isEveryoneWaiting = false;
    }
    if (mgr.voteState == COMBO_SELECTED && isEveryoneDone) {
        mgr.voteState = WAITING_FOR_START;
        handler.toSendPacket.allowChangeComboStatus = Network::SELECT_COMBO_WAITING_FOR_START;
    }
    if (isHost) {
        if (mgr.voteState < HOST_START && (mgr.voteState == WAITING_FOR_START && isEveryoneWaiting || SecondsSince(voteEnd) >= mostSelection)) {
            mgr.voteState = HOST_START;
            startGiven = OS::GetTime();
            handler.toSendPacket.allowChangeComboStatus = Network::SELECT_COMBO_HOST_START;
        }
        //its packets have to go on until the others have read that. Not "everyone available": a knocked out host isn't one of them itself, and who has left
        //the room meanwhile still counts as in the race
        if (mgr.voteState == HOST_START && ((others & ~mgr.aidsInRace) == 0 || SecondsSince(startGiven) >= mostStart)) mgr.voteState = SELECT_READY;
    }
    else if (others == 0 || GetHostPacket().allowChangeComboStatus == Network::SELECT_COMBO_HOST_START || (mgr.aidsInRace >> sub.hostAid & 1) != 0) mgr.voteState = SELECT_READY;
}

void BeforeVotePageUpdate(Pages::SELECTStageMgr* stageMgr) {
    Mgr& mgr = System::sInstance->ottMgr;
    const Pages::SELECTStageMgr::Status old = stageMgr->status;
    if (mgr.voteState == COMBO_SELECTION) stageMgr->status = Pages::SELECTStageMgr::STATUS_VR_PAGE;  // so that the countdown shows
    stageMgr->Pages::SELECTStageMgr::BeforeControlUpdate();
    if (mgr.voteState != COMBO_SELECTION && mgr.voteState != COMBO_NONE) {
        stageMgr->status = Pages::SELECTStageMgr::STATUS_DISCONNECT_NO_MSG;
    } else {
        stageMgr->status = old;
    }

    if (mgr.voteState == COMBO_NONE) return;
    if (mgr.voteState < SELECT_READY) UpdateCombo(mgr);
    if (mgr.voteState == SELECT_READY) {
        mgr.voteState = COMBO_LEFT; //once
        //The vote's end has set the race up already (and counted it): again, for the combos picked since
        const u8 raceNumber = Racedata::sInstance->menusScenario.settings.raceNumber;
        stageMgr->PrepareRace();
        Racedata::sInstance->menusScenario.settings.raceNumber = raceNumber;
        if (UI::ExtendedTeamManager::IsActivated()) UI::ExtendedTeamManager::sInstance->VotePageSync(); //as SELECTStageMgr_PrepareRace
        stageMgr->ChangeSectionBySceneChange(sectionAfterVote, 0, 0.0f);
    }
}

kmWritePointer(0x808C06E4, BeforeVotePageUpdate); //the game's page; the pack's has a table of its own, and calls it (UI/RoomMessages.cpp)

//The character and vehicle pages as if they had never been used: Random on them (Start) locks their buttons, and they may have been used before the vote
static void FreeComboPages() {
    Section* section = SectionMgr::sInstance->curSection;
    UI::ExpCharacterSelect* characterSelect = section->Get<UI::ExpCharacterSelect>();
    if (characterSelect != nullptr) {
        characterSelect->rouletteCounter = -1;
        characterSelect->controlsManipulatorManager.inaccessible = false;
    }
    UI::ExpKartSelect* kartSelect = section->Get<UI::ExpKartSelect>();
    if (kartSelect != nullptr) {
        kartSelect->rouletteCounter = -1;
        kartSelect->controlsManipulatorManager.inaccessible = false;
    }
    UI::ExpBattleKartSelect* battleKartSelect = section->Get<UI::ExpBattleKartSelect>();
    if (battleKartSelect != nullptr) {
        battleKartSelect->selectedKart = -1;
        battleKartSelect->controlsManipulatorManager.inaccessible = false;
    }
    UI::ExpMultiKartSelect* multiKartSelect = section->Get<UI::ExpMultiKartSelect>();
    if (multiKartSelect != nullptr) {
        multiKartSelect->rouletteCounter = -1;
        multiKartSelect->controlsManipulatorManager.inaccessible = false;
    }
    Pages::DriftSelect* driftSelect = section->Get<Pages::DriftSelect>();
    if (driftSelect != nullptr) driftSelect->controlsManipulatorManager.inaccessible = false;
    Pages::MultiDriftSelect* multiDriftSelect = section->Get<Pages::MultiDriftSelect>();
    if (multiDriftSelect != nullptr) multiDriftSelect->controlsManipulatorManager.inaccessible = false;
}

//The vote page's end, where it goes to the race
static void PreventVoteChangeSection(Pages::Vote& vote, SectionId id, float delay) {
    System* system = System::sInstance;
    Mgr& mgr = system->ottMgr;
    mgr.Reset();
    if (!IsComboOffered()) {
        vote.ChangeSectionBySceneChange(id, 0, delay);
        return;
    }
    sectionAfterVote = id;
    voteEnd = OS::GetTime();
    Network::ExpSELECTHandler& handler = Network::ExpSELECTHandler::Get();
    Pages::SELECTStageMgr* page = SectionMgr::sInstance->curSection->Get<Pages::SELECTStageMgr>();
    page->countdown.SetInitial(10.0f);
    page->countdown.isActive = true;
    page->timerControl.Reset();
    if (system->IsContext(PULSAR_MODE_KO) && system->koMgr->isSpectating) {
        handler.toSendPacket.allowChangeComboStatus = Network::SELECT_COMBO_SELECTED;
        mgr.voteState = COMBO_SELECTED;
    } else {
        mgr.voteState = COMBO_SELECTION;
        handler.toSendPacket.allowChangeComboStatus = Network::SELECT_COMBO_SELECTING;
        FreeComboPages();
        page->AddPageLayer(PAGE_CHARACTER_SELECT, 0);
    }
    vote.EndStateAnimated(0, delay);
}
kmCall(0x80643da0, PreventVoteChangeSection);

bool OnComboPicked() {
    Mgr& mgr = System::sInstance->ottMgr;
    if (mgr.voteState != COMBO_SELECTION) return false;
    mgr.voteState = COMBO_SELECTED;
    Network::ExpSELECTHandler& handler = Network::ExpSELECTHandler::Get();
    const SectionParams* params = SectionMgr::sInstance->sectionParams;
    for (u32 i = 0; i < params->localPlayerCount && i < 2; ++i) {
        handler.toSendPacket.playersData[i].character = params->characters[i];
        handler.toSendPacket.playersData[i].kart = params->karts[i];
    }
    handler.toSendPacket.allowChangeComboStatus = Network::SELECT_COMBO_SELECTED; //after the combos: the network thread may send it at any moment
    return true;
}

static void FixAfterDrift(Pages::Menu& menu, PageId id, PushButton& button) {  // the drift page of a console with one player; two: CommonUI.cpp
    if (OnComboPicked()) {
        menu.EndStateAnimated(0, 0.0f);
        id = PAGE_SELECT_STAGE_MGR; //once more: its "please wait" screen
    }
    menu.LoadNextPageById(id, button);
}
kmCall(0x8084e698, FixAfterDrift); //on to the cup select
kmCall(0x8084e684, FixAfterDrift); //a battle's: to the arenas
// kmCall(0x8084b7d4, FixAfterDrift);

//OPTIONS
static void MuteKartSounds(Audio::EngineMgr* mgr, Audio::KartActor* actor) {
    mgr->Init(actor);
    if(System::sInstance->IsContext(PULSAR_MODE_OTT) && !actor->isLocal && Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_RADIO_OTTSOUNDS) == false) {
        actor->isGhost = true;
    }
}
kmCall(0x80707620, MuteKartSounds);

bool AreOthersMuted() { //IO/FastLoads.cpp asks this too
    return System::sInstance->IsContext(PULSAR_MODE_OTT) && Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_RADIO_OTTSOUNDS) == false;
}
static bool MuteCharSounds(Kart::Link* link) {
    const u32 bitfield = link->pointers->kartStatus->bitfield4;
    if(AreOthersMuted()) {
        return !(bitfield & 0x2); //isLocal
    }
    return bitfield & 0x40; //isGhost
}
kmCall(0x80716208, MuteCharSounds);

static bool MutePositionTracker(CtrlRaceRankNum& tracker) { 
    asmVolatile(bctrl;);
    register bool isInactive;
    asm(mr isInactive, r3;);
    if(System::sInstance->IsContext(PULSAR_MODE_OTT) && !isInactive) {
        isInactive = !Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_RADIO_OTTSOUNDS);
    }
    return isInactive;
}
kmCall(0x807F4AC4, MutePositionTracker);
kmCall(0x807f4b00, MutePositionTracker);

static void ClearContextsUponWFCDisconnect() {
    Pulsar::System* system = Pulsar::System::sInstance;
    SectionId id = SectionMgr::sInstance->curSection->sectionId;

    // Single-player menu
    const bool isSinglePlayerMenu = (id == SECTION_SINGLE_P_FROM_MENU);

    // Local splitscreen multiplayer menu
    const bool isLocalMultiplayerMenu = (id == SECTION_LOCAL_MULTIPLAYER);

    if (isSinglePlayerMenu || isLocalMultiplayerMenu) {
        // Reset OTT context the same way StartWW does
        system->context = 0;
        system->UpdateContext();
    }
}

SectionLoadHook clearContext(ClearContextsUponWFCDisconnect);

//Hide Names part of battleglitch

}//namespace OTT
}//namespace Pulsar
//TO DO:
//time diff

//OPTIONS:
//Mute position tracker, mute other players, allow change combo after vote (host only)
