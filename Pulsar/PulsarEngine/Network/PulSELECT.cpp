#include <kamek.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKSYS/RKSYSMgr.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>
#include <PulsarSystem.hpp>
#include <Gamemodes/KO/KOMgr.hpp>
#include <Network/Network.hpp>
#include <Network/PulSELECT.hpp>
#include <Settings/Settings.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/BattleArenas.hpp>
#include <Network/GPReport.hpp>
#include <DirectJoin/LateJoin.hpp>
#include <UI/ExtendedTeamSelect/VoteTeams.hpp>
#include <Network/PacketExpansion.hpp> //the last of the headers: it leaves everything after it packed on single bytes


namespace Pulsar {
namespace Network {

void BeforeSELECTSend(RKNet::PacketHolder<PulSELECT>* packetHolder, PulSELECT* src, u32 len) { //len is sizeof(RKNet::SELECTPacket) by default
    register u8 destAid;
    asm(mr destAid, r29;);
    const System* system = System::sInstance;
    const Network::Mgr& netMgr = system->netMgr;
    const u32 blockingCount = system->GetInfo().GetTrackBlocking();
    const u32 writeCount = (blockingCount < MAX_TRACK_BLOCKING) ? blockingCount : MAX_TRACK_BLOCKING;
    src->blockedTrackCount = static_cast<u8>(writeCount);
    src->curBlockingArrayIdx = netMgr.curBlockingArrayIdx;
    for (u32 i = 0; i < writeCount; ++i) {
        src->blockedTracks[i] = (netMgr.lastTracks != nullptr) ? static_cast<u16>(netMgr.lastTracks[i]) : 0xFFFF;
    }
    for (u32 i = writeCount; i < MAX_TRACK_BLOCKING; ++i) {
        src->blockedTracks[i] = 0xFFFF;
    }
    if (!system->IsContext(PULSAR_CT)) {
        const u8 vanillaWinning = CupsConfig::ConvertTrack_PulsarIdToRealId(static_cast<PulsarId>(src->pulWinningTrack));
        src->winningCourse = vanillaWinning;
        const u8 vanillaVote = CupsConfig::ConvertTrack_PulsarIdToRealId(static_cast<PulsarId>(src->pulVote));
        src->playersData[0].courseVote = vanillaVote;
        src->playersData[1].courseVote = vanillaVote;
    }
    //A friend room's battles, too (2026-12-20): Combo Change After Vote needs the part after the game's. For older betas it changes nothing: the arenas' ids
    //are the same in both parts
    const RKNet::RoomType roomType = RKNet::Controller::sInstance->roomType;
    if (system->IsContext(PULSAR_CT) || roomType == RKNet::ROOMTYPE_FROOM_HOST || roomType == RKNet::ROOMTYPE_FROOM_NONHOST) len = sizeof(PulSELECT);
    const RKSYS::Mgr* save = RKSYS::Mgr::sInstance;
    const RKSYS::LicenseMgr& license = save->licenses[save->curLicenseId];
    src->vr = license.vr.points;
    src->br = license.br.points;
    PulSELECT withTeams; //the host's, at a vote where it can change the Extended Teams
    if (UI::VoteTeams::FillPacket(withTeams, *src, destAid)) src = &withTeams;
    packetHolder->Copy(src, len);
}
kmCall(0x80661040, BeforeSELECTSend);

//A track this vote can be about: a race's, or a place with an arena in a battle
static bool IsCourseOfVote(const ExpSELECTHandler& handler, u32 id) {
    if (handler.mode == RKNet::ONLINEMODE_PUBLIC_BATTLE || handler.mode == RKNet::ONLINEMODE_PRIVATE_BATTLE) return BattleArenas::IsArena(id);
    return CupsConfig::sInstance->IsRaceTrack(id);
}

static u8 GetExistingVariant(const ExpSELECTHandler& handler, u32 id, u8 variantIdx) { //the main version for a number the track has no version for
    if (!IsCourseOfVote(handler, id) || CupsConfig::IsReg(static_cast<PulsarId>(id)) || variantIdx > CupsConfig::sInstance->GetTrack(static_cast<PulsarId>(id)).variantCount) return 0;
    return variantIdx;
}

//Another console's vote is only taken when this pack has its track: any other one is a random vote (0xFF; 0x43 is no vote yet)
static void CheckVote(const ExpSELECTHandler& handler, PulSELECT& packet) {
    if (packet.pulVote != 0x43 && !IsCourseOfVote(handler, packet.pulVote)) packet.pulVote = 0xFF;
    for (int i = 0; i < 2; ++i) packet.voteVariantIdx[i] = GetExistingVariant(handler, packet.pulVote, packet.voteVariantIdx[i]);
    packet.variantIdx = GetExistingVariant(handler, packet.pulWinningTrack, packet.variantIdx);
}

//Whether the draw this console has can be raced: a track of this pack, whose vote it was, and a console or none (0xFF) for each player. A guest repeats the host's draw whatever it is, as the host
//waits for that, but it doesn't start a race with a draw that isn't one: it waits until the host is gone, and then somebody else draws, or until the vote's time is up
static bool IsDrawValid(const ExpSELECTHandler& handler) {
    const PulSELECT& draw = handler.toSendPacket;
    for (int i = 0; i < 12; ++i) if (draw.playerIdToAid[i] >= 12 && draw.playerIdToAid[i] != 0xFF) return false;
    return draw.winningVoterAid < 12 && IsCourseOfVote(handler, draw.pulWinningTrack);
}

static void AfterSELECTReception(PulSELECT* unused, PulSELECT* src, u32 len) {
    register ExpSELECTHandler* handler;
    asm(mr handler, r18;);
    register u8 aid;
    asm(mr aid, r19;);
    PulSELECT& dest = handler->receivedPackets[aid];
    register RKNet::PacketHolder<PulSELECT>* holder;
    asm(mr holder, r27);
    if (holder == nullptr || holder->packetSize != sizeof(PulSELECT)) { //what follows the packet is an older one's
        src->vr = 0;
        src->br = 0;
    }
    if (holder != nullptr && holder->packetSize == sizeof(RKNet::SELECTPacket)) {
        const u16 pulWinning = CupsConfig::ConvertTrack_RealIdToPulsarId(static_cast<CourseId>(src->winningCourse));
        src->pulWinningTrack = pulWinning; //this is safe because src is a ptr to the buffer of holder which is always big enough
        const u16 pulVote = CupsConfig::ConvertTrack_RealIdToPulsarId(static_cast<CourseId>(src->playersData[0].courseVote));
        src->pulVote = pulVote;
        /*
            A vanilla sized packet carries none of the Pulsar tail, so everything past the
            vanilla struct is whatever the holder buffer happened to hold. Left alone, that
            stale byte becomes this aid's "chosen variant" if they win the vote.
        */
        src->voteVariantIdx[0] = 0;
        src->voteVariantIdx[1] = 0;
        src->allowChangeComboStatus = SELECT_COMBO_DISABLED;
        src->comboMark = 0;
        src->blockedTrackCount = 0;
        src->curBlockingArrayIdx = 0;
        for (u32 i = 0; i < MAX_TRACK_BLOCKING; ++i) {
            src->blockedTracks[i] = 0xFFFF;
        }
    }
    CheckVote(*handler, *src);

    System* system = System::sInstance;
    if (system != nullptr && holder != nullptr && holder->packetSize == sizeof(PulSELECT)) {
        Network::Mgr& netMgr = system->netMgr;
        const u32 localBlockingCount = system->GetInfo().GetTrackBlocking();

        if (localBlockingCount > 0 && netMgr.lastTracks != nullptr && src->blockedTrackCount > 0) {
            u32 localCount = 0;
            for (u32 i = 0; i < localBlockingCount; ++i) {
                if (netMgr.lastTracks[i] != PULSARID_NONE) localCount++;
            }

            u32 srcCount = 0;
            const u32 checkCount = (src->blockedTrackCount < localBlockingCount) ? src->blockedTrackCount : localBlockingCount;
            for (u32 i = 0; i < checkCount; ++i) {
                if (src->blockedTracks[i] != 0xFFFF) srcCount++;
            }

            bool shouldSync = false;
            const RKNet::Controller* controller = RKNet::Controller::sInstance;
            if (controller != nullptr) {
                const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
                if (sub.localAid == sub.hostAid) {
                    // I am host, sync if client has more info
                    if (srcCount > localCount) shouldSync = true;
                } else {
                    // I am client
                    if (aid == sub.hostAid) {
                        // Sync from host if they have at least as much info as me
                        if (srcCount >= localCount) shouldSync = true;
                    } else {
                        // Sync from other clients only if I am empty
                        if (localCount == 0 && srcCount > 0) shouldSync = true;
                    }
                }
            }

            if (shouldSync) {
                const u32 copyCount = (src->blockedTrackCount < localBlockingCount) ? src->blockedTrackCount : localBlockingCount;
                for (u32 i = 0; i < copyCount; ++i) {
                    netMgr.lastTracks[i] = static_cast<PulsarId>(src->blockedTracks[i]);
                }
                netMgr.curBlockingArrayIdx = src->curBlockingArrayIdx % localBlockingCount;
            }
        }
    }
    if (holder != nullptr && holder->packetSize == sizeof(PulSELECT)) UI::VoteTeams::ReadPacket(*src, aid, handler->toSendPacket);
    memcpy(&dest, src, sizeof(PulSELECT));
}
kmCall(0x80661130, AfterSELECTReception);

u8 ExpSELECTHandler::GetVoteVariantIdx(u8 aid, u8 hudSlotId) const {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (controller == nullptr || aid >= 12 || hudSlotId >= 2) return 0;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];

    if (aid == sub.localAid) return this->toSendPacket.voteVariantIdx[hudSlotId];
    return this->receivedPackets[aid].voteVariantIdx[hudSlotId];
}

static u8 GetEngineClass(const ExpSELECTHandler& select) {
    if (select.toSendPacket.phase != 0) return select.toSendPacket.engineClass;
    return 0;
}
kmBranch(0x8066048c, GetEngineClass);

static u16 GetWinningCourse(const ExpSELECTHandler& select) {
    if (select.toSendPacket.phase == 2 && IsDrawValid(select)) return select.toSendPacket.pulWinningTrack;
    else return 0xFF;
}
kmBranch(0x80660450, GetWinningCourse);

static bool IsTrackDecided(const ExpSELECTHandler& select) {
    return select.toSendPacket.pulWinningTrack != 0xFF;
}
//kmBranch(0x80660d40, IsTrackDecided); never called


PulsarId FixRandom(Random& random) {
    return CupsConfig::sInstance->RandomizeTrack();
}
kmCall(0x80661f34, FixRandom);

void ExpSELECTHandler::DecideTrack(ExpSELECTHandler& self) {
    Random random;
    System* system = System::sInstance;
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    RKNet::Controller* controller = RKNet::Controller::sInstance;
    RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    const u8 hostAid = controller->subs[controller->currentSub].hostAid;
    const RKNet::OnlineMode mode = self.mode;

    //Host Always Wins, unless the host's Game Mode is a Mogi or a Battle (Mgr::IsHostAlwaysWins): the host's track, a random one (as below)
    //for a random vote. From 2026-12-14 to 2026-12-18 a friend room battle had it too (the host's arena); the user then turned it off there
    const bool isFriendBattle = mode == RKNet::ONLINEMODE_PRIVATE_BATTLE;
    //(the room's setting since its start, not this console's own: that may be a new host's, HostSwitch.hpp)
    if ((mode == RKNet::ONLINEMODE_PRIVATE_VS || isFriendBattle) && system->IsContext(PULSAR_HAW) && !system->IsContext(PULSAR_MODE_KO)) {
        self.toSendPacket.winningVoterAid = hostAid;
        u16 hostVote = self.toSendPacket.pulVote;
        if (hostVote == 0xFF) hostVote = isFriendBattle ? BattleArenas::PickRandomPlace(random) : cupsConfig->RandomizeTrack();
        self.toSendPacket.pulWinningTrack = hostVote;
        if(self.toSendPacket.pulVote == 0xFF) self.toSendPacket.variantIdx = cupsConfig->RandomizeVariant(static_cast<PulsarId>(hostVote));
        else self.toSendPacket.variantIdx = self.toSendPacket.voteVariantIdx[0];
    }
    else {
        const bool isCT = system->IsContext(PULSAR_CT);
        const u32 availableAids = sub.availableAids; //in a knockout only those still in (DecideTrackAndPlaces)
        u8 aids[12];
        u8 newVotesAids[12]; //only used for track blocking
        PulsarId votes[12];
        bool votedRandom[12];
        for(u8 i = 0; i < 12; ++i) votedRandom[i] = false;
        int playerCount = 0;
        int newVoters = 0;
        for (u8 aid = 0; aid < 12; ++aid) {
            if ((1 << aid & availableAids) == 0) continue;
            aids[playerCount] = aid;
            ++playerCount;

            PulsarId aidVote = static_cast<PulsarId>(aid == sub.localAid ? self.toSendPacket.pulVote : self.receivedPackets[aid].pulVote);
            if (!IsCourseOfVote(self, aidVote)) aidVote = static_cast<PulsarId>(0xFF); //random
            if (aidVote == 0xFF) {
                votedRandom[aid] = true;
                if (isCT) aidVote = cupsConfig->RandomizeTrack();
                else {
                    const bool isVS = (mode == RKNet::ONLINEMODE_PRIVATE_VS || mode == RKNet::ONLINEMODE_PUBLIC_VS);
                    const bool isBattle = (mode == RKNet::ONLINEMODE_PRIVATE_BATTLE || mode == RKNet::ONLINEMODE_PUBLIC_BATTLE);
                    u32 next;
                    if (isBattle) next = BattleArenas::PickRandomPlace(random); //any of the arenas (SlotExpansion/BattleArenas.hpp)
                    else {
                        const u32 trackCount = isVS ? 32 : 10;
                        next = random.NextLimited(trackCount);
                        const CourseId prev = Racedata::sInstance->racesScenario.settings.courseId;
                        if (next == prev) { //prevent repeats
                            const u32 offsetTrick = trackCount - 1;
                            const u32 offset = random.NextLimited(trackCount - 1);
                            next = offset + next + 1;
                            if (offsetTrick < next) next -= offsetTrick - 1;
                        }
                    }
                    aidVote = static_cast<PulsarId>(next);
                }
            }
            votes[aid] = aidVote;
            if (isCT) {
                bool isRepeatVote = false;
                for (int i = 0; i < system->GetInfo().GetTrackBlocking(); ++i) {
                    if (system->netMgr.lastTracks[i] == aidVote) {
                        isRepeatVote = true;
                    }
                }
                if (!isRepeatVote) {
                    newVotesAids[newVoters] = aid;
                    ++newVoters;
                }
            }
        }
        u8 winner;
        if (newVoters > 0) winner = newVotesAids[random.NextLimited(newVoters)];
        else winner = aids[random.NextLimited(playerCount)];
        PulsarId vote = static_cast<PulsarId>(votes[winner]);
        self.toSendPacket.winningVoterAid = winner;
        self.toSendPacket.pulWinningTrack = vote;
        u8 winnerVariant;
        if (votedRandom[winner]) winnerVariant = cupsConfig->RandomizeVariant(vote);
        else if (winner == sub.localAid) winnerVariant = self.toSendPacket.voteVariantIdx[0];
        else winnerVariant = self.receivedPackets[winner].voteVariantIdx[0];
        self.toSendPacket.variantIdx = winnerVariant;
        if (isCT) {
            const u32 blockingCount = system->GetInfo().GetTrackBlocking();
            if (blockingCount != 0 && system->netMgr.lastTracks != nullptr) {
                system->netMgr.lastTracks[system->netMgr.curBlockingArrayIdx] = vote;
                system->netMgr.curBlockingArrayIdx = (system->netMgr.curBlockingArrayIdx + 1) % blockingCount;
            }
        }

        ReportU32(
            "wl:mkw_select_course", static_cast<u32>(vote));
        ReportU32("wl:mkw_select_cc", static_cast<u32>(GetEngineClass(self)));
    }
}

//The draw, and right after it the places of the race's players, in a knockout among those still in
static void DecideTrackAndPlaces(ExpSELECTHandler& self) {
    RKNet::SELECTHandler& handler = reinterpret_cast<RKNet::SELECTHandler&>(self);
    const System* system = System::sInstance;
    if (self.mode == RKNet::ONLINEMODE_PRIVATE_VS && system->IsContext(PULSAR_MODE_KO)) {
        {
            const KO::Mgr::OnlyThoseIn onlyThoseIn(*system->koMgr);
            ExpSELECTHandler::DecideTrack(self);
        }
        const KO::Mgr::OnlyThoseIn onlyThoseIn(*system->koMgr); //anew: the network's thread may have been there meanwhile
        handler.AllocatePlayerIdsToAids();
    }
    else {
        ExpSELECTHandler::DecideTrack(self);
        handler.AllocatePlayerIdsToAids();
    }
}
kmCall(0x80661490, DecideTrackAndPlaces);
kmWrite32(0x80661498, 0x60000000); //the game's own call for the places

//Patches GetWinningCOURSE call so that non-hosts prepare the correct track
CourseId SetCorrectSlot(ExpSELECTHandler* select) {
    CourseId id = reinterpret_cast<RKNet::SELECTHandler*>(select)->GetWinningCourse();
    if (select->toSendPacket.engineClass != 0) id = CupsConfig::sInstance->GetCorrectTrackSlot();
    const System* system = System::sInstance;
    if (system->IsContext(PULSAR_MODE_KO) && system->koMgr->isSpectating) Racedata::sInstance->menusScenario.settings.gametype = GAMETYPE_ONLINE_SPECTATOR;
    return id;
}
kmCall(0x80650ea8, SetCorrectSlot);

static void SetCorrectTrack(ArchiveMgr* root, PulsarId winningCourse) {
    CupsConfig* cupsConfig = CupsConfig::sInstance;
    System* system = System::sInstance;
    RKNet::Controller* controller = RKNet::Controller::sInstance;
    RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    Network::ExpSELECTHandler& handler = Network::ExpSELECTHandler::Get();
    const Network::PulSELECT* select;
    const u8 hostAid = sub.hostAid;
    const bool isHost = (hostAid == sub.localAid);
    if (isHost)
        select = &handler.toSendPacket;
    else
        select = &handler.receivedPackets[hostAid];

    if (!isHost && system->IsContext(PULSAR_CT)) {
        const u32 blockingCount = system->GetInfo().GetTrackBlocking();
        if (blockingCount != 0 && system->netMgr.lastTracks != nullptr) {
            const u32 writeIdx = system->netMgr.curBlockingArrayIdx;
            const u32 prevIdx = (writeIdx + blockingCount - 1) % blockingCount;
            if (system->netMgr.lastTracks[prevIdx] != winningCourse) {
                system->netMgr.lastTracks[writeIdx] = winningCourse;
                system->netMgr.curBlockingArrayIdx = (writeIdx + 1) % blockingCount;
            }
        }
    }

    cupsConfig->SetWinning(winningCourse, select->variantIdx);
    //A battle arena's place can be an id the game has no course for (past 0x29, SlotExpansion/BattleArenas.hpp): this early load asks the
    //game's course name of the id it's given, so it gets the slot's. The race doesn't reuse it anyway (SlotExpansion.cpp, 0x805407d4)
    CourseId preload = static_cast<CourseId>(winningCourse);
    if (BattleArenas::IsArena(winningCourse)) preload = BattleArenas::GetSlot(winningCourse);
    root->RequestLoadCourseAsync(preload);
}
kmCall(0x80644414, SetCorrectTrack);

//Overwrites CC rules: every race in the pack's rooms (CT context: regionals and friend rooms) is 150cc, at the user's request. The host
//page's CC setting is gone, and the pack's 100cc/150cc odds (Info::GetProb100/GetProb150) are no longer used. Other rooms (battles) keep
//the game's own rule. The room's host decides, so a host on an older build can still pick another CC
static void DecideCC(ExpSELECTHandler& handler) {
    if (!System::sInstance->IsContext(PULSAR_CT)) reinterpret_cast<RKNet::SELECTHandler&>(handler).DecideEngineClass();
    else handler.toSendPacket.engineClass = 2; //1 100, 2 150, 3 mirror
}
kmCall(0x80661404, DecideCC);

//The race's engine class in a friend room's VS GP. The game keeps the one of the GP's first vote (SectionParams' onlineParams.engineClass,
//stored by Pages::SELECTStageMgr::SetModeTypes) and gives every later race of the GP that one, not the vote's. A console that came into the
//GP after its start (the late join, DirectJoin/LateJoin.hpp) has none kept (LateJoin's ApplyVoteState empties the online params), and its
//races went with what the live view's set-up had left in the race's settings: 100cc (Racedata::ResetScenarios), to the GP's end. Players
//saw it (2026-12-21, the user: "according to players it's 100cc", "it changes when a player joins mid race"). Such a console takes the
//engine class of the vote it is in, which is the host's (a guest copies it before its vote counts as prepared), and keeps it for the GP
static bool IsSELECTEngineClass(u32 engineClass) { return engineClass >= 1 && engineClass <= 3; } //1 100cc, 2 150cc, 3 mirror

void KeepGPEngineClass(Pages::SELECTStageMgr& page) { //right after the game's SetModeTypes (KO/KOMisc.cpp's call of it, 80650494)
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    const SectionId section = sectionMgr->curSection->sectionId;
    if (section != SECTION_P1_WIFI_FROOM_VS_VOTING && section != SECTION_P1_WIFI_FROOM_TEAMVS_VOTING
        && section != SECTION_P2_WIFI_FROOM_VS_VOTING && section != SECTION_P2_WIFI_FROOM_TEAMVS_VOTING) return; //the votes the game keeps it for
    OnlineParams& online = sectionMgr->sectionParams->onlineParams;
    if (online.currentRaceNumber <= 0 || IsSELECTEngineClass(online.engineClass)) return;
    const ExpSELECTHandler& handler = ExpSELECTHandler::Get();
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    u32 engineClass = handler.toSendPacket.engineClass;
    if (!IsSELECTEngineClass(engineClass)) engineClass = handler.receivedPackets[controller->subs[controller->currentSub].hostAid].engineClass;
    if (!IsSELECTEngineClass(engineClass) && System::sInstance->IsContext(PULSAR_CT)) engineClass = 2; //the pack's rule (DecideCC)
    if (!IsSELECTEngineClass(engineClass)) return;
    OS::Report("Late join: the GP's engine class is the vote's, %d\n", engineClass);
    online.engineClass = engineClass;
    page.engineClass = engineClass;
}


void* Get() {
    register u8 aid;
    asm(mr aid, r29;);
    register ExpSELECTHandler* select;
    asm(mr select, r28;);

    return reinterpret_cast<u8*>(&select->receivedPackets[aid]) - 0x40;
}
kmCall(0x80661340, Get);

/*
void ProperCopyIdToAid(void* dest, u8 winningAid, u32 availableAids) {
    register ExpSELECTHandler* select;
    asm(mr select, r24;);
    register PulSELECT* recvPacket;

    u16 winningCourse = recvPacket->winningCourse;

    select->toSendPacket.winningCourse = winningCourse;
    select->toSendPacket.winningVoterAid = winningAid;

    register u8 aid;
    asm(mr aid, r25;);
    memcpy(dest, &recvPacket->playerIdToAid, 12);

}
//kmCall(0x8066187c, ProperCopyIdToAid);
*/

/*
asmFunc PatchProcess() { //r24 = handler
    ASM(
        nofralloc;
    lwz r27, ExpSELECTHandler.receivedPackets(r24);
    subi r28, r27, 0x40;
    blr;
        )
}
kmCall(0x80661524, PatchProcess);
*/
//kmWrite8(0x80661913, sizeof(PulSELECT));
//kmWrite8(0x8066191b, sizeof(PulSELECT));

asmFunc PatchImport() { //r18 = handler
    ASM(
        nofralloc;
    mulli r0, r19, sizeof(PulSELECT);
    lwz r6, ExpSELECTHandler.receivedPackets(r18);
    add r6, r6, r0;
    subi r6, r6, 0x40;
    blr;
        )
}
kmCall(0x80661140, PatchImport);

GetRecvPulSELECTPacket(0x80660508);
GetRecvPulSELECTPacket(0x80660558);
GetRecvPulSELECTPacket(0x806605f4);
GetRecvPulSELECTPacket(0x8066063c);



//u8 -> u16 expansion; if the line is commented out, the function is never called/if you want to call it yourself, make sure to uncomment the line
//CourseVote u8 -> u16 different location
//Get
//GetCourseVote
u16 GetTrack(const ExpSELECTHandler& handler, u8 aid, u8 hudSlotId, register void* subR6) {
    register RKNet::ControllerSub* sub;
    asm(addi sub, subR6, 0x38);
    if (sub->localAid == aid) return handler.toSendPacket.pulVote;
    else return handler.receivedPackets[aid].pulVote;
}
kmBranch(0x80660574, GetTrack);

//EveryoneHasVoted
//kmWrite32(0x80660de0, 0xA0030000 + offsetof(PulSELECT, pulLocalVotes));
//PrepareAndExportPacket
kmWrite32(0x8066141c, 0xA01C0000 + offsetof(ExpSELECTHandler, toSendPacket) + offsetof(PulSELECT, pulVote));
//ProcessNewPacketVoting
//kmWrite32(0x80661810, 0xA0180000 + offsetof(PulSELECT, pulVote));
//kmWrite32(0x806618e4, 0xA01C0000 + offsetof(PulSELECT, pulVote) + 0x40);

//Decide Track
kmWrite32(0x80661e90, 0xA01F0000 + offsetof(ExpSELECTHandler, toSendPacket) + offsetof(PulSELECT, pulVote)); //extsb -> lhz
asmFunc PatchDecide() { //r31 = handler
    ASM(
        mulli r0, r4, sizeof(PulSELECT);
    lwz r3, ExpSELECTHandler.receivedPackets(r31);
    add r3, r3, r0;
    lhz r0, PulSELECT.pulVote(r3);
        )
}
kmCall(0x80661ef0, PatchDecide);

struct GPRules {
    bool hasCombo;
    bool isComboAllowed;
    bool hasKO;
    bool alwaysFinal;
    u8 koPerRace;
    u8 racesPerKO;
};
static GPRules gpRules;
void NoteGPRules(const PulSELECT& host, bool isKO) {
    gpRules.hasCombo = true;
    gpRules.isComboAllowed = host.allowChangeComboStatus != SELECT_COMBO_DISABLED;
    if (!isKO || host.racesPerKO == 0) return;
    gpRules.hasKO = true;
    gpRules.koPerRace = host.koPerRace;
    gpRules.racesPerKO = host.racesPerKO;
    gpRules.alwaysFinal = host.alwaysFinal;
}
void ForgetGPRules() { gpRules.hasCombo = gpRules.hasKO = false; }

//Set
//InitPackets
void InitPatch() {
    register ExpSELECTHandler* select;
    asm(mr select, r31;);
    select->toSendPacket.pulVote = 0x43;
    select->toSendPacket.pulWinningTrack = 0xff;
    select->toSendPacket.voteVariantIdx[0] = 0;
    select->toSendPacket.voteVariantIdx[1] = 0;
    const Settings::Mgr& settings = Settings::Mgr::Get();
    bool allowChangeCombo; //Combo Change After Vote: the room goes by its host's. In a worldwide only Online TT's have it
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (controller->roomType == RKNet::ROOMTYPE_VS_REGIONAL || controller->roomType == RKNet::ROOMTYPE_JOINING_REGIONAL) allowChangeCombo = true;
    else {
        const bool isSet = gpRules.hasCombo ? gpRules.isComboAllowed : settings.GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_RADIO_OTTCHANGECOMBO) != 0;
        allowChangeCombo = System::sInstance->IsContext(PULSAR_MODE_OTT) && isSet;
    }
    select->toSendPacket.allowChangeComboStatus = allowChangeCombo; //Online TT's only since 2026-12-21: in the other modes it stays off (OnlineTT.cpp)
    select->toSendPacket.comboMark = comboAfterVoteMark;
    select->toSendPacket.koPerRace = settings.GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_SCROLL_KOPERRACE) + 1;
    select->toSendPacket.racesPerKO = settings.GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_SCROLL_RACESPERKO) + 1;
    select->toSendPacket.alwaysFinal = settings.GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_RADIO_KOFINAL) == KOSETTING_FINAL_ALWAYS;
    if (gpRules.hasKO) {
        select->toSendPacket.koPerRace = gpRules.koPerRace;
        select->toSendPacket.racesPerKO = gpRules.racesPerKO;
        select->toSendPacket.alwaysFinal = gpRules.alwaysFinal;
    }
    for (int aid = 0; aid < 12; ++aid) {
        PulSELECT& cur = select->receivedPackets[aid];
        cur.pulVote = 0x43;
        cur.pulWinningTrack = 0xff;
        cur.voteVariantIdx[0] = 0;
        cur.voteVariantIdx[1] = 0;
        cur.vr = 0;
        cur.br = 0;
        cur.allowChangeComboStatus = SELECT_COMBO_DISABLED; //the packets' memory comes as it is
        cur.comboMark = 0;
        reinterpret_cast<RKNet::SELECTHandler*>(select)->ResetPacket(select->receivedPackets[aid]);
    }
    //The late join (DirectJoin/LateJoin.hpp): at the first vote of a console that came into the room's races halfway, the points it
    //had when it left them before, if it did. The game has just set these from the last race, which this console wasn't in
    u16 points[2] = { select->toSendPacket.playersData[0].sumPoints, select->toSendPacket.playersData[1].sumPoints };
    DirectJoin::LateJoin::RestorePoints(points[0], points[1]);
    select->toSendPacket.playersData[0].sumPoints = points[0];
    select->toSendPacket.playersData[1].sumPoints = points[1];
}
kmCall(0x806600ec, InitPatch);
kmPatchExitPoint(InitPatch, 0x806601bc);
//SetPlayerData
asmFunc SetPlayerDataPatch(register ExpSELECTHandler* select, u8 r4, u8 r5, u8 r6, register u8 hudSlotId) { //r3 = handler, r0 = hudslot * sizeof(SELECTPlayerData)
    ASM(
        rlwinm r0, r7, 3, 0, 28; //default
    sth r6, ExpSELECTHandler.toSendPacket + PulSELECT.pulVote(r3);
        )
}
kmBranch(0x80660750, SetPlayerDataPatch);
kmPatchExitPoint(SetPlayerDataPatch, 0x80660754);

//ResetSendPacket
//kmWrite32(0x80660908, 0xB3B80000 + offsetof(PulSELECT, pulLocalVotes));

//Fixes
kmWrite32(0x806440c0, 0x2c030100); //if id >= 0x100 or id <= 31 -> correct courseId
kmWrite32(0x806440c8, 0x40a00020);
kmWrite32(0x8064411c, 0x2c0300FF); //cmpwi 0xFFFF -> 0xFF for battle
kmWrite32(0x80644150, 0x386000ff); //li r3, 0xFF for battle
kmWrite32(0x80644154, 0x2c0300FF); //cmpwi 0xFFFF -> 0xFF for battle
kmWrite32(0x80644338, 0x2C0300FF); //cmpwi 0xFFFF -> 0xFF
kmWrite32(0x8064433c, 0x418200dc);


//Winning course u8->u16
//Get
//EveryoneHasAccurateAidPidMap
//kmWrite32(0x80660e54, 0xA003003C); //extsb -> lhz
//kmWrite32(0x80660e58, 0x2c0000ff); //cmpwi 0xFFFF -> 0xFF
//PrepareAndExportPacket
kmWrite32(0x80661480, 0xA01C0000 + offsetof(ExpSELECTHandler, toSendPacket) + offsetof(PulSELECT, pulWinningTrack)); //extsb -> lhz
kmWrite32(0x80661484, 0x2c0000ff); //cmpwi 0xFFFF -> 0xFF

//ProcessNewPacketVoting
//kmWrite32(0x80661648, 0xa0780000 + offsetof(ExpSELECTHandler, toSendPacket) + offsetof(PulSELECT, pulWinningTrack)); //extsb -> lhz
//kmWrite32(0x8066164c, 0x2c0300ff); //cmpwi 0xFFFF -> 0xFF
//kmWrite32(0x80661658, 0xA01C0000 + offsetof(PulSELECT, pulWinningTrack) + 0x40); //extsb -> lhz
//kmWrite32(0x80661754, 0xA0180000 + offsetof(ExpSELECTHandler, toSendPacket) + offsetof(PulSELECT, pulWinningTrack)); //extsb -> lhz
//kmWrite32(0x80661758, 0x2c0000ff); //cmpwi 0xFFFF -> 0xFF

//DecideTrack
kmWrite32(0x80661f0c, 0xA01F0000 + offsetof(ExpSELECTHandler, toSendPacket) + offsetof(PulSELECT, pulWinningTrack)); //extsb -> lhz
kmWrite32(0x80661f10, 0x2c0000ff); //cmpwi 0xFFFF -> 0xFF

//Store
//InitPackets
kmWrite32(0x80660018, 0x386000ff);
kmWrite32(0x80660020, 0xB07F0000 + offsetof(ExpSELECTHandler, toSendPacket) + offsetof(PulSELECT, pulWinningTrack));
//kmWrite32(0x80660150, 0xB3D50000 + offsetof(PulSELECT, pulWinningTrack) + 0x40);


//ResetSendPacket
//kmWrite32(0x80660924, 0xB07F003C);
//ProcessNewPacketVoting
//kmWrite32(0x80661878, 0xB0D80000 + offsetof(ExpSELECTHandler, toSendPacket) + offsetof(PulSELECT, pulWinningTrack));
//DecideTrack
kmWrite32(0x80661e94, 0xB01F0000 + offsetof(ExpSELECTHandler, toSendPacket) + offsetof(PulSELECT, pulWinningTrack));
kmWrite32(0x80661ef4, 0xB01F0000 + offsetof(ExpSELECTHandler, toSendPacket) + offsetof(PulSELECT, pulWinningTrack));
kmWrite32(0x80661f94, 0xB3DF0000 + offsetof(ExpSELECTHandler, toSendPacket) + offsetof(PulSELECT, pulWinningTrack));
kmWrite32(0x8066200c, 0xB01F0000 + offsetof(ExpSELECTHandler, toSendPacket) + offsetof(PulSELECT, pulWinningTrack));


/*
If HOST:
Phase 0:
->Check that each aid has the same settings (battleType and teams, engineClass, selectId),
and whenever that's the case, add the aid to the AccurateRaceSettings bitfield

->If that's the case for every aid, the bitfield should be equal to the availableAids bitfield,
in which case set the phase to 1 (everyone is ready)

Phase 1:
->Check that the winning track has been calculated
->Check that each aid has the correct race settings (winning track, winner aid, playerIdToAid arr)
and whenever that's the case, add the aid to the AccuratePidMap bitfield
->If that's the case for every aid, the bitfield should be equal to the availableAids bitfield,
in which case set the phase to 2 (everyone has the vote and the winner)

If NON-HOST: only do stuff if the loop is at the host
Phase 0:
->Copy the settings (battleType and teams, engineClass, selectId) from the host packet

Phase 1:
->Check that I have voted
->Check that everyone has voted (by comparing aidsThatHaveVoted to availableAids)
->Copy the race settings from the host packet
->If the host packet's phase is 2 or more, set own's send to 2

In every case:
->Check if I'm connected to anyone
->Check that the curRecv packet has a valid vote
->If both are the case, add the curAid to aidsThatHaveVoted
->If I have received RH1 packets, set own phase to 2 as some people are already in the race  -idk when that can occur-
*/
void ProcessNewPacketVoting() {
    register ExpSELECTHandler* handler;
    asm(mr handler, r24;);
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];

    for (int aid = 0; aid < 12; ++aid) {
        const u8 localAid = sub.localAid;
        const u8 hostAid = sub.hostAid;
        const u32 aidBit = 1 << aid;
        const u32 localAidBit = 1 << localAid;
        const u32 availableAids = sub.availableAids;
        if ((aidBit & availableAids) == 0 || aid == localAid) continue;

        const PulSELECT& curRecv = handler->receivedPackets[aid];
        PulSELECT& send = handler->toSendPacket;
        const u8 myPhase = send.phase;
        if (hostAid == localAid) { //I am the HOST, I process every single packet

            if (myPhase == 0) { //check that every aid has the correct settings
                const u32 battleType = send.battleTypeAndTeams;
                if (battleType != 0) {
                    if (battleType == curRecv.battleTypeAndTeams) {
                        if (send.selectId == curRecv.selectId) {
                            if (send.engineClass == curRecv.engineClass) {
                                handler->aidsWithAccurateRaceSettings |= aidBit;
                            }
                        }
                    }

                }
                u32 accField = handler->aidsWithAccurateRaceSettings;
                u32 r0 = 0;
                if (accField != 0) {
                    if (battleType != 0) accField |= localAidBit;
                    if ((availableAids & accField) == availableAids) send.phase = 1;
                }
            }
            else if (myPhase == 1) {
                if (send.pulWinningTrack != 0xff && !IsDrawValid(*handler)) send.pulWinningTrack = 0xff; //from a worldwide's host before this one, which is gone: drawn again
                u16 winningTrack = send.pulWinningTrack;
                if (winningTrack != 0xff
                    && winningTrack == curRecv.pulWinningTrack
                    && send.winningVoterAid == curRecv.winningVoterAid) {

                    bool hasSameAidArr = true;
                    for (int i = 0; i < 12; ++i) {
                        if (send.playerIdToAid[i] != curRecv.playerIdToAid[i]) hasSameAidArr = false;
                    }
                    if (hasSameAidArr) handler->aidsWithAccurateAidPidMap |= aidBit;
                }
                u32 accField = handler->aidsWithAccurateAidPidMap;
                if (accField != 0) {
                    if (winningTrack != 0xff) accField |= localAidBit;
                    if ((availableAids & accField) == availableAids) send.phase = 2;
                }
            }
        }
        else if (hostAid == aid) { //I'm not the host and the loop is at the hostAid
            if (myPhase == 0) { //Copy the settings
                send.battleTypeAndTeams = curRecv.battleTypeAndTeams;
                send.selectId = curRecv.selectId;
                send.engineClass = curRecv.engineClass;
                if (curRecv.phase != 0) send.phase = 1;
            }
            else if (myPhase == 1) {
                u32 accField = handler->aidsThatHaveVoted;
                if (accField != 0) {
                    if (send.pulVote != 0x43) accField |= localAidBit;
                    if ((availableAids & accField) == availableAids && curRecv.pulWinningTrack != 0xff) { //a new host that hasn't drawn yet doesn't take the last one's draw away
                        const u8 winningAid = curRecv.winningVoterAid;
                        const u16 winningTrack = curRecv.pulWinningTrack;
                        if ((1 << winningAid) & availableAids == 0) {
                            handler->receivedPackets[winningAid].pulVote = winningTrack; //if the winner is dcd, fallback
                        }
                        //Copy the race settings
                        send.winningVoterAid = winningAid;
                        send.pulWinningTrack = winningTrack;
                        send.variantIdx = curRecv.variantIdx; //its version, should this console become the host (a worldwide goes on without its first one)
                        for (int i = 0; i < 12; ++i) {
                            send.playerIdToAid[i] = curRecv.playerIdToAid[i];
                        }
                    }
                }
                if (curRecv.phase > 1) send.phase = 2;
            }
        }

        bool isConnectedToAnyone = false; //the game calls IsConnectedToAnyone again (it was called outside of the loop), presumably in case there was an interrupt?
        if ((localAidBit & sub.availableAids) != 0 && sub.connectionCount > 1) isConnectedToAnyone = true;

        u32 accField = handler->hasNewSELECT;
        if (isConnectedToAnyone) {
            accField |= localAidBit;
            if ((availableAids & accField) != availableAids) isConnectedToAnyone = false;
        }
        if (isConnectedToAnyone && curRecv.pulVote != 0x43) handler->aidsThatHaveVoted |= aidBit;
        if (handler->hasNewRACEHEADER_1 != 0) send.phase = 2; //people have already progressed?
    }
    //Everybody has the draw, the host says, but this console has none it can race: it goes on waiting for one, so that the next host's gets here, too (a worldwide goes on without its host)
    if (handler->toSendPacket.phase == 2 && handler->hasNewRACEHEADER_1 == 0 && !IsDrawValid(*handler)) handler->toSendPacket.phase = 1;
}
kmCall(0x80661520, ProcessNewPacketVoting);
kmPatchExitPoint(ProcessNewPacketVoting, 0x80661920);

}//namespace Network
}//namespace Pulsar