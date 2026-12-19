#include <kamek.hpp>
#include <DirectJoin/LateJoin.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <Network/RoomKey.hpp>
#include <Network/Network.hpp>
#include <PulsarSystem.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/USER.hpp>
#include <MarioKartWii/Race/RaceData.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Section/SectionParams.hpp>
#include <MarioKartWii/GlobalFunctions.hpp>
#include <MarioKartWii/UI/Page/Other/GlobeSearch.hpp>
#include <MarioKartWii/UI/Page/Other/FriendRoom.hpp>
#include <core/rvl/DWC/DWCMatch.hpp>
#include <core/rvl/OS/OS.hpp>
#include <core/rvl/OS/OSMutex.hpp>
#include <UI/UI.hpp>
#include <include/c_string.h>
#include <Network/PacketExpansion.hpp>  // last: see LateJoin.hpp; it brings the RKNet packet headers (RH1, ROOM, SELECT, USER)

// See LateJoin.hpp for how the pieces fit together. Written on 2026-12-11 and never run then; put back, with the room's state in the
// race headers for both modes, on 2026-12-18.

namespace Pulsar {
namespace DirectJoin {
namespace LateJoin {

// ---------------------------------------------------------------------------------------------------------------------------------
// What every console of the room has to agree on

// The races a newcomer may come into. Every console of the room works this out for itself from what the room's start gave it, so they
// all get the same answer; and should one disagree (an older build never opens its vote), its vote keeps the room shut, the safe side.
//  - plain VS only: a team race or a battle hands out teams (and battles count wins) that a newcomer has no part in;
//  - not KO (its manager tracks the players from the first race) nor Online TT (untried with a spectator);
//  - not a room that was started as a worldwide one (the friend room's Worldwide game modes): its screens are the public rooms'
static bool IsJoinableKind(const RacedataScenario& scenario) {
    const System* system = System::sInstance;
    if (system == nullptr) return false;
    if (scenario.settings.gamemode != MODE_PRIVATE_VS) return false;
    if ((scenario.settings.modeFlags & 2) != 0) return false;  // teams
    if (system->IsContext(PULSAR_STARTOPTWW) || system->IsContext(PULSAR_STARTOTTWW)) return false;
    return !system->IsContext(PULSAR_MODE_KO) && !system->IsContext(PULSAR_MODE_OTT) && !system->IsContext(PULSAR_EXTENDEDTEAMS);
}

// ---------------------------------------------------------------------------------------------------------------------------------
// Host: where the room is, kept on the game's thread. Direct Join's network thread answers the HELLOs from it; on Retro WFC it goes into
// the host's friend status

enum Phase {
    PHASE_ROOM,  // the room itself, or anywhere else
    PHASE_VOTE,
    PHASE_RACE
};
static volatile u8 s_phase = PHASE_ROOM;  // every console keeps it (TrackSection)
static volatile bool s_raceRunning = false;  // every console: its race is past the countdown and not over (TrackRace)
static volatile s8 s_watcherVote = -1;  // a console coming in late: 1 its vote is to be closed (until it is at the room's vote), 0 open (the room turned out
                                        // to be in its lobby), -1 nothing of its own
static volatile bool s_raceOpen = false;  // a race that can be joined, countdown over and not finished: the room's consoles have opened it
static volatile bool s_joinableKind = false;
static volatile s8 s_raceNumber = -1;

// The points of everyone who raced since the room's start, so that a player who drops out and comes back gets them back: each console
// keeps its own total and tells the others at every vote, so a console that left has lost it. The host keeps them by profile id. A
// console without an account of its own has a made-up one (DirectJoinEntry.cpp's TryUpgradeOfflineProfile, 0x6xxxxxxx), the same for as
// long as the game runs, but another one after a restart: such a player is then found by their Mii (FindReturningPlayer)
struct PointsEntry {
    RFL::CreateID mii;  // the player's Mii (its creation id, which goes with the Mii), all 0 if the game gave none
    u32 pid;  // 0: free
    u16 points;
    u8 slot;  // the console's first or second player
    u8 padding;
};
static PointsEntry s_points[24];

static void ClearPoints() {
    memset(s_points, 0, sizeof(s_points));
}

// A Mii made in the Mii Channel carries the time it was made in its id. The stand-in the game gives a console without Miis has none
// there, and is the same on every such console (80000000 ecff82d2 on Dolphin, 80000001... for a copy of it in one race): no player's own
static bool IsNoMii(const RFL::CreateID& id) {
    const u32* words = reinterpret_cast<const u32*>(&id);
    return (words[0] & 0x1FFFFFFF) < 0x1000;
}

static bool IsMadeUpPid(u32 pid) {
    return (pid & 0xF0000000) == 0x60000000;
}

static void StorePoints(u32 pid, const RFL::CreateID& mii, u8 slot, u16 points) {
    PointsEntry* entry = nullptr;
    for (u32 i = 0; i < 24; ++i) {
        if (s_points[i].pid == pid && s_points[i].slot == slot) {
            entry = &s_points[i];
            break;
        }
        if (entry == nullptr && s_points[i].pid == 0) entry = &s_points[i];
    }
    if (entry == nullptr) return;  // 24 others came and went before: this one goes without
    entry->pid = pid;
    entry->slot = slot;
    entry->mii = mii;
    entry->points = points;
}

static u32 PidOfAid(u8 aid) {
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc == nullptr) return 0;
    const s32 count = mc->nodeCount < 32 ? mc->nodeCount : 32;
    for (s32 i = 0; i < count; ++i) {
        if (mc->nodes[i].aid == aid) return mc->nodes[i].pid;
    }
    return 0;
}

static bool IsRoomHost() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    return controller != nullptr && controller->roomType == RKNet::ROOMTYPE_FROOM_HOST;
}

static bool IsPidInRoom(u32 pid) {
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc == nullptr) return false;
    const s32 count = mc->nodeCount < 32 ? mc->nodeCount : 32;
    for (s32 i = 0; i < count; ++i) {
        if (static_cast<u32>(mc->nodes[i].pid) == pid) return true;
    }
    return false;
}

// Host: the points a console that is coming in had before, for one of its players. Its profile id finds them. If that is a made-up one
// from another start of the game, the player's Mii does: only if exactly one player who is gone had that Mii, under a made-up id as
// well (two players can have the same Mii: the one the game gives a console without Miis, a copy). That player is this one from then on
static const PointsEntry* FindReturningPlayer(u32 pid, const RFL::CreateID* mii, u8 slot) {
    if (pid == 0) return nullptr;
    for (u32 i = 0; i < 24; ++i) {
        if (s_points[i].pid == pid && s_points[i].slot == slot) return &s_points[i];
    }
    if (!IsMadeUpPid(pid) || mii == nullptr || IsNoMii(*mii)) return nullptr;
    PointsEntry* found = nullptr;
    for (u32 i = 0; i < 24; ++i) {
        PointsEntry& entry = s_points[i];
        if (entry.pid == 0 || entry.slot != slot || !IsMadeUpPid(entry.pid)) continue;
        if (memcmp(&entry.mii, mii, sizeof(RFL::CreateID)) != 0 || IsPidInRoom(entry.pid)) continue;
        if (found != nullptr) return nullptr;  // two who could be this one
        found = &entry;
    }
    if (found != nullptr) {
        OS::Report("Late join: a player is back under another id (%08x, was %08x): %d points\n", pid, found->pid, found->points);
        found->pid = pid;
    }
    return found;
}

// The host keeps everyone's points twice a race: when it loads (everyone's total before it, which the vote's packets just put into the
// race's players), and when its points are added (the total after it, for a player who then leaves during the vote). A player whose
// console went away during the race keeps what it had before it, as in the game: it is not in that race's results
static u32 s_racePids[12];  // who each of the race's players was when the race loaded (profile ids, 0 for none)
static u16 s_leftPlayers = 0;  // the race's players whose console went away during it (a bit per player id), even if it has come back

static void SnapshotPoints() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const Racedata* racedata = Racedata::sInstance;
    memset(s_racePids, 0, sizeof(s_racePids));
    s_leftPlayers = 0;
    if (!IsRoomHost() || racedata == nullptr) return;
    const RacedataScenario& scenario = racedata->racesScenario;
    if (scenario.settings.gamemode != MODE_PRIVATE_VS) return;
    for (u8 playerId = 0; playerId < scenario.playerCount && playerId < 12; ++playerId) {
        const u8 aid = controller->aidsBelongingToPlayerIds[playerId];
        if (aid >= 12) continue;
        const u8 slot = (playerId > 0 && controller->aidsBelongingToPlayerIds[playerId - 1] == aid) ? 1 : 0;
        const u32 pid = PidOfAid(aid);
        s_racePids[playerId] = pid;
        if (pid != 0) StorePoints(pid, scenario.players[playerId].mii.info.createID, slot, scenario.players[playerId].previousScore);
    }
}
static RaceLoadHook snapshotPoints(SnapshotPoints);

static void WatchRacePlayers(const RKNet::Controller& controller) {  // host, every race frame
    for (u8 playerId = 0; playerId < 12; ++playerId) {
        const u32 pid = s_racePids[playerId];
        if (pid == 0 || (s_leftPlayers & (1 << playerId)) != 0) continue;
        const u8 aid = controller.aidsBelongingToPlayerIds[playerId];
        if (aid >= 12 || PidOfAid(aid) != pid) s_leftPlayers |= 1 << playerId;
    }
}

void RecordRaceEnd(const RacedataScenario& scenario) {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (!IsRoomHost() || scenario.settings.gamemode != MODE_PRIVATE_VS) return;
    for (u8 playerId = 0; playerId < scenario.playerCount && playerId < 12; ++playerId) {
        const u32 pid = s_racePids[playerId];
        if (pid == 0 || (s_leftPlayers & (1 << playerId)) != 0) continue;
        const u8 aid = controller->aidsBelongingToPlayerIds[playerId];
        const u8 slot = (playerId > 0 && controller->aidsBelongingToPlayerIds[playerId - 1] == aid) ? 1 : 0;
        StorePoints(pid, scenario.players[playerId].mii.info.createID, slot, scenario.players[playerId].score);
    }
}

// Retro WFC. A friend sees the host's room through the host's status data (RKNet::StatusData: what the room does, how many are in it,
// which race), which the network loop sends whenever its status byte is set. While a race that can be joined is under way, the host's
// says so in the top bit of the race number, which otherwise only goes up to 5. A console with this code then shows that friend as one
// with an open room (FriendSearchTypeForList), and a join of that friend goes the late join's way (HandleWaitingPage). An older build
// sees a race number it has no text for, and shows the friend as online for that long.
// The game itself sends this status once, when a race loads (RKNet::PacketMgr::Reset): this one comes when the race opens and closes
static const u8 STATUS_RACE_OPEN = 0x80;

static void PublishHostStatus(bool isRaceOpen) {
    if (Mgr::IsActive()) return;  // Direct Join has no friend list: its HELLO answers say where the room is
    RKNet::Controller* controller = RKNet::Controller::sInstance;
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    if (!IsRoomHost() || sectionMgr == nullptr || sectionMgr->sectionParams == nullptr) return;
    s32 race = sectionMgr->sectionParams->onlineParams.currentRaceNumber;
    if (race < 0) race = 0;
    if (race > 5) race = 5;
    OS::LockMutex(&controller->mutex);  // the network loop sends the status and clears it under this lock (RKNet::Controller::UpdateStatusDatas)
    RKNet::StatusData& status = controller->localStatusData;
    status.regionId = 0xFF;
    status.playerCount = static_cast<u8>(controller->subs[controller->currentSub].playerCount);
    status.curRace = static_cast<u8>(race) | (isRaceOpen ? STATUS_RACE_OPEN : 0);
    status.status = RKNet::FRIEND_STATUS_FROOM_VS_HOST;  // the network loop sends the status once this is set
    OS::UnlockMutex(&controller->mutex);
}

static void TrackRace() {
    const Raceinfo* raceinfo = Raceinfo::sInstance;
    const Racedata* racedata = Racedata::sInstance;
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    if (raceinfo == nullptr || racedata == nullptr || sectionMgr == nullptr || sectionMgr->sectionParams == nullptr) {
        s_raceRunning = false;
        return;
    }
    // every console, for its own vote (NetworkTick)
    const bool isJoinable = IsJoinableKind(racedata->racesScenario);
    s_joinableKind = isJoinable;
    s_raceRunning = raceinfo->stage == RACESTAGE_RACE;
    if (!IsRoomHost()) return;
    s_raceNumber = static_cast<s8>(sectionMgr->sectionParams->onlineParams.currentRaceNumber);
    // Open only once the room really reads so: it takes every console's vote, and a console on an older build never opens its own
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    WatchRacePlayers(*controller);
    const bool isOpen = isJoinable && raceinfo->stage == RACESTAGE_RACE && !controller->subs[controller->currentSub].matchingSuspended;
    if (isOpen != s_raceOpen) {
        s_raceOpen = isOpen;
        OS::Report("Late join: the room is %s to newcomers (race %d)\n", isOpen ? "open" : "closed", s_raceNumber + 1);
        PublishHostStatus(isOpen);
    }
}
static RaceFrameHook trackRace(TrackRace);

u16 GetHelloFlags() {
    if (s_phase == PHASE_ROOM) {
        // Between the room's start and its first vote (everyone is picking a character) the room is closed already, with no race to come
        // into yet: a newcomer waits for the first one, as during a vote. A lobby reads open
        const RKNet::Controller* controller = RKNet::Controller::sInstance;
        return controller != nullptr && controller->subs[controller->currentSub].matchingSuspended ? CONTROL_FLAG_IN_GP : 0;
    }
    u16 flags = CONTROL_FLAG_IN_GP;
    if (!s_joinableKind) {
        flags |= CONTROL_FLAG_NO_LATE_JOIN;
    } else if (s_phase == PHASE_RACE && s_raceOpen) {
        const RKNet::Controller* controller = RKNet::Controller::sInstance;
        if (controller != nullptr && controller->subs[controller->currentSub].playerCount < 12) flags |= CONTROL_FLAG_JOINABLE;
    }
    return flags;
}

// ---------------------------------------------------------------------------------------------------------------------------------
// Every console: its own vote on newcomers ("suspend": DWC_RequestSuspendMatchAsync)
//
// A room is closed to newcomers while all its consoles have asked for that, and open while none has. Each console asks the host, which
// keeps everybody's votes as a bitmap and answers with it; DWC_GetSuspendMatch reads "closed" once all the votes it knows of are closed,
// "open" once all are open, and in between what it read last. The game goes by that reading: a racer of a public room asks to open while
// the room reads closed (RKNet::PacketMgr::UpdateAsRacer), asks to close at the race's end while it reads open, and its network loop
// (80657950) drops either request once the reading is already that way. That fails when a console's reading is wrong for good. The
// simulator (.claude/tools/dwcsim_late.cs, 2026-12-18) found how: the host's "everybody is open" to one racer is lost (a plain datagram),
// that racer still reads "closed" and asks again 8 s later; a newcomer has come in meanwhile, whose vote is closed as a watcher's is, so
// the answer is "not everybody", for the rest of the race; at the race's end this racer never asks to close, since it reads "closed"
// already, the host never has everybody's vote, and the whole room waits for ever. 3 of 160 rooms with a little packet loss.
// So a friend room's consoles don't go by the reading: each goes by its own vote as the host has it (the bitmap's bit, which the host's
// answers to its own requests bring), and asks until that is what it should be. NetworkTick does it, in the network loop, in place of
// the game's requests: the vote is open while this console's race runs, closed at the vote, the countdown and the race's end; a watcher's
// is closed. Only for the races that can be joined: all others stay as the game has them, closed from the room's start to its end.

static bool IsOwnVoteClosed(const RKNet::Controller& controller) {
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    const u8 aid = controller.subs[controller.currentSub].localAid;
    if (mc == nullptr || aid >= 12) return true;
    const u32 votes = *reinterpret_cast<const u32*>(reinterpret_cast<const u8*>(mc) + 0x1c);  // everybody's, 1 = closed
    return (votes >> aid & 1) != 0;
}

void NetworkTick() {
    RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (controller == nullptr) return;
    if (controller->roomType != RKNet::ROOMTYPE_FROOM_HOST && controller->roomType != RKNet::ROOMTYPE_FROOM_NONHOST) return;
    bool wantClosed;
    const s8 watcher = s_watcherVote;
    if (watcher >= 0) {
        wantClosed = watcher != 0;
    } else {
        const u8 phase = s_phase;
        if (phase == PHASE_ROOM || !s_joinableKind) return;
        wantClosed = phase != PHASE_RACE || !s_raceRunning;
    }
    u32& request = *reinterpret_cast<u32*>(controller->unknown_0xec);  // the game's own: 1 the room is being left, 2 close, 3 open
    if (request == 1) return;
    if (request == (wantClosed ? 3u : 2u)) request = 0;  // one of the game's the other way, left from before: the two would take turns
    if (IsOwnVoteClosed(*controller) != wantClosed) {
        RequestSuspendMatchWhileBusy(wantClosed);  // DWC sends it at once when it is another vote than the last, then every 3 s at most
    } else if (watcher == 0) {
        s_watcherVote = -1;  // open, in the lobby: the room's own screens have it from here
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------
// Racers: the room's state in every race header they send (PulRH1.cpp's BeforeRH1SendRacer), for a newcomer. It goes where the packet
// has room already, so its size, and with it what older builds accept, stays the same:
//  - the header's last 3 bytes, which the game leaves unused (whatever its stack held goes out in them): the host's settings a joinable
//    room can have, the race count and the race number, as every console of the room has them. The first one's upper bits are a mark:
//    an older build's leftover bytes are no state;
//  - Pulsar's KO statistics, unused outside a KO room: from the host only, the points the console this packet goes to had when it left
//    the room's races, if it did (its first player's in `timeInDanger`, its second one's in the two bytes after it)
static const u8 HEADER_MARK = 0xA0;  // this build wrote the 3 bytes: the first one's bits 7 to 4
static const u8 HEADER_MARK_MASK = 0xF0;
static const u8 HEADER_POINTS_FINAL = 1 << 3;  // from the host: it has the Miis of the console this goes to, so the points are what it will find
static const u8 HEADER_HAW = 1 << 0;
static const u8 HEADER_MIIHEADS = 1 << 1;
static const u8 HEADER_MOGI = 1 << 2;

void FillRaceHeader(Network::PulRH1& packet, bool isExpanded, u8 destAid) {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const System* system = System::sInstance;
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    if (controller == nullptr || system == nullptr || sectionMgr == nullptr || sectionMgr->sectionParams == nullptr) return;
    const bool isHost = controller->roomType == RKNet::ROOMTYPE_FROOM_HOST;
    if (!isHost && controller->roomType != RKNet::ROOMTYPE_FROOM_NONHOST) return;
    const u32 context = system->netMgr.hostContext;
    u8 bits = HEADER_MARK;
    if ((context & (1 << PULSAR_HAW)) != 0) bits |= HEADER_HAW;
    if ((context & (1 << PULSAR_MIIHEADS)) != 0) bits |= HEADER_MIIHEADS;
    if ((context & (1 << PULSAR_MOGI)) != 0) bits |= HEADER_MOGI;
    u16 pointsBefore[2] = { 0, 0 };
    if (isHost && destAid < 12) {
        const u32 pid = PidOfAid(destAid);
        const RKNet::USERHandler* user = RKNet::USERHandler::sInstance;
        const bool hasMiis = user != nullptr && user->isInitialized && (user->aidsThatHaveGivenMiis & (1 << destAid)) != 0;
        for (u8 slot = 0; slot < 2; ++slot) {
            const RFL::CreateID* mii = nullptr;
            if (hasMiis) mii = &user->receivedPackets[destAid].rflPacket.rawMiis[slot].createID;
            const PointsEntry* points = FindReturningPlayer(pid, mii, slot);
            if (points != nullptr) pointsBefore[slot] = points->points;
        }
        if (hasMiis) bits |= HEADER_POINTS_FINAL;
    }
    packet.unknown_0x25[0] = bits;
    packet.unknown_0x25[1] = system->netMgr.racesPerGP;
    packet.unknown_0x25[2] = static_cast<u8>(sectionMgr->sectionParams->onlineParams.currentRaceNumber);
    if (isExpanded && !system->IsContext(PULSAR_MODE_KO)) {
        packet.timeInDanger = pointsBefore[0];
        packet.almostKOdCounter = static_cast<u8>(pointsBefore[1] >> 8);
        packet.finalPercentageSum = static_cast<u8>(pointsBefore[1]);
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------
// Retro WFC: the friend list of a console that could join

static bool IsFriendRaceOpen(const RKNet::Controller& controller, u32 friendIdx) {
    if (friendIdx >= 30) return false;
    const RKNet::StatusData& status = controller.friends[friendIdx].statusData;
    return status.status == RKNet::FRIEND_STATUS_FROOM_VS_HOST && (status.curRace & STATUS_RACE_OPEN) != 0;
}

// FriendList::UpdateStatuses, the friend list's own view of each friend: its call of Controller::GetFriendSearchType. A friend whose
// room's race can be joined right now counts as one with an open room there, which is what the list's and the friend's own page's Join
// works on (Pages::FriendInfo::OnJoinButtonClick sends the room's waiting page off as a guest of that friend)
static RKNet::SearchType FriendSearchTypeForList(const RKNet::Controller& controller, u32 friendIdx) {
    const RKNet::SearchType type = controller.GetFriendSearchType(friendIdx);
    if (static_cast<u32>(type) == RKNet::FRIEND_STATUS_FROOM_VS_HOST && IsFriendRaceOpen(controller, friendIdx)) {
        return RKNet::SEARCH_TYPE_OPEN_ROOM;
    }
    return type;
}
kmCall(0x805d2b28, FriendSearchTypeForList);

// ---------------------------------------------------------------------------------------------------------------------------------
// Guest

enum Step {
    STEP_IDLE,  // the waiting page isn't joining a room, or it isn't known yet which way this join goes
    STEP_ORDINARY,  // a join of a room in its lobby: the game's own
    STEP_CONNECT,  // the room's network is being joined
    STEP_SYNC,  // in: waiting for everyone's Mii and for the race's settings
    STEP_LEAVING,  // the change of screen is on its way
    STEP_DONE  // given up: the game's own waiting page has it again
};
static volatile u8 s_step = STEP_IDLE;
static u32 s_frames = 0;
static bool s_spectating = false;  // watching a friend room's race, from the change of screen to that race's end
static bool s_restorePoints = false;  // the next vote is the first since the late join
static u32 s_spectateEndFrames = 0;  // race frames since the watched race was over (TrackSpectator)
static SectionId s_afterLiveView = SECTION_NONE;  // where the watched race's end leads, decided once (the vote's state is set with it)

// What this join goes by, read from the host's race headers once in the room's network (ReadRaceHeaders): the host's settings, the race
// count and number, the points from before
struct RoomState {
    u32 hostContext;
    u8 raceCount;  // Network::Mgr::racesPerGP: the last race's number
    s8 raceNumber;  // the race under way or just raced, from 0 (OnlineParams::currentRaceNumber)
    u16 points[2];  // this console's own, if it was in these races before (one per player)
    bool arePointsFinal;  // the host had this console's Miis when it wrote them (HEADER_POINTS_FINAL)
};
static RoomState s_state;
static bool s_hasState = false;
static u32 s_lastClock = 0;  // the racers' race clock as last seen, and whether it has moved since: a race is really being run
static bool s_hasClockMoved = false;

static const u32 CONNECT_TIMEOUT_FRAMES = 90 * 60;  // (a room of 12 behind routers can take a minute to connect a newcomer to everyone)
static const u32 SYNC_TIMEOUT_FRAMES = 30 * 60;
static const u32 SUSPEND_WITHOUT_STATE_FRAMES = 3 * 60;
static const u32 POINTS_WAIT_FRAMES = 5 * 60;  // in the room's network, for the host to have this console's Miis
static const u32 SPECTATE_END_TIMEOUT_FRAMES = 25 * 60;

void Reset() {
    s_step = STEP_IDLE;
    s_frames = 0;
    s_watcherVote = -1;
    s_spectating = false;
    s_restorePoints = false;
    s_hasState = false;
}

// The last packet of one kind a console sent this one, as the game's handlers find it (RKNet::RH1Handler::ImportNewPackets)
static RKNet::PacketHolder<void>* GetReceivedHolder(const RKNet::Controller& controller, u8 aid, u32 section, u32 buffer) {
    RKNet::SplitRACEPointers* pointers = controller.splitReceivedRACEPackets[buffer][aid];
    if (pointers == nullptr) return nullptr;
    return pointers->packetHolders[section];
}

static RKNet::PacketHolder<void>* GetLastReceivedHolder(const RKNet::Controller& controller, u8 aid, u32 section) {
    const u32 buffer = controller.lastReceivedBufferUsed[aid][section];
    if (buffer >= 2) return nullptr;
    return GetReceivedHolder(controller, aid, section, buffer);
}

// The room's state from the host's race header (FillRaceHeader). Every racer sends the same, but only the host is sure to have this
// build (it said so: its HELLO_ACK's flags, or its friend status), and only its header has the points
static void ReadRaceHeaders(const RKNet::Controller& controller, const RKNet::ControllerSub& sub) {
    const u8 aid = sub.hostAid;
    if (aid >= 12 || aid == sub.localAid || (sub.availableAids & (1 << aid)) == 0) return;
    const RKNet::PacketHolder<void>* holder = GetLastReceivedHolder(controller, aid, RKNet::PACKET_RACEHEADER1);
    if (holder == nullptr || holder->packet == nullptr || holder->packetSize < sizeof(RKNet::RACEHEADER1Packet)) return;
    const Network::PulRH1& header = *static_cast<const Network::PulRH1*>(holder->packet);
    const u8 bits = header.unknown_0x25[0];
    if (header.timer == 0 || (bits & HEADER_MARK_MASK) != HEADER_MARK) return;  // not in a race, or no state in it
    u32 context = 0;
    if ((bits & HEADER_HAW) != 0) context |= 1 << PULSAR_HAW;
    if ((bits & HEADER_MIIHEADS) != 0) context |= 1 << PULSAR_MIIHEADS;
    if ((bits & HEADER_MOGI) != 0) context |= 1 << PULSAR_MOGI;
    s_state.hostContext = context;
    s_state.raceCount = header.unknown_0x25[1];
    s_state.raceNumber = static_cast<s8>(header.unknown_0x25[2]);
    if (holder->packetSize == sizeof(Network::PulRH1)) {
        s_state.points[0] = header.timeInDanger;
        s_state.points[1] = static_cast<u16>(header.almostKOdCounter << 8 | header.finalPercentageSum);
    }
    const bool arePointsFinal = (bits & HEADER_POINTS_FINAL) != 0;
    if (!s_hasState) OS::Report("Late join: the room's state is in: race %d of %d, settings %x\n", s_state.raceNumber + 1, s_state.raceCount + 1, context);
    if (arePointsFinal && !s_state.arePointsFinal) OS::Report("Late join: the host knows this console's players: %d and %d points from before\n", s_state.points[0], s_state.points[1]);
    s_state.arePointsFinal = arePointsFinal;
    s_hasState = true;
}

// The racers' race clock, from their headers as the game's handler keeps them: only one that moves says a race is being run (what the
// handler holds may be from a race that is over, with everyone gone to the vote or back to the room)
static void WatchRaceClock(const RKNet::RH1Handler& rh1) {
    u32 clock = 0;
    for (u32 aid = 0; aid < 12; ++aid) {
        const RKNet::RH1Data& data = rh1.rh1Data[aid];
        const u32 track = static_cast<u32>(data.trackId);
        if (track != 0xFFFFFFFF && (track <= 0x42 || track > 0xff) && data.timer > clock) clock = data.timer;
    }
    if (s_lastClock != 0 && clock > s_lastClock) s_hasClockMoved = true;
    if (clock != 0) s_lastClock = clock;
}

// The room turned out to be in its lobby (its races ended while this console was on its way in): the host sends the lobby's packets,
// which are shorter than the vote's in the slot the two share
static bool IsHostInLobby(const RKNet::Controller& controller, const RKNet::ControllerSub& sub) {
    if (sub.hostAid >= 12) return false;
    const RKNet::PacketHolder<void>* holder = GetLastReceivedHolder(controller, sub.hostAid, RKNet::PACKET_SELECTROOM);
    return holder != nullptr && holder->packetSize != 0 && holder->packetSize < sizeof(RKNet::SELECTPacket);
}

static void ForgetHostRoomPackets(const RKNet::Controller& controller, const RKNet::ControllerSub& sub) {  // what an earlier room left there
    if (sub.hostAid >= 12) return;
    for (u32 buffer = 0; buffer < 2; ++buffer) {
        RKNet::PacketHolder<void>* holder = GetReceivedHolder(controller, sub.hostAid, RKNet::PACKET_SELECTROOM, buffer);
        if (holder != nullptr) holder->packetSize = 0;
    }
}

// The host's settings, which the room's start (a ROOM packet: PulROOM.cpp) gave everyone who was there. Set while still in the online
// menus: System::UpdateContext takes them from here when the race or the vote loads. The track blocking list comes with the vote's own
// packets (PulSELECT.cpp)
static void ApplyHostSettings() {
    Network::Mgr& netMgr = System::sInstance->netMgr;
    netMgr.hostContext = s_state.hostContext;
    netMgr.racesPerGP = s_state.raceCount;
}

// A character and vehicle the game's own menus could have given this player: both real ones, of one weight class, and a Mii character
// only if it is this player's Mii's own (its size and sex; outfit A or B)
static bool IsUsableCombo(SectionParams& params, u32 hudSlotId, CharacterId character, KartId kart) {
    if (static_cast<u32>(character) > MII_L_C_FEMALE || static_cast<u32>(kart) > 0x23) return false;
    if (character >= MII_S_A_MALE) {
        const Mii* mii = params.localPlayerMiis.GetMii(static_cast<u8>(hudSlotId));
        if (mii == nullptr) return false;
        const s32 outfit = character - GetMiiCharacterId(*mii);
        if (outfit != 0 && outfit != 2) return false;
    }
    const s32 weight = GetCharacterWeightClass(character);
    return weight >= 0 && weight == GetKartWeightClass(kart);
}

// What Pages::FriendRoomWaiting::StartRoom sets on every console when the room's races start, for a VS room. The room's others picked
// their character then; a newcomer plays the one this license last had, and can change it on the vote's own screen (Change Combo)
static void ApplyVoteState() {
    Racedata* racedata = Racedata::sInstance;
    SectionParams* params = SectionMgr::sInstance->sectionParams;
    RacedataSettings& settings = racedata->menusScenario.settings;
    settings.gamemode = MODE_PRIVATE_VS;
    settings.gametype = GAMETYPE_DEFAULT;  // the live view's was the spectator's
    settings.modeFlags &= ~static_cast<u32>(2);  // no teams
    params->onlineParams.Reset();
    params->onlineParams.currentRaceNumber = s_state.raceNumber;  // the race just raced: the vote's start adds 1 (SELECTStageMgr::OnInit)
    params->redWins = 0;
    params->blueWins = 0;
    params->lastBattleWinningTeam = TEAM_NONE;
    params->vsRaceCount = 4;
    // The character select the room's others went through put each player's pick where the vote takes it from: the online combo
    // (SectionParams::combos, -1 until then; the vote's screens draw that character at once, and one of -1 crashed there, 2026-12-18)
    for (u32 i = 0; i < 2 && i < params->localPlayerCount; ++i) {
        CharacterId character = params->characters[i];
        KartId kart = params->karts[i];
        if (!IsUsableCombo(*params, i, character, kart)) {  // nothing usable was left there: Mario on the Standard Kart M
            character = MARIO;
            kart = STANDARD_KART_M;
        }
        params->characters[i] = character;
        params->karts[i] = kart;
        params->combos[i].selCharacter = character;
        params->combos[i].selKart = kart;
    }
    s_restorePoints = true;
}

// Where a console that had no kart in the race goes when the race is over: where the room's others go
// (Pages::WWRaceEndWait::AfterControlUpdate, a friend room's branch)
static SectionId SectionAfterRace(bool twoPlayers) {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    Racedata::sInstance->menusScenario.settings.gametype = GAMETYPE_DEFAULT;
    const bool roomGone = sub.connectionCount <= 1 || (sub.availableAids & 1) == 0 || sub.hostAid != 0;
    const bool racesOver = s_state.raceNumber >= static_cast<s32>(s_state.raceCount);
    if (roomGone || racesOver) {  // the room's own screens: its lobby again, or "the room was closed"
        OS::Report("Late join: %s, to the room\n", roomGone ? "the room is gone" : "that was the last race");
        return twoPlayers ? SECTION_P2_WIFI_FROM_FROOM_RACE : SECTION_P1_WIFI_FROM_FROOM_RACE;
    }
    ApplyVoteState();
    OS::Report("Late join: to the vote, as race %d of %d\n", s_state.raceNumber + 2, s_state.raceCount + 1);
    return twoPlayers ? SECTION_P2_WIFI_FROOM_VS_VOTING : SECTION_P1_WIFI_FROOM_VS_VOTING;
}

static bool IsEveryMiiIn(const RKNet::ControllerSub& sub) {  // as the game's own check for a public room's newcomer (80662c88)
    const RKNet::USERHandler* user = RKNet::USERHandler::sInstance;
    if (user == nullptr || !user->isInitialized) return false;
    const u32 others = sub.availableAids & ~(1 << sub.localAid);
    if (others == 0) return false;
    return (user->aidBitflag & others) == others && (user->aidsThatHaveGivenMiis & others) == others;
}

// The join didn't work out: hand the page back to the game with its own "couldn't join" error set (type 3, the one a refused join
// gives), whose message and way out of the room are the game's (and Direct Join's after it: back to Create a Room / Join a Room)
static void GiveUp(RKNet::Controller& controller, const char* why) {
    OS::Report("Late join given up: %s\n", why);
    Mgr::sInstance.lateJoin = false;
    s_watcherVote = -1;
    s_step = STEP_DONE;
    if (controller.errorParams.errorParam1 == 0) {
        controller.errorParams.errorParam1 = 3;
        controller.errorParams.dwcErrorCode = 0;
    }
}

// Direct Join: the room said no to this console (its race ended on the way in, it is full, an older build's host is racing), and DWC's
// attempt at it is over. With a server DWC would look the room up again and end in an error; here nothing more comes, and the waiting
// page stayed up for ever (seen 2026-12-18, a join of a racing room of older builds). So, a few seconds after the attempt's end, the
// game's own "couldn't join" (error type 3, which the page shows and leaves the room's screens by)
static bool s_hasMatchingStarted = false;
static u32 s_joinIdleFrames = 0;
static const u32 JOIN_OVER_FRAMES = 5 * 60;

static void WatchRefusedJoin(RKNet::Controller& controller) {
    const DWC::FriendsMatchControl* fmc = DWC::FriendsMatchControl::sInstance;
    if (!Mgr::IsActive() || fmc == nullptr || controller.errorParams.errorParam1 != 0) return;
    const RKNet::ControllerSub& sub = controller.subs[controller.currentSub];
    const bool isBusy = fmc->state == DWC::DWC_STATE_MATCHING || fmc->state == DWC::DWC_STATE_CONNECTED;
    if (isBusy || (sub.localAid < 12 && sub.connectionCount > 1)) {
        s_hasMatchingStarted = true;
        s_joinIdleFrames = 0;
        return;
    }
    if (!s_hasMatchingStarted || ++s_joinIdleFrames < JOIN_OVER_FRAMES) return;
    OS::Report("DJ: the room didn't let this console in\n");
    controller.errorParams.errorParam1 = 3;
    controller.errorParams.dwcErrorCode = 0;
    s_hasMatchingStarted = false;
}

bool HandleWaitingPage(Pages::FriendRoomWaiting& page) {
    if (page.roleState != 1 || page.phase != 1) {  // only while the page is joining a room as a guest
        if (s_step != STEP_LEAVING) s_step = STEP_IDLE;
        s_hasMatchingStarted = false;
        s_joinIdleFrames = 0;
        return false;
    }
    RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (controller != nullptr && s_step != STEP_LEAVING) WatchRefusedJoin(*controller);  // an ordinary join as well
    if (s_step == STEP_ORDINARY || s_step == STEP_DONE) return false;
    if (s_step == STEP_LEAVING) return true;
    Mgr& mgr = Mgr::sInstance;
    RKNet::ROOMHandler* room = RKNet::ROOMHandler::sInstance;
    RKNet::RH1Handler* rh1 = RKNet::RH1Handler::sInstance;
    SectionMgr* sectionMgr = SectionMgr::sInstance;
    if (controller == nullptr || room == nullptr || rh1 == nullptr || sectionMgr == nullptr) return false;
    const bool isDirectJoin = Mgr::IsActive();

    if (s_step == STEP_IDLE) {
        // Which way this join goes. Direct Join: the host said its room was racing (Mgr::lateJoin). Retro WFC: the friend's status did
        const bool isLate = isDirectJoin ? (mgr.lateJoin && mgr.mode == MODE_GUEST && mgr.enteredRoom) : IsFriendRaceOpen(*controller, page.friendIdx);
        if (!isLate) {
            s_step = STEP_ORDINARY;
            return false;
        }
        memset(&s_state, 0, sizeof(s_state));
        s_state.raceNumber = -1;
        s_hasState = false;
        s_lastClock = 0;
        s_hasClockMoved = false;
        OS::Report("Late join: joining a race under way (%s)\n", isDirectJoin ? "Direct Join" : "Retro WFC");
        page.messageWindow.SetMessage(UI::BMG_DJ_JOINING_RACE);
        s_step = STEP_CONNECT;
        s_frames = 0;
    }
    if (controller->errorParams.errorParam1 != 0) {  // refused (the race ended meanwhile, the room is full...) or cut off: the game's own handling
        GiveUp(*controller, "network error");
        return false;
    }

    // The room isn't in its lobby: none of the lobby's packets from this console, and the newcomer's side of the public rooms'
    // exchange instead (RKNet::RH1Handler, updated with the ROOM handler by the online menus: who races what, everyone's Mii)
    if (room->unknown_0x0[0] != 0) room->Reset();
    rh1->isPrepared = true;
    ++s_frames;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    const bool isIn = sub.localAid < 12 && sub.connectionCount > 1 && (sub.availableAids & (1 << sub.localAid)) != 0 && sub.hostAid == 0;
    if (s_step == STEP_CONNECT) {
        if (!isIn) {  // a refusal ends in an error (the game's network's own, or WatchRefusedJoin's)
            if (s_frames > CONNECT_TIMEOUT_FRAMES) {
                GiveUp(*controller, "no way into the room's network");
                return false;
            }
            return true;
        }
        ForgetHostRoomPackets(*controller, sub);
        s_step = STEP_SYNC;
        s_frames = 0;
        return true;
    }

    // STEP_SYNC
    if (s_frames > SYNC_TIMEOUT_FRAMES || !isIn) {
        GiveUp(*controller, isIn ? "no race settings came" : "the room went away");
        return false;
    }
    if (IsHostInLobby(*controller, sub)) {
        // The room's races ended while this console was on its way in: an ordinary join after all, which the game's page carries on
        OS::Report("Late join: the room is in its lobby, joining it there\n");
        rh1->isPrepared = false;
        room->Init(RKNet::ROOM_GUEST);
        s_watcherVote = 0;  // open, as everybody's in a lobby
        mgr.lateJoin = false;
        s_step = STEP_ORDINARY;
        return false;
    }
    ReadRaceHeaders(*controller, sub);
    WatchRaceClock(*rh1);
    // This console's own vote on newcomers is "closed", as a spectator's is in the game (RKNet::PacketMgr's update for one). The racing
    // consoles keep theirs open until their race ends, so the room reads as closed here exactly when the race is over, and nobody waits
    // for this console at the race's end. Not before the host's headers have brought the room's state, which it stops sending once it
    // leaves the race (but not forever: the room's race end waits for this vote)
    if (s_hasState || s_frames > SUSPEND_WITHOUT_STATE_FRAMES) s_watcherVote = 1;  // NetworkTick casts it
    if (!IsEveryMiiIn(sub) || !s_hasState) return true;
    // (a returning console's points: the host finds them once it has this console's Miis, which go out with everyone else's coming in)
    if (!s_state.arePointsFinal && s_frames < POINTS_WAIT_FRAMES) return true;
    const bool twoPlayers = page.localPlayerCount > 1;
    if (sub.matchingSuspended) {
        // Every console has closed its vote: the race is over. No race to watch: straight to where the others are going
        ApplyHostSettings();
        sectionMgr->SetNextSection(SectionAfterRace(twoPlayers), 0);
    } else if (rh1->HasValidCourse() && s_hasClockMoved) {
        // The race's settings are in from everyone: the game's own preparation of a public room's live view, which reads them (track,
        // class, each racer's character, kart and Mii) and picks the live view's screens
        Pages::GlobeSearch* search = sectionMgr->curSection->Get<Pages::GlobeSearch>();
        if (search == nullptr) {
            GiveUp(*controller, "no search page");
            return false;
        }
        ApplyHostSettings();
        *reinterpret_cast<u32*>(reinterpret_cast<u8*>(search) + 0x1cf8) = 0;  // a VS race, not a battle
        *reinterpret_cast<u32*>(reinterpret_cast<u8*>(search) + 0x18c) = twoPlayers ? 2 : 1;  // the players on this console
        search->PrepareLiveView();
        s_spectating = true;
        s_spectateEndFrames = 0;
        s_afterLiveView = SECTION_NONE;
        OS::Report("Late join: to the live view (race %d of %d)\n", s_state.raceNumber + 1, s_state.raceCount + 1);
    } else {
        return true;
    }
    sectionMgr->RequestSceneChange(0, 0xFF);
    mgr.lateJoin = false;  // it has done its part: this console is a member of the room from here on
    s_step = STEP_LEAVING;
    return true;
}

static SectionId LeaveLiveView() {
    if (s_afterLiveView == SECTION_NONE) {
        const RKNet::Controller* controller = RKNet::Controller::sInstance;
        s_afterLiveView = SectionAfterRace(controller->subs[controller->currentSub].localPlayerCount > 1);
    }
    return s_afterLiveView;
}

// Pages::WWRaceEndWait::AfterControlUpdate, the branch of the public rooms' races and live views: its SetNextSection, to the public
// rooms' vote. A friend room's spectator goes to the room's vote instead
static void LiveViewEndNextSection(SectionMgr* sectionMgr, SectionId id, u32 animDirection) {
    if (s_spectating) id = LeaveLiveView();
    sectionMgr->SetNextSection(id, animDirection);
}
kmCall(0x8064f448, LiveViewEndNextSection);

// A way out of the live view should that page never let go: it waits for the room to read as closed, which a friend room back in its
// lobby (the watched race was its last) stops doing once its consoles have opened it again. Every race frame of a spectator
static void TrackSpectator() {
    if (!s_spectating || s_afterLiveView != SECTION_NONE) return;
    const Raceinfo* raceinfo = Raceinfo::sInstance;
    SectionMgr* sectionMgr = SectionMgr::sInstance;
    if (raceinfo == nullptr || sectionMgr == nullptr || RKNet::Controller::sInstance == nullptr) return;
    if (raceinfo->stage < RACESTAGE_FINISHED) {
        s_spectateEndFrames = 0;
        return;
    }
    if (++s_spectateEndFrames < SPECTATE_END_TIMEOUT_FRAMES) return;
    OS::Report("Late join: the live view didn't end by itself\n");
    sectionMgr->SetNextSection(LeaveLiveView(), 0);
    sectionMgr->RequestSceneChange(0, 0xFF);
}
static RaceFrameHook trackSpectator(TrackSpectator);

void RestorePoints(u16& firstPlayerPoints, u16& secondPlayerPoints) {
    if (!s_restorePoints) return;
    s_restorePoints = false;
    firstPlayerPoints = s_state.points[0];
    secondPlayerPoints = s_state.points[1];
    OS::Report("Late join: points from before, %d\n", s_state.points[0]);
}

static bool IsLiveViewSection(SectionId id) {
    return id >= SECTION_P1_WIFI_VS_LIVEVIEW && id <= SECTION_P2_WIFI_VS_LIVEVIEW;
}

// Every screen change: the host's side keeps where the room is; the guest's side ends with anything but the live view and the vote
static void TrackSection() {
    const SectionId id = SectionMgr::sInstance->curSection->sectionId;
    const bool wasRaceOpen = s_raceOpen;
    s_raceOpen = false;
    s_raceRunning = false;
    s_step = STEP_IDLE;  // the screens are new ones
    s_afterLiveView = SECTION_NONE;
    if (id >= SECTION_P1_WIFI_FROOM_VS_VOTING && id <= SECTION_P2_WIFI_FROOM_COIN_VOTING) {
        s_phase = PHASE_VOTE;
        s_spectating = false;
        s_watcherVote = -1;  // a member like any other from here
        if (wasRaceOpen) PublishHostStatus(false);  // TrackRace says so when the race ends: once more, should that have been missed
    } else if (id >= SECTION_P1_WIFI_FRIEND_VS && id <= SECTION_P2_WIFI_FRIEND_COIN) {
        s_phase = PHASE_RACE;
        s_spectating = false;
        s_restorePoints = false;
        s_watcherVote = -1;
    } else {
        s_phase = PHASE_ROOM;
        if (!IsLiveViewSection(id)) {
            ClearPoints();  // the room's races are over, or the room is
            s_spectating = false;
            s_restorePoints = false;
            if (s_watcherVote == 1) s_watcherVote = -1;
        }
    }
    if (s_phase != PHASE_ROOM) {
        const Racedata* racedata = Racedata::sInstance;
        if (racedata != nullptr) s_joinableKind = IsJoinableKind(racedata->menusScenario);
    }
}
static SectionLoadHook trackSection(TrackSection);

}  // namespace LateJoin
}  // namespace DirectJoin
}  // namespace Pulsar
