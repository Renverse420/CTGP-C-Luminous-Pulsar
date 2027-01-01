#include <kamek.hpp>
#include <Network/HostSwitch.hpp>
#include <DirectJoin/LateJoin.hpp>
#include <DirectJoin/LastRoom.hpp>
#include <SlotExpansion/BattleArenas.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <Network/RoomKey.hpp>
#include <Network/Network.hpp>
#include <PulsarSystem.hpp>
#include <Gamemodes/KO/KOMgr.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>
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
#include <core/egg/mem/Heap.hpp>
#include <UI/UI.hpp>
#include <include/c_string.h>
#include <Network/PacketExpansion.hpp>  // last: see LateJoin.hpp; it brings the RKNet packet headers (RH1, ROOM, SELECT, USER)

// See LateJoin.hpp for how the pieces fit together. Written on 2026-12-11 and never run then; put back on 2026-12-18 with the room's
// state in the race headers for both modes (plain VS rooms, Beta 109), then for every kind of friend room the same day.

namespace Pulsar {
namespace DirectJoin {
namespace LateJoin {

// ---------------------------------------------------------------------------------------------------------------------------------
// What every console of the room has to agree on

// The races and battles a newcomer may come into: a friend room's, whatever it plays (asked 2026-12-18: "Allow all modes to be able to
// join mid way"; plain VS only before that). Every console of the room works this out for itself from what the room's start gave it, so
// they all get the same answer; and should one disagree (an older build never opens its vote), its vote keeps the room shut, the safe
// side. Not a room that was started as a worldwide one (the friend room's Worldwide game modes): its screens are the public rooms'
static bool IsJoinableKind(const RacedataScenario& scenario) {
    const System* system = System::sInstance;
    if (system == nullptr) return false;
    const GameMode mode = scenario.settings.gamemode;
    if (mode != MODE_PRIVATE_VS && mode != MODE_PRIVATE_BATTLE) return false;
    return !system->IsContext(PULSAR_STARTOPTWW) && !system->IsContext(PULSAR_STARTOTTWW);
}

// What the room plays, numbered as its start numbers it (Pages::FriendRoomManager::startedGameMode)
enum Kind {
    KIND_VS,
    KIND_TEAM_VS,  // the game's own red and blue race (this pack's host never starts one)
    KIND_BALLOON,
    KIND_COIN
};

static u32 GetKind(const RacedataScenario& scenario) {
    if (scenario.settings.gamemode == MODE_PRIVATE_BATTLE) return scenario.settings.battleType == BATTLE_COIN ? KIND_COIN : KIND_BALLOON;
    return (scenario.settings.modeFlags & 2) != 0 ? KIND_TEAM_VS : KIND_VS;
}

static bool IsBattleKind(u32 kind) {
    return kind >= KIND_BALLOON;
}

// The room's players are in the game's red and blue teams: its battles and its team race, unless the room plays Extended Teams (whose
// battles have no red and blue: ExtendedTeamBattle.cpp). A friend room deals them once, at its first vote, and keeps them for all its
// races (Pages::SELECTStageMgr::SetModeTypes: SectionParams' onlineParams.team, by console and player); a vote with nobody in red or
// nobody in blue ends the room for that console
static bool HasGameTeams(u32 kind, u32 context) {
    return kind == KIND_TEAM_VS || (IsBattleKind(kind) && (context & (1 << PULSAR_EXTENDEDTEAMS)) == 0);
}

// Or in Extended Teams' own (UI::ExtendedTeamManager's list): its races and its battles
static bool HasExtendedTeams(u32 kind, u32 context) {
    return kind != KIND_TEAM_VS && (context & (1 << PULSAR_EXTENDEDTEAMS)) != 0;
}

// ---------------------------------------------------------------------------------------------------------------------------------
// Where the room is, kept on the game's thread. Direct Join's network thread answers the HELLOs from it; on Retro WFC it goes into the
// host's friend status

enum Phase {
    PHASE_ROOM,  // the room itself, or anywhere else
    PHASE_VOTE,
    PHASE_RACE
};
static volatile u8 s_phase = PHASE_ROOM;  // every console keeps it (TrackSection)
static volatile bool s_raceRunning = false;  // every console: its race is past the countdown and not over (TrackRace)
static volatile s8 s_watcherVote = -1;  // a console coming in late: 1 its vote is to be closed (until it is at the room's vote), 0 open (the room turned out
                                        // to be in its lobby), -1 nothing of its own
static volatile bool s_raceOpen = false;  // host: a race that can be joined, countdown over and not finished: the room's consoles have opened it
static volatile bool s_joinableKind = false;
static volatile s8 s_raceNumber = -1;
static u16 s_raceAids = 0;  // every console: the consoles that were in the room when the race loaded (RKNet's list, a bit each)
static u16 s_goneAids = 0;  // and those of them that went away during it, even if another console has their place since
static u16 s_hostVotes = 0;  // a guest: everybody's votes as the host has them (its votes' page), 1 = closed
static bool s_hasHostVotes = false;  // that page came since the race loaded
static bool s_othersWereOpen = false;  // since this console's race began, the votes of all the others who race were open at once
static volatile bool s_othersDone = false;  // and then all closed: the race is over for them (WatchOthersVotes)
static bool s_cameLate = false;  // this console came into the room's races halfway, and they are still on
// A spectator whose race is over, asking the host for the votes again and again (NetworkTick): 1 it is to start; 2 it waits for an
// answer that says the host's vote is closed; 3 one did, it waits for one that says it is open
static volatile u8 s_votePoll = 0;
static volatile bool s_hostVoteOpen = false;  // and that one came: the host is back in the room's lobby
static bool s_winsSynced = false;  // and it has the host's count of the battle series' wins for this battle (SyncWins)
static volatile bool s_publicRaceOver = false;  // a public room: its race is over for this console, or it only watches it (TrackRace)

static bool IsFriendRoom(const RKNet::Controller* controller) {
    return controller != nullptr && (controller->roomType == RKNet::ROOMTYPE_FROOM_HOST || controller->roomType == RKNet::ROOMTYPE_FROOM_NONHOST);
}

// A worldwide room, on Direct Connection or on Retro WFC
static bool IsPublicRoom(const RKNet::Controller* controller) {
    return controller != nullptr && controller->roomType != RKNet::ROOMTYPE_NONE && !IsFriendRoom(controller);
}

static bool IsRoomHost() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    return controller != nullptr && controller->roomType == RKNet::ROOMTYPE_FROOM_HOST;
}

bool IsWatching() { return s_watcherVote >= 0; }

bool HasLeftRace(u8 aid) {
    return aid < 12 && (s_goneAids >> aid & 1) != 0;
}

// ---------------------------------------------------------------------------------------------------------------------------------
// The players who raced since the room's start: every console keeps them, for the day it is the host (Network/HostSwitch.hpp)

// Their points, so that a player who drops out and comes back gets them back: each console keeps its own total and tells the others at
// every vote, so a console that left has lost it. And their Extended Teams team, for the same player. The room keeps them by profile
// id. A console without an account of its own has a made-up one (DirectJoinEntry.cpp's TryUpgradeOfflineProfile, 0x6xxxxxxx), the same
// for as long as the game runs, but another one after a restart: such a player is then found by their Mii (FindReturningPlayer)
struct PointsEntry {
    RFL::CreateID mii;  // the player's Mii (its creation id, which goes with the Mii), all 0 if the game gave none
    u32 pid;  // 0: free
    u16 points;
    u8 slot;  // the console's first or second player
    u8 team;  // their team in the last race they loaded: UI::ExtendedTeamID in an Extended Teams room, else the game's (red 0, blue 1); 15 for none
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

static void StorePoints(u32 pid, const RFL::CreateID& mii, u8 slot, u16 points, u8 team) {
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
    entry->team = team;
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

static bool IsPidInRoom(u32 pid) {
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc == nullptr) return false;
    const s32 count = mc->nodeCount < 32 ? mc->nodeCount : 32;
    for (s32 i = 0; i < count; ++i) {
        if (static_cast<u32>(mc->nodes[i].pid) == pid) return true;
    }
    return false;
}

// A player of a console that is coming in, as the host knew them before, if it did. Their profile id finds them. If that is a made-up
// one from another start of the game, the player's Mii does: only if exactly one player who is gone had that Mii, under a made-up id as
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

// The Miis a console sent, once they are in (its USER packet): nullptr before
static const RFL::CreateID* GetMiiOfAid(u8 aid, u8 slot) {
    const RKNet::USERHandler* user = RKNet::USERHandler::sInstance;
    if (user == nullptr || !user->isInitialized || aid >= 12 || slot >= 2 || (user->aidsThatHaveGivenMiis & (1 << aid)) == 0) return nullptr;
    return &user->receivedPackets[aid].rflPacket.rawMiis[slot].createID;
}

static u8 GetSlotOfPlayer(const RKNet::Controller& controller, u8 playerId) {
    return (playerId > 0 && controller.aidsBelongingToPlayerIds[playerId - 1] == controller.aidsBelongingToPlayerIds[playerId]) ? 1 : 0;
}

// Everyone's points are kept twice a race: when it loads (everyone's total before it, which the vote's packets just put into the
// race's players), and when its points are added (the total after it, for a player who then leaves during the vote). A player whose
// console went away during the race keeps what it had before it, as in the game: it is not in that race's results
static u32 s_racePids[12];  // who each of the race's players was when the race loaded (profile ids, 0 for none)

static void OnRaceLoad() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const Racedata* racedata = Racedata::sInstance;
    memset(s_racePids, 0, sizeof(s_racePids));
    s_goneAids = 0;
    s_raceAids = 0;
    s_hasHostVotes = false;
    s_othersWereOpen = false;
    s_othersDone = false;
    s_winsSynced = false;
    if (!IsFriendRoom(controller) || racedata == nullptr) return;
    s_raceAids = static_cast<u16>(controller->subs[controller->currentSub].availableAids);
    const RacedataScenario& scenario = racedata->racesScenario;
    if (!IsJoinableKind(scenario)) return;
    UI::ExtendedTeamManager* teams = UI::ExtendedTeamManager::sInstance;
    const bool hasTeams = HasExtendedTeams(GetKind(scenario), System::sInstance->netMgr.hostContext) && teams != nullptr;
    for (u8 playerId = 0; playerId < scenario.playerCount && playerId < 12; ++playerId) {
        const u8 aid = controller->aidsBelongingToPlayerIds[playerId];
        if (aid >= 12) continue;
        const u32 pid = PidOfAid(aid);
        s_racePids[playerId] = pid;
        if (pid == 0) continue;
        u8 team = UI::TEAM_COUNT;
        if (hasTeams) team = static_cast<u8>(teams->GetPlayerTeam(playerId));
        else if (scenario.players[playerId].team < TEAM_NONE) team = static_cast<u8>(scenario.players[playerId].team);
        StorePoints(pid, scenario.players[playerId].mii.info.createID, GetSlotOfPlayer(*controller, playerId), scenario.players[playerId].previousScore, team);
    }
}
static RaceLoadHook onRaceLoad(OnRaceLoad);

void RecordRaceEnd(const RacedataScenario& scenario) {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (!IsFriendRoom(controller)) return;
    for (u8 playerId = 0; playerId < scenario.playerCount && playerId < 12; ++playerId) {
        const u32 pid = s_racePids[playerId];
        const u8 aid = controller->aidsBelongingToPlayerIds[playerId];
        if (pid == 0 || aid >= 12 || HasLeftRace(aid)) continue;
        const u8 slot = GetSlotOfPlayer(*controller, playerId);
        for (u32 i = 0; i < 24; ++i) {
            if (s_points[i].pid == pid && s_points[i].slot == slot) s_points[i].points = scenario.players[playerId].score;
        }
    }
}

// Retro WFC. A friend sees the host's room through the host's status data (RKNet::StatusData: what the room does, how many are in it,
// which race), which the network loop sends whenever its status byte is set. While a race that can be joined is under way, the host's
// says so in a high bit of the race number, which otherwise only goes up to 5. A console with this code then shows that friend as one
// with an open room (FriendSearchTypeForList), and a join of that friend goes the late join's way (HandleWaitingPage). An older build
// sees a race number it has no text for, and shows the friend as online for that long. (Beta 109 used the top bit, for another format
// of the room's state: the two don't take each other's races.)
// The game itself sends this status once, when a race loads (RKNet::PacketMgr::Reset): this one comes when the race opens and closes
static const u8 STATUS_RACE_OPEN = 0x40;

static void PublishHostStatus(bool isRaceOpen, bool isBattle) {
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
    status.status = isBattle ? RKNet::FRIEND_STATUS_FROOM_BATTLE_HOST : RKNet::FRIEND_STATUS_FROOM_VS_HOST;  // the network loop sends the status once this is set
    OS::UnlockMutex(&controller->mutex);
}

// Host: whether it can tell by now if a console's players were in the room before, which decides their team. Their profile id says so
// at once; if that is a made-up one the host doesn't know, their Miis may (FindReturningPlayer), and those come a moment after the
// console (its USER packet: well under a second in the tests). The host waits for them, 5 seconds at most
static const u16 MII_WAIT_FRAMES = 5 * 60;
static u16 s_miiWait[12];

static bool IsNewcomerKnown(u8 aid) {
    const u32 pid = PidOfAid(aid);
    if (pid != 0) {
        if (!IsMadeUpPid(pid) || GetMiiOfAid(aid, 0) != nullptr) return true;
        for (u32 i = 0; i < 24; ++i) {
            if (s_points[i].pid == pid) return true;
        }
    }
    return ++s_miiWait[aid] > MII_WAIT_FRAMES;
}

// Extended Teams. Host, every race frame: a console that came in gets a team for each of its players, which every console of the room
// then learns from the host's race headers (the teams' pages). A returning player gets the team they had; anybody else the smallest
// team in play. A player in the place of one who left (the same console number) keeps that one's team.
// isLastCall: without waiting for a newcomer's Miis (GiveNewcomersTeamsNow)
static void GiveNewcomersTeams(const RKNet::ControllerSub& sub, bool isLastCall) {
    UI::ExtendedTeamManager* teams = UI::ExtendedTeamManager::sInstance;
    if (teams == nullptr) return;
    for (u8 aid = 0; aid < 12; ++aid) {
        if ((sub.availableAids & (1 << aid)) == 0 || aid == sub.localAid) continue;
        const u8 players = sub.connectionUserDatas[aid].playersAtConsole;
        bool isMissing = false;
        for (u8 slot = 0; slot < players && slot < 2; ++slot) isMissing = isMissing || teams->GetPlayerTeamByAID(aid, slot) >= UI::TEAM_COUNT;
        if (!isMissing || (!isLastCall && !IsNewcomerKnown(aid))) continue;
        for (u8 slot = 0; slot < players && slot < 2; ++slot) {
            if (teams->GetPlayerTeamByAID(aid, slot) < UI::TEAM_COUNT) continue;
            u32 team = UI::TEAM_COUNT;
            const PointsEntry* before = FindReturningPlayer(PidOfAid(aid), GetMiiOfAid(aid, slot), slot);
            if (before != nullptr) team = before->team;
            if (team >= UI::TEAM_COUNT) {
                // the smallest of the teams that have a player in the room
                u8 sizes[UI::TEAM_COUNT];
                memset(sizes, 0, sizeof(sizes));
                const UI::ExtendedTeamPlayer* list = teams->GetPlayerInfo();
                for (u32 i = 0; i < 12; ++i) {
                    if (list[i].aid < 12 && list[i].team < UI::TEAM_COUNT && (sub.availableAids & (1 << list[i].aid)) != 0) ++sizes[list[i].team];
                }
                team = UI::TEAM_RED;
                u32 smallest = 0xFF;
                for (u32 t = 0; t < UI::TEAM_COUNT; ++t) {
                    if (sizes[t] != 0 && sizes[t] < smallest) {
                        smallest = sizes[t];
                        team = t;
                    }
                }
            }
            teams->SetTeamByAID(aid, slot, static_cast<UI::ExtendedTeamID>(team));
            OS::Report("Late join: console %d's player %d is in team %d\n", aid, slot + 1, team);
        }
    }
}

u16 GetNewcomers() {
    if (!IsRoomHost() || s_raceAids == 0) return 0;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    const u32 raced = s_raceAids & ~static_cast<u32>(s_goneAids);
    return static_cast<u16>(sub.availableAids & ~raced & ~(1 << sub.localAid) & 0xFFF);
}

// The vote shows everyone's team from its first frame. A console that came in just before the race's end may still be without one there
// (the host waits for its Miis, to know a returning player): it gets the smallest team, which the host can change at that vote
void GiveNewcomersTeamsNow() {
    if (!IsRoomHost()) return;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    GiveNewcomersTeams(controller->subs[controller->currentSub], true);
}

// The game's red and blue teams, the same way: red or blue for each player of a console that came in, the one with fewer players
// (red if they are even), or the one a returning player had
static void GiveNewcomersGameTeams(const RKNet::ControllerSub& sub, SectionParams& params) {
    for (u8 aid = 0; aid < 12; ++aid) {
        if ((sub.availableAids & (1 << aid)) == 0 || aid == sub.localAid) continue;
        const u8 players = sub.connectionUserDatas[aid].playersAtConsole;
        bool isMissing = false;
        for (u8 slot = 0; slot < players && slot < 2; ++slot) isMissing = isMissing || params.onlineParams.team[aid][slot] >= TEAM_NONE;
        if (!isMissing || !IsNewcomerKnown(aid)) continue;
        for (u8 slot = 0; slot < players && slot < 2; ++slot) {
            if (params.onlineParams.team[aid][slot] < TEAM_NONE) continue;
            u32 team = TEAM_NONE;
            const PointsEntry* before = FindReturningPlayer(PidOfAid(aid), GetMiiOfAid(aid, slot), slot);
            if (before != nullptr) team = before->team;
            if (team >= TEAM_NONE) {
                u32 sizes[2] = { 0, 0 };
                for (u8 other = 0; other < 12; ++other) {
                    if ((sub.availableAids & (1 << other)) == 0) continue;
                    for (u8 otherSlot = 0; otherSlot < 2; ++otherSlot) {
                        if (params.onlineParams.team[other][otherSlot] < TEAM_NONE) ++sizes[params.onlineParams.team[other][otherSlot]];
                    }
                }
                team = sizes[TEAM_BLUE] < sizes[TEAM_RED] ? TEAM_BLUE : TEAM_RED;
            }
            params.onlineParams.team[aid][slot] = static_cast<Team>(team);
            OS::Report("Late join: console %d's player %d is in the %s team\n", aid, slot + 1, team == TEAM_RED ? "red" : "blue");
        }
    }
}

// A knockout. Every console, every race frame: a console that came into the room during the knockout is out, as one that left is
// (KO::Mgr::ProcessKOs), and so is one that has the place of a racer who left. It watches, and plays again from the next GP
static void PutLateConsolesOut(const RKNet::ControllerSub& sub) {
    KO::Mgr* knockout = System::sInstance->koMgr;
    if (knockout == nullptr) return;
    const u32 late = sub.availableAids & (~static_cast<u32>(s_raceAids) | s_goneAids) & 0xFFF;
    for (u8 aid = 0; aid < 12; ++aid) {
        if ((late & (1 << aid)) == 0 || knockout->GetAidStatus(aid, 0) == KO::KOD) continue;
        knockout->SetAidStatus(aid, 0, KO::KOD);
        knockout->SetAidStatus(aid, 1, KO::KOD);
        OS::Report("Late join: console %d came into the knockout, it is out\n", aid);
    }
}

static bool ReadHostPage(const RKNet::Controller& controller, const RKNet::ControllerSub& sub, u32& page, u16& value);
static void ApplyTeamsPage(u32 page, u16 value, bool isExtended);
static bool IsVotesPage(u32 page);
static bool IsWinsPage(u32 page);

// Every console, every race frame: whether the race is over for the room's others. At a race's end everybody waits until the room reads
// closed (Pages::WWRaceEndWait), so until every console's vote is closed, and a console closes its own when its own race ends. One that
// can't keep up is still racing then: a test console at 10 frames a second kept its vote open, and the others, done with the battle,
// waited 3 minutes for it and were then all thrown out (2026-12-18). Before the late join nobody waited there: a friend room was closed
// for good. So a console also closes its vote once all the others who race have closed theirs, after having had them open (NetworkTick),
// and the others go on to the vote as they used to. It goes by the host's list of the votes: the host's own, a guest's from the host's
// race headers (its own copy only changes when it asks for something)
static void WatchOthersVotes(const RKNet::ControllerSub& sub, u32 closedVotes) {
    const u32 others = s_raceAids & ~static_cast<u32>(s_goneAids) & sub.availableAids & ~(1 << sub.localAid) & 0xFFF;
    if (others == 0 || !s_raceRunning || s_othersDone) return;
    if ((closedVotes & others) == 0) {
        s_othersWereOpen = true;
    } else if (s_othersWereOpen && (closedVotes & others) == others) {
        s_othersDone = true;
        OS::Report("Late join: the race is over for everyone else, closing this console's vote\n");
    }
}

// A battle series' wins on a console that came into it halfway. It took them from the host's pages when it left the battle it watched,
// and the host only has that battle's win in them from its results on, for its last few seconds there: one that was missed (seen
// 2026-12-18: a newcomer at 0-0 with the room at 1-0) and this console would go on to a vote when the series is over for the others.
// So in each battle it then plays, the first wins' page that comes once the battle runs is the host's word: the count before this
// battle, which nobody changes before its end
static void SyncWins(u16 value) {
    SectionParams* params = SectionMgr::sInstance->sectionParams;
    s_winsSynced = true;
    const u32 red = value >> 8;
    const u32 blue = value & 0xFF;
    if (params->redWins == red && params->blueWins == blue) return;
    OS::Report("Late join: the series' wins are %d-%d (this console had %d-%d)\n", red, blue, params->redWins, params->blueWins);
    params->redWins = red;
    params->blueWins = blue;
}

static void TrackRace() {
    const Raceinfo* raceinfo = Raceinfo::sInstance;
    const Racedata* racedata = Racedata::sInstance;
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    if (raceinfo == nullptr || racedata == nullptr || sectionMgr == nullptr || sectionMgr->sectionParams == nullptr) {
        s_raceRunning = false;
        s_publicRaceOver = false;
        return;
    }
    // every console, for its own vote (NetworkTick)
    const bool isJoinable = IsJoinableKind(racedata->racesScenario);
    s_joinableKind = isJoinable;
    s_raceRunning = raceinfo->stage == RACESTAGE_RACE;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    s_publicRaceOver = IsPublicRoom(controller) && (raceinfo->stage >= RACESTAGE_FINISHED ||
                                                    racedata->racesScenario.settings.gametype == GAMETYPE_ONLINE_SPECTATOR);
    if (s_phase != PHASE_RACE || !isJoinable || !IsFriendRoom(controller)) return;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    const System* system = System::sInstance;
    s_goneAids |= s_raceAids & ~static_cast<u16>(sub.availableAids);
    if (system->IsContext(PULSAR_MODE_KO)) PutLateConsolesOut(sub);
    const u32 kind = GetKind(racedata->racesScenario);
    const bool hasTeams = HasExtendedTeams(kind, system->netMgr.hostContext);
    const bool hasGameTeams = HasGameTeams(kind, system->netMgr.hostContext);
    if (!IsRoomHost()) {
        // the teams as the host has them, a newcomer's among them; and everybody's votes
        u32 page;
        u16 value;
        if (ReadHostPage(*controller, sub, page, value)) {
            if (IsVotesPage(page)) {
                s_hostVotes = value;
                s_hasHostVotes = true;
            } else if (IsWinsPage(page)) {
                if (s_cameLate && !s_winsSynced && s_raceRunning && IsBattleKind(kind) && !hasTeams) SyncWins(value);
            } else if (hasTeams || hasGameTeams) {
                ApplyTeamsPage(page, value, hasTeams);
            }
        }
        if (s_hasHostVotes) WatchOthersVotes(sub, s_hostVotes);
        return;
    }
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc != nullptr) WatchOthersVotes(sub, *reinterpret_cast<const u32*>(reinterpret_cast<const u8*>(mc) + 0x1c));
    s_raceNumber = static_cast<s8>(sectionMgr->sectionParams->onlineParams.currentRaceNumber);
    for (u32 aid = 0; aid < 12; ++aid) {
        if ((sub.availableAids & (1 << aid)) == 0) s_miiWait[aid] = 0;
    }
    if (hasTeams) GiveNewcomersTeams(sub, false);
    else if (hasGameTeams) GiveNewcomersGameTeams(sub, *sectionMgr->sectionParams);
    // Open only once the room really reads so: it takes every console's vote, and a console on an older build never opens its own
    const bool isOpen = raceinfo->stage == RACESTAGE_RACE && !sub.matchingSuspended;
    if (isOpen != s_raceOpen) {
        s_raceOpen = isOpen;
        OS::Report("Late join: the room is %s to newcomers (race %d)\n", isOpen ? "open" : "closed", s_raceNumber + 1);
        PublishHostStatus(isOpen, IsBattleKind(kind));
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
// the game's requests: the vote is open while this console's race runs, closed at the vote, the countdown and the race's end (or once the
// race is over for everyone else: WatchOthersVotes); a watcher's is closed. Only for the rooms that can be joined: a worldwide start's
// stays as the game has it.
// A worldwide room opens and closes by the game's own requests, and hung the same way: seen on 2026-12-19 in a room of 12 with random pings
// of up to 600 ms, lost packets and six players who came in during the race. 11 votes were closed, the 12th console read "closed" and kept
// asking to open. So there, too, a console whose race is over, or that watches, closes its own vote while the host has it open.

static bool IsOwnVoteClosed(const RKNet::Controller& controller) {
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    const u8 aid = controller.subs[controller.currentSub].localAid;
    if (mc == nullptr || aid >= 12) return true;
    const u32 votes = *reinterpret_cast<const u32*>(reinterpret_cast<const u8*>(mc) + 0x1c);  // everybody's, 1 = closed
    return (votes >> aid & 1) != 0;
}

void NetworkTick() {
    Network::HostSwitch::NetworkTick();
    RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (!IsFriendRoom(controller)) {
        if (s_publicRaceOver && IsPublicRoom(controller) && !IsOwnVoteClosed(*controller)) {
            u32& asked = *reinterpret_cast<u32*>(controller->unknown_0xec);  // as below
            if (asked == 1) return;
            if (asked == 3) asked = 0;
            RequestSuspendMatchWhileBusy(true);
        }
        return;
    }
    bool wantClosed;
    const s8 watcher = s_watcherVote;
    if (watcher >= 0) {
        wantClosed = watcher != 0;
    } else {
        const u8 phase = s_phase;
        if (phase == PHASE_ROOM || !s_joinableKind) return;
        wantClosed = phase != PHASE_RACE || !s_raceRunning || s_othersDone;
    }
    u32& request = *reinterpret_cast<u32*>(controller->unknown_0xec);  // the game's own: 1 the room is being left, 2 close, 3 open
    if (request == 1) return;
    if (request == (wantClosed ? 3u : 2u)) request = 0;  // one of the game's the other way, left from before: the two would take turns
    if (IsOwnVoteClosed(*controller) != wantClosed) {
        RequestSuspendMatchWhileBusy(wantClosed);  // DWC sends it at once when it is another vote than the last, then every 3 s at most
    } else if (watcher == 0) {
        s_watcherVote = -1;  // open, in the lobby: the room's own screens have it from here
    } else if (watcher == 1 && s_votePoll != 0) {
        // A spectator whose race is over and who doesn't know yet where the host went (TrackSpectator). A host at its next vote sends
        // the vote's packets; one back in its lobby sends nothing until somebody does something there (2026-12-18: 45 s of "please
        // wait" after a GP's last race, and the room shut for as long). But a lobby's host has its vote open, a voting one closed,
        // and the host's answer to a vote request brings everybody's votes. So this console asks for its own closed vote again (DWC
        // sends that every few seconds at most) and reads the host's in the answers. Only answers from now on count, and a host that
        // hasn't closed its vote yet (its race ends a moment later than it does here) must not read as one in its lobby: so the
        // host's vote is marked open in this console's copy, an answer has to say closed first, and a later one open
        DWC::MatchControl* mc = DWC::MatchControl::sInstance;
        const u8 hostAid = controller->subs[controller->currentSub].hostAid;
        if (mc != nullptr && hostAid < 12) {
            u32& votes = *reinterpret_cast<u32*>(reinterpret_cast<u8*>(mc) + 0x1c);
            const bool isHostClosed = (votes >> hostAid & 1) != 0;
            if (s_votePoll == 1) {
                votes &= ~(1 << hostAid);
                s_votePoll = 2;
            } else if (s_votePoll == 2) {
                if (isHostClosed) s_votePoll = 3;
            } else if (!isHostClosed) {
                s_hostVoteOpen = true;
            }
            RequestSuspendMatchWhileBusy(true);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------
// The room's state, from the host to everyone, in the race headers it sends anyway (PulRH1.cpp's BeforeRH1SendRacer): their last 3
// bytes, which the game leaves unused (whatever its stack held goes out in them). No packet changes size, and a build without this
// reads none of it. 3 bytes are too few for all of it at once, so it goes page by page: the first byte is a mark and the page's number,
// the other two its 16 bits. The host sends each console one of the room's pages, picked at random. A newcomer takes them all in before
// it does anything (ReadRaceHeaders), and goes on reading them while it watches; the room's other consoles read the teams' pages and
// the votes' page.
static const u8 PAGE_MARK = 0xB0;  // (Beta 109's one layout had 0xA0)
static const u8 PAGE_MARK_MASK = 0xF0;
static_assert(PULSAR_CONTEXT_COUNT <= 16, "PAGE_CONTEXT has 16 bits");
enum Page {
    PAGE_CONTEXT,  // the host's settings and the room's modes: Network::Mgr::hostContext, its low 16 bits
    PAGE_RACE,  // the race count (Network::Mgr::racesPerGP) and the race number
    PAGE_KIND_POINTS,  // what the room plays (Kind, bits 15 and 14), whether the points are final (13), and the points the first player
                       // of the console this goes to had before (9 to 0)
    PAGE_POINTS2,  // its second player's
    PAGE_WINS,  // a battle room's wins: red's, blue's
    PAGE_TEAMS,  // 6 pages: every player's team, 4 bits each (console * 2 + player; 15 for none): their Extended Teams team, or in a
                 // room with the game's teams, red (0) or blue (1)
    PAGE_KNOCKOUT = PAGE_TEAMS + 6,  // 3 pages: a knockout's status of every player (KO::Status), 2 bits each
    PAGE_VOTES = PAGE_KNOCKOUT + 3,  // every console's vote on newcomers as the host has them (DWC's list), a bit each, 1 = closed
    PAGE_COUNT
};

static bool IsVotesPage(u32 page) {
    return page == PAGE_VOTES;
}

static bool IsWinsPage(u32 page) {
    return page == PAGE_WINS;
}
static const u16 PAGE_POINTS_FINAL = 1 << 13;  // the host has the Miis of the console this goes to, so the points are what it will find
static const u16 PAGE_POINTS_MASK = 0x3FF;
static const u16 PAGES_ALWAYS = 0xF;
static const u16 PAGES_TEAMS = 0x3F << PAGE_TEAMS;
static const u16 PAGES_KNOCKOUT = 7 << PAGE_KNOCKOUT;

static u16 GetTeamsPage(u32 index, bool isExtended, const SectionParams& params) {
    u16 value = 0xFFFF;
    if (!isExtended) {
        for (u32 i = 0; i < 4; ++i) {
            const u32 player = index * 4 + i;
            const u32 team = params.onlineParams.team[player / 2][player % 2];
            if (team < TEAM_NONE) value = static_cast<u16>((value & ~(0xF << (i * 4))) | (team << (i * 4)));
        }
        return value;
    }
    const UI::ExtendedTeamManager* teams = UI::ExtendedTeamManager::sInstance;
    if (teams == nullptr) return value;
    const UI::ExtendedTeamPlayer* list = teams->GetPlayerInfo();
    for (u32 i = 0; i < 12; ++i) {
        if (list[i].aid >= 12 || list[i].playerIdOnConsole >= 2 || list[i].team >= UI::TEAM_COUNT) continue;
        const u32 player = list[i].aid * 2 + list[i].playerIdOnConsole;
        if (player / 4 != index) continue;
        const u32 shift = (player % 4) * 4;
        value = static_cast<u16>((value & ~(0xF << shift)) | (list[i].team << shift));
    }
    return value;
}

static u16 GetKnockoutPage(u32 index) {
    const KO::Mgr* knockout = System::sInstance->koMgr;
    u16 value = 0;
    if (knockout == nullptr) return value;
    for (u32 i = 0; i < 8; ++i) {
        const u32 player = index * 8 + i;
        value |= (knockout->GetAidStatus(player / 2, player % 2) & 3) << (i * 2);
    }
    return value;
}

void FillRaceHeader(Network::PulRH1& packet, u8 destAid) {
    static u32 pick = 0x2545F491;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const System* system = System::sInstance;
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    const Racedata* racedata = Racedata::sInstance;
    if (controller == nullptr || system == nullptr || racedata == nullptr || sectionMgr == nullptr || sectionMgr->sectionParams == nullptr) return;
    if (controller->roomType != RKNet::ROOMTYPE_FROOM_HOST || destAid >= 12) return;
    const SectionParams& params = *sectionMgr->sectionParams;
    const u32 context = system->netMgr.hostContext;
    const u32 kind = GetKind(racedata->racesScenario);

    // the pages this room has
    u8 pages[PAGE_COUNT];
    u32 count = 0;
    for (u32 i = PAGE_CONTEXT; i <= PAGE_POINTS2; ++i) pages[count++] = i;
    pages[count++] = PAGE_VOTES;
    if (IsBattleKind(kind)) pages[count++] = PAGE_WINS;
    const bool isExtended = HasExtendedTeams(kind, context);
    if (isExtended || HasGameTeams(kind, context)) {
        for (u32 i = 0; i < 6; ++i) pages[count++] = PAGE_TEAMS + i;
    }
    if ((context & (1 << PULSAR_MODE_KO)) != 0) {
        for (u32 i = 0; i < 3; ++i) pages[count++] = PAGE_KNOCKOUT + i;
    }
    // One of them, at random. This runs every frame for every console of the room, but the header only goes out when that console's
    // next packet does, every few frames: pages sent in turn went out in a pattern, and with 12 of them one never did (the wins',
    // 2026-12-18: a newcomer was a win behind). A random one each time has no pattern to fall into
    pick = pick * 1664525 + 1013904223;
    const u32 page = pages[(pick >> 16) % count];

    u16 value = 0;
    if (page == PAGE_CONTEXT) {
        value = static_cast<u16>(context);
    } else if (page == PAGE_RACE) {
        value = static_cast<u16>(system->netMgr.racesPerGP << 8 | (params.onlineParams.currentRaceNumber & 0xFF));
    } else if (page == PAGE_KIND_POINTS || page == PAGE_POINTS2) {
        const u8 slot = page == PAGE_POINTS2 ? 1 : 0;
        const RFL::CreateID* mii = GetMiiOfAid(destAid, slot);
        const PointsEntry* before = FindReturningPlayer(PidOfAid(destAid), mii, slot);
        if (before != nullptr) value = before->points & PAGE_POINTS_MASK;
        if (slot == 0) {
            value |= kind << 14;
            if (mii != nullptr) value |= PAGE_POINTS_FINAL;
        }
    } else if (page == PAGE_WINS) {
        value = static_cast<u16>((params.redWins & 0xFF) << 8 | (params.blueWins & 0xFF));
    } else if (page == PAGE_VOTES) {
        const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
        if (mc != nullptr) value = static_cast<u16>(*reinterpret_cast<const u32*>(reinterpret_cast<const u8*>(mc) + 0x1c) & 0xFFF);
    } else if (page < PAGE_KNOCKOUT) {
        value = GetTeamsPage(page - PAGE_TEAMS, isExtended, params);
    } else {
        value = GetKnockoutPage(page - PAGE_KNOCKOUT);
    }
    packet.unknown_0x25[0] = PAGE_MARK | static_cast<u8>(page);
    packet.unknown_0x25[1] = static_cast<u8>(value >> 8);
    packet.unknown_0x25[2] = static_cast<u8>(value);
}

// ---------------------------------------------------------------------------------------------------------------------------------
// Retro WFC: the friend list of a console that could join

static bool IsFriendRaceOpen(const RKNet::Controller& controller, u32 friendIdx) {
    if (friendIdx >= 30) return false;
    const RKNet::StatusData& status = controller.friends[friendIdx].statusData;
    if (status.status != RKNet::FRIEND_STATUS_FROOM_VS_HOST && status.status != RKNet::FRIEND_STATUS_FROOM_BATTLE_HOST) return false;
    return (status.curRace & STATUS_RACE_OPEN) != 0;
}

// FriendList::UpdateStatuses, the friend list's own view of each friend: its call of Controller::GetFriendSearchType. A friend whose
// room's race can be joined right now counts as one with an open room there, which is what the list's and the friend's own page's Join
// works on (Pages::FriendInfo::OnJoinButtonClick sends the room's waiting page off as a guest of that friend)
static RKNet::SearchType FriendSearchTypeForList(const RKNet::Controller& controller, u32 friendIdx) {
    const RKNet::SearchType type = controller.GetFriendSearchType(friendIdx);
    if (IsFriendRaceOpen(controller, friendIdx)) return RKNet::SEARCH_TYPE_OPEN_ROOM;
    return type;
}
kmCall(0x805d2b28, FriendSearchTypeForList);

// ---------------------------------------------------------------------------------------------------------------------------------
// Guest

enum Step {
    STEP_IDLE,  // the waiting page isn't joining a room, or it isn't known yet which way this join goes
    STEP_ORDINARY,  // a join of a room in its lobby: the game's own
    STEP_CONNECT,  // the room's network is being joined
    STEP_SYNC,  // in: waiting for everyone's Mii and for the room's state
    STEP_LEAVING,  // the change of screen is on its way
    STEP_DONE  // given up: the game's own waiting page has it again
};
static volatile u8 s_step = STEP_IDLE;
static u32 s_frames = 0;
static bool s_spectating = false;  // watching a friend room's race, from the change of screen to that race's end
static bool s_restorePoints = false;  // the next vote is the first since the late join
static u32 s_spectateEndFrames = 0;  // race frames since the watched race was over (TrackSpectator)
static SectionId s_afterLiveView = SECTION_NONE;  // where the watched race's end leads, decided once (the vote's state is set with it)
static u16 s_spectateAids = 0;  // the consoles in the room when the watching began
static u16 s_lateAids = 0;  // and those that came in after this one, while it watched (for a knockout: out as well)

// Where the host went after the watched race, by what it sends in the slot the lobby's and the vote's packets share
enum HostPlace {
    HOST_RACING,  // nothing in that slot yet
    HOST_VOTING,
    HOST_IN_LOBBY  // the room's races are over
};
static u8 s_hostPlace = HOST_RACING;

// What this join goes by: the host's pages (FillRaceHeader), as last read
struct RoomState {
    u16 pages[PAGE_COUNT];
    u16 seen;  // a bit per page that has come
    bool isComplete;
};
static RoomState s_state;
static u32 s_lastClock = 0;  // the racers' race clock as last seen, and whether it has moved since: a race is really being run
static bool s_hasClockMoved = false;

static const u32 CONNECT_TIMEOUT_FRAMES = 90 * 60;  // (a room of 12 behind routers can take a minute to connect a newcomer to everyone)
static const u32 SYNC_TIMEOUT_FRAMES = 45 * 60;  // (a race that ends meanwhile: its results take the room 20 s before the vote)
static const u32 SUSPEND_WITHOUT_STATE_FRAMES = 3 * 60;
static const u32 VOTE_WITHOUT_STATE_FRAMES = 4 * 60;  // the host at its vote, where it sends no pages, and this console without the room's state
static u32 s_voteWithoutStateFrames = 0;
static const u32 POINTS_WAIT_FRAMES = 5 * 60;  // in the room's network, for the host to have this console's Miis
static const u32 SPECTATE_END_TIMEOUT_FRAMES = 45 * 60;
static const u32 SPECTATE_BEHIND_FRAMES = 2 * 60;  // how long the host may be at the next vote, or back in the room, with this console's live view still racing
static u32 s_spectateBehindFrames = 0;

void Reset() {
    s_step = STEP_IDLE;
    s_frames = 0;
    s_watcherVote = -1;
    s_spectating = false;
    s_restorePoints = false;
    s_cameLate = false;
    s_state.seen = 0;
    s_state.isComplete = false;
}

static u32 GetStateContext() { return s_state.pages[PAGE_CONTEXT]; }
static u8 GetStateRaceCount() { return static_cast<u8>(s_state.pages[PAGE_RACE] >> 8); }
static s8 GetStateRaceNumber() { return static_cast<s8>(s_state.pages[PAGE_RACE] & 0xFF); }
static u32 GetStateKind() { return s_state.pages[PAGE_KIND_POINTS] >> 14; }
static u16 GetStatePoints(u32 slot) { return s_state.pages[PAGE_KIND_POINTS + slot] & PAGE_POINTS_MASK; }
static bool AreStatePointsFinal() { return (s_state.pages[PAGE_KIND_POINTS] & PAGE_POINTS_FINAL) != 0; }
static u32 GetStateTeam(u8 aid, u8 slot) {
    const u32 player = aid * 2 + slot;
    return s_state.pages[PAGE_TEAMS + player / 4] >> ((player % 4) * 4) & 0xF;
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

// The page in the host's last race header, if it has one
static bool ReadHostPage(const RKNet::Controller& controller, const RKNet::ControllerSub& sub, u32& page, u16& value) {
    const u8 aid = sub.hostAid;
    if (aid >= 12 || aid == sub.localAid || (sub.availableAids & (1 << aid)) == 0) return false;
    const RKNet::PacketHolder<void>* holder = GetLastReceivedHolder(controller, aid, RKNet::PACKET_RACEHEADER1);
    if (holder == nullptr || holder->packet == nullptr || holder->packetSize < sizeof(RKNet::RACEHEADER1Packet)) return false;
    const RKNet::RACEHEADER1Packet& header = *static_cast<const RKNet::RACEHEADER1Packet*>(holder->packet);
    const u8 first = header.unknown_0x25[0];
    if (header.timer == 0 || (first & PAGE_MARK_MASK) != PAGE_MARK) return false;  // not in a race, or no state in it
    page = first & ~PAGE_MARK_MASK;
    if (page >= PAGE_COUNT) return false;
    value = static_cast<u16>(header.unknown_0x25[1] << 8 | header.unknown_0x25[2]);
    return true;
}

// A newcomer's own reading: the page into the state, which is complete once every page this room has came once (the first ones say
// which those are), and, in a room with teams, once the host has given this console's players theirs
static void ReadRaceHeaders(const RKNet::Controller& controller, const RKNet::ControllerSub& sub) {
    u32 page;
    u16 value;
    if (!ReadHostPage(controller, sub, page, value)) return;
    const bool werePointsFinal = (s_state.seen & (1 << PAGE_KIND_POINTS)) != 0 && AreStatePointsFinal();
    if (page == PAGE_WINS && (s_state.seen & (1 << PAGE_WINS)) != 0 && s_state.pages[page] != value) {
        OS::Report("Late join: the host's wins are now %d-%d\n", value >> 8, value & 0xFF);
    }
    s_state.pages[page] = value;
    s_state.seen |= 1 << page;
    if (AreStatePointsFinal() && !werePointsFinal) {
        OS::Report("Late join: the host knows this console's players: %d and %d points from before\n", GetStatePoints(0), GetStatePoints(1));
    }
    if (s_state.isComplete || (s_state.seen & PAGES_ALWAYS) != PAGES_ALWAYS) return;
    u16 needed = PAGES_ALWAYS;
    const u32 context = GetStateContext();
    const bool hasTeams = HasExtendedTeams(GetStateKind(), context) || HasGameTeams(GetStateKind(), context);
    if (IsBattleKind(GetStateKind())) needed |= 1 << PAGE_WINS;
    if (hasTeams) needed |= PAGES_TEAMS;
    if ((context & (1 << PULSAR_MODE_KO)) != 0) needed |= PAGES_KNOCKOUT;
    if ((s_state.seen & needed) != needed) return;
    if (hasTeams && sub.localAid < 12) {
        for (u8 slot = 0; slot < sub.localPlayerCount && slot < 2; ++slot) {
            if (GetStateTeam(sub.localAid, slot) >= UI::TEAM_COUNT) return;
        }
    }
    s_state.isComplete = true;
    OS::Report("Late join: the room's state is in: race %d of %d, kind %d, settings %x\n", GetStateRaceNumber() + 1, GetStateRaceCount() + 1, GetStateKind(), context);
}

// The racers' race clock, from their headers as the game's handler keeps them: only one that moves says a race is being run (what the
// handler holds may be from a race that is over, with everyone gone to the vote or back to the room)
static void WatchRaceClock(const RKNet::RH1Handler& rh1) {
    u32 clock = 0;
    for (u32 aid = 0; aid < 12; ++aid) {
        const RKNet::RH1Data& data = rh1.rh1Data[aid];
        const u32 track = static_cast<u32>(data.trackId);
        const bool isCourse = CupsConfig::sInstance->IsRaceTrack(track) || BattleArenas::IsArena(track);  // as PulRH1.cpp's IsCourse
        if (track != 0xFFFFFFFF && isCourse && data.timer > clock) clock = data.timer;
    }
    if (s_lastClock != 0 && clock > s_lastClock) s_hasClockMoved = true;
    if (clock != 0) s_lastClock = clock;
}

// Where the host is, by the slot the lobby's and the vote's packets share: nothing in it during a race, the vote's packets at a vote,
// the lobby's, which are shorter, in the room
static HostPlace FindHost(const RKNet::Controller& controller, const RKNet::ControllerSub& sub) {
    u32 aid = sub.hostAid;
    if (aid >= 12) return HOST_RACING;
    if (aid == sub.localAid) {  // it watches, and is the room's host itself by now (Network/HostSwitch.hpp): where one of those goes who race. They go by the race count
        const u32 racers = sub.availableAids & ~s_lateAids & ~(1 << sub.localAid);
        for (aid = 0; aid < 12 && (racers >> aid & 1) == 0;) ++aid;
        if (aid >= 12) return HOST_IN_LOBBY;  // nobody races any more
    }
    const RKNet::PacketHolder<void>* holder = GetLastReceivedHolder(controller, aid, RKNet::PACKET_SELECTROOM);
    if (holder == nullptr || holder->packetSize == 0) return HOST_RACING;
    return holder->packetSize < sizeof(RKNet::SELECTPacket) ? HOST_IN_LOBBY : HOST_VOTING;
}

static void ForgetHostRoomPackets(const RKNet::Controller& controller, const RKNet::ControllerSub& sub) {  // what an earlier room left there
    if (sub.hostAid >= 12) return;
    for (u32 buffer = 0; buffer < 2; ++buffer) {
        RKNet::PacketHolder<void>* holder = GetReceivedHolder(controller, sub.hostAid, RKNet::PACKET_SELECTROOM, buffer);
        if (holder != nullptr) holder->packetSize = 0;
    }
}

// The teams of one of the host's pages on this console: the host's word on every player it names (TrackRace, for a console of the
// room; a newcomer's, for all six pages at once). Extended Teams' go into its manager's list, the game's into the vote's own (see
// HasGameTeams)
static void ApplyTeamsPage(u32 page, u16 value, bool isExtended) {
    UI::ExtendedTeamManager* teams = UI::ExtendedTeamManager::sInstance;
    SectionParams* params = SectionMgr::sInstance->sectionParams;
    if (page < PAGE_TEAMS || page >= PAGE_KNOCKOUT) return;
    for (u32 i = 0; i < 4; ++i) {
        const u32 team = value >> (i * 4) & 0xF;
        const u32 player = (page - PAGE_TEAMS) * 4 + i;
        const u8 aid = static_cast<u8>(player / 2);
        const u8 slot = static_cast<u8>(player % 2);
        if (isExtended) {
            if (team < UI::TEAM_COUNT && teams != nullptr) teams->SetTeamByAID(aid, slot, static_cast<UI::ExtendedTeamID>(team));
        } else if (team < TEAM_NONE) {
            params->onlineParams.team[aid][slot] = static_cast<Team>(team);
        }
    }
}

// A newcomer's teams from the host's, before it watches or votes. Extended Teams: for the race it is about to watch, each racer is in
// its player's place in the list, as the vote puts them for the room's others (ExtendedTeamManager::VotePageSync): a battle's balloons
// go by that. The game's teams are only for the vote (the live view has the racers' from their own headers)
static void ApplyTeams(const RKNet::Controller& controller, bool forLiveView) {
    const bool isExtended = HasExtendedTeams(GetStateKind(), GetStateContext());
    if (!isExtended) {
        if (forLiveView || !HasGameTeams(GetStateKind(), GetStateContext())) return;
        for (u32 page = PAGE_TEAMS; page < PAGE_KNOCKOUT; ++page) ApplyTeamsPage(page, s_state.pages[page], false);
        return;
    }
    UI::ExtendedTeamManager* teams = UI::ExtendedTeamManager::sInstance;
    if (teams == nullptr) return;
    teams->ResetPlayers();
    if (forLiveView) {
        for (u8 playerId = 0; playerId < 12; ++playerId) {
            const u8 aid = controller.aidsBelongingToPlayerIds[playerId];
            if (aid >= 12) continue;
            const u8 slot = GetSlotOfPlayer(controller, playerId);
            const u32 team = GetStateTeam(aid, slot);
            if (team >= UI::TEAM_COUNT) continue;
            teams->SetPlayerIndexes(playerId, aid * 2 + slot, aid, slot);
            teams->SetPlayerTeam(playerId, static_cast<UI::ExtendedTeamID>(team));
        }
    }
    for (u32 page = PAGE_TEAMS; page < PAGE_KNOCKOUT; ++page) ApplyTeamsPage(page, s_state.pages[page], true);
}

// The host's settings, which the room's start (a ROOM packet: PulROOM.cpp) gave everyone who was there. Set before the change of
// screen: System::UpdateContext takes them from here when the race or the vote loads. The track blocking list comes with the vote's own
// packets (PulSELECT.cpp). A knockout is watched as a plain race: its own screens and rules need its manager, which the vote gets
// (ApplyKnockout)
static void ApplyHostSettings(bool forLiveView) {
    Network::Mgr& netMgr = System::sInstance->netMgr;
    u32 context = GetStateContext();
    if (forLiveView) context &= ~static_cast<u32>(1 << PULSAR_MODE_KO);
    netMgr.hostContext = context;
    netMgr.racesPerGP = GetStateRaceCount();
}

// A knockout's newcomer: the knockout's manager as the room's others have it since the first vote (System::UpdateContext makes it
// there), with everyone's status from the host, and this console out and watching, as a player who was knocked out and stayed
// (KO::RaceEndPage's Spectate)
static void ApplyKnockout(const RKNet::ControllerSub& sub) {
    System* system = System::sInstance;
    if ((GetStateContext() & (1 << PULSAR_MODE_KO)) == 0) return;
    if (system->koMgr == nullptr) system->koMgr = new (system->heap) KO::Mgr;
    KO::Mgr* knockout = system->koMgr;
    if (knockout == nullptr) return;
    for (u32 player = 0; player < 24; ++player) {
        const u32 status = s_state.pages[PAGE_KNOCKOUT + player / 8] >> ((player % 8) * 2) & 3;
        knockout->SetAidStatus(static_cast<u8>(player / 2), static_cast<u8>(player % 2), static_cast<KO::Status>(status));
    }
    const u32 out = static_cast<u32>(s_lateAids) | (sub.localAid < 12 ? 1 << sub.localAid : 0);
    for (u8 aid = 0; aid < 12; ++aid) {
        if ((out & (1 << aid)) == 0) continue;
        knockout->SetAidStatus(aid, 0, KO::KOD);
        knockout->SetAidStatus(aid, 1, KO::KOD);
    }
    knockout->isSpectating = true;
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

// What Pages::FriendRoomWaiting::StartRoom sets on every console when the room's races start, and what the room's others did between
// that and the first vote. They picked their character then; a newcomer plays the one this license last had, and can change it on the
// vote's own screen (Change Combo). In a battle the game only has the standard kart and bike: the kart
static void ApplyVoteState(const RKNet::Controller& controller, const RKNet::ControllerSub& sub) {
    Racedata* racedata = Racedata::sInstance;
    SectionParams* params = SectionMgr::sInstance->sectionParams;
    RacedataSettings& settings = racedata->menusScenario.settings;
    const bool isBattle = IsBattleKind(GetStateKind());
    settings.gamemode = isBattle ? MODE_PRIVATE_BATTLE : MODE_PRIVATE_VS;
    settings.gametype = GAMETYPE_DEFAULT;  // the live view's was the spectator's
    if (!isBattle) settings.modeFlags &= ~static_cast<u32>(2);  // no teams (a team race's or a battle's come with the vote)
    params->onlineParams.Reset();
    params->onlineParams.currentRaceNumber = GetStateRaceNumber();  // the race just raced: the vote's start adds 1 (SELECTStageMgr::OnInit)
    params->redWins = isBattle ? s_state.pages[PAGE_WINS] >> 8 : 0;
    params->blueWins = isBattle ? s_state.pages[PAGE_WINS] & 0xFF : 0;
    params->lastBattleWinningTeam = TEAM_NONE;
    params->vsRaceCount = isBattle ? 2 : 4;
    // The character select the room's others went through put each player's pick where the vote takes it from: the online combo
    // (SectionParams::combos, -1 until then; the vote's screens draw that character at once, and one of -1 crashed there, 2026-12-18)
    for (u32 i = 0; i < 2 && i < params->localPlayerCount; ++i) {
        CharacterId character = params->characters[i];
        KartId kart = params->karts[i];
        if (!IsUsableCombo(*params, i, character, kart)) {  // nothing usable was left there: Mario on the Standard Kart M
            character = MARIO;
            kart = STANDARD_KART_M;
        }
        if (isBattle) kart = static_cast<KartId>(GetCharacterWeightClass(character));  // the standard karts are the first three, by weight class
        params->characters[i] = character;
        params->karts[i] = kart;
        params->combos[i].selCharacter = character;
        params->combos[i].selKart = kart;
    }
    ApplyHostSettings(false);
    Network::ForgetGPRules();  // (another room's; this one's come with its vote)
    ApplyTeams(controller, false);
    ApplyKnockout(sub);
    s_restorePoints = true;
    s_cameLate = true;
}

// Where a console that had no kart in the race goes when the race is over: where the room's others go
// (Pages::WWRaceEndWait::AfterControlUpdate, a friend room's branch). The room's own way is the host's: its packets say whether it is
// at the next vote or back in the room (s_hostPlace). Should they not have come (TrackSpectator's way out), the game's own rule: the
// race count, or two wins of a battle's team
static SectionId SectionAfterRace(bool twoPlayers) {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    Racedata::sInstance->menusScenario.settings.gametype = GAMETYPE_DEFAULT;
    const u32 kind = GetStateKind();
    const bool roomGone = sub.connectionCount <= 1 || sub.hostAid >= 12;  // (another console can be the host by now: Network/HostSwitch.hpp)
    bool racesOver;
    if (s_hostPlace != HOST_RACING) racesOver = s_hostPlace == HOST_IN_LOBBY;
    else if (IsBattleKind(kind) && (GetStateContext() & (1 << PULSAR_EXTENDEDTEAMS)) == 0) racesOver = (s_state.pages[PAGE_WINS] >> 8) >= 2 || (s_state.pages[PAGE_WINS] & 0xFF) >= 2;
    else racesOver = GetStateRaceNumber() >= static_cast<s32>(GetStateRaceCount());
    if (roomGone || racesOver) {  // the room's own screens: its lobby again, or "the room was closed"
        OS::Report("Late join: %s, to the room\n", roomGone ? "the room is gone" : "that was the last race");
        return twoPlayers ? SECTION_P2_WIFI_FROM_FROOM_RACE : SECTION_P1_WIFI_FROM_FROOM_RACE;
    }
    ApplyVoteState(*controller, sub);
    OS::Report("Late join: to the vote, as race %d of %d (wins %d-%d)\n", GetStateRaceNumber() + 2, GetStateRaceCount() + 1, s_state.pages[PAGE_WINS] >> 8, s_state.pages[PAGE_WINS] & 0xFF);
    const u32 vote = (twoPlayers ? SECTION_P2_WIFI_FROOM_VS_VOTING : SECTION_P1_WIFI_FROOM_VS_VOTING) + kind;  // VS, team VS, balloon, coin
    return static_cast<SectionId>(vote);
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
        // Which way this join goes. Direct Join: the host said its room was racing (Mgr::lateJoin). Retro WFC: the friend's status did. Back to a room by its
        // number there (LastRoom.hpp), nobody has said anything, as its host may be no friend: this way in any case, which ends as an ordinary join if the
        // room turns out to be in its lobby
        const bool isGoingBack = LastRoom::IsGoingBack();
        const bool isLate = isDirectJoin ? (mgr.lateJoin && mgr.mode == MODE_GUEST && mgr.enteredRoom) : isGoingBack || IsFriendRaceOpen(*controller, page.friendIdx);
        if (!isLate) {
            s_step = STEP_ORDINARY;
            return false;
        }
        memset(&s_state, 0, sizeof(s_state));
        s_lastClock = 0;
        s_hasClockMoved = false;
        s_hostPlace = HOST_RACING;
        s_lateAids = 0;
        s_voteWithoutStateFrames = 0;
        OS::Report("Late join: joining a race under way (%s)\n", isDirectJoin ? "Direct Join" : "Retro WFC");
        if (isGoingBack) LastRoom::ShowSearching(page);
        else page.messageWindow.SetMessage(UI::BMG_DJ_JOINING_RACE);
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
    const bool isIn = sub.localAid < 12 && sub.connectionCount > 1 && (sub.availableAids & (1 << sub.localAid)) != 0 && sub.hostAid < 12;
    if (s_step == STEP_CONNECT) {
        if (!isIn) {  // a refusal ends in an error (the game's network's own, or WatchRefusedJoin's)
            if (LastRoom::IsGoingBack()) s_frames = 0;  // that search ends by itself, and may wait for the end of the room's vote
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
        GiveUp(*controller, isIn ? "the room's state didn't come" : "the room went away");
        return false;
    }
    const HostPlace hostPlace = FindHost(*controller, sub);
    if (hostPlace == HOST_IN_LOBBY) {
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
    // The room is at its vote already and the state never came whole (this console got in as the race ended): the vote waits for
    // every console in the room, this one included, and the state only comes with the next race. Out again, the game's own way:
    // the room goes on, and the next try gets into the next race
    if (hostPlace == HOST_VOTING && !s_state.isComplete) {
        if (++s_voteWithoutStateFrames > VOTE_WITHOUT_STATE_FRAMES) {
            GiveUp(*controller, "the race was over before the room's state came");
            return false;
        }
    } else {
        s_voteWithoutStateFrames = 0;
    }
    WatchRaceClock(*rh1);
    // This console's own vote on newcomers is "closed", as a spectator's is in the game (RKNet::PacketMgr's update for one). The racing
    // consoles keep theirs open until their race ends, so the room reads as closed here exactly when the race is over, and nobody waits
    // for this console at the race's end. Not before the host's headers have brought the room's state, which it stops sending once it
    // leaves the race (but not forever: the room's race end waits for this vote)
    if (s_state.isComplete || s_frames > SUSPEND_WITHOUT_STATE_FRAMES) s_watcherVote = 1;  // NetworkTick casts it
    if (!IsEveryMiiIn(sub) || !s_state.isComplete) return true;
    // (a returning console's points: the host finds them once it has this console's Miis, which go out with everyone else's coming in)
    if (!AreStatePointsFinal() && s_frames < POINTS_WAIT_FRAMES) return true;
    const bool twoPlayers = page.localPlayerCount > 1;
    if (sub.matchingSuspended) {
        // Every console has closed its vote: the race is over, there is none to watch. To where the others are going, once the host is
        // there (its vote; its lobby is the case above)
        if (hostPlace != HOST_VOTING) return true;
        s_hostPlace = HOST_VOTING;
        sectionMgr->SetNextSection(SectionAfterRace(twoPlayers), 0);
    } else if (rh1->HasValidCourse() && s_hasClockMoved) {
        // The race's settings are in from everyone: the game's own preparation of a public room's live view, which reads them (track,
        // class, each racer's character, kart and Mii) and picks the live view's screens
        Pages::GlobeSearch* search = sectionMgr->curSection->Get<Pages::GlobeSearch>();
        if (search == nullptr) {
            GiveUp(*controller, "no search page");
            return false;
        }
        ApplyHostSettings(true);
        *reinterpret_cast<u32*>(reinterpret_cast<u8*>(search) + 0x1cf8) = IsBattleKind(GetStateKind()) ? 1 : 0;  // a battle's live view, or a race's
        *reinterpret_cast<u32*>(reinterpret_cast<u8*>(search) + 0x18c) = twoPlayers ? 2 : 1;  // the players on this console
        search->PrepareLiveView();
        ApplyTeams(*controller, true);
        s_spectating = true;
        s_spectateEndFrames = 0;
        s_spectateBehindFrames = 0;
        s_votePoll = 0;
        s_hostVoteOpen = false;
        s_afterLiveView = SECTION_NONE;
        s_spectateAids = static_cast<u16>(sub.availableAids);
        OS::Report("Late join: to the live view (race %d of %d)\n", GetStateRaceNumber() + 1, GetStateRaceCount() + 1);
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

// The same branch's wait before that: until the room reads as closed, which a public room does from a race's end to the next one's
// start (its "lbz r0, 139(r4)", the reading). A friend room's spectator waits for the host instead: until its packets say where it
// went, the next vote or the room (a friend room back in its lobby opens again)
static u32 IsLiveViewOver(u32 isRoomClosed) {
    if (!s_spectating) return isRoomClosed;
    return s_hostPlace != HOST_RACING;
}
// r3 (the section manager) and r8 (the section's id) are used after it; the answer goes in r0
asmFunc LiveViewEndCheck() {
    ASM(
        nofralloc;
    stwu r1, -0x20(r1);
    mflr r0;
    stw r0, 0x24(r1);
    stw r3, 0x10(r1);
    stw r8, 0x14(r1);
    lbz r3, 139(r4);
    bl IsLiveViewOver;
    mr r12, r3;
    lwz r3, 0x10(r1);
    lwz r8, 0x14(r1);
    lwz r0, 0x24(r1);
    mtlr r0;
    mr r0, r12;
    addi r1, r1, 0x20;
    blr;
        )
}
kmCall(0x8064f3f4, LiveViewEndCheck);

// Every race frame of a spectator: the host's pages go on being read (a battle's wins, a knockout's statuses and the teams as they are at
// the race's end), the consoles that come in meanwhile are kept, and once the race is over, where the host goes. And two ways out of the
// live view: should its last page never let go, and should its race never end at all
static void TrackSpectator() {
    if (!s_spectating || s_afterLiveView != SECTION_NONE) return;
    const Raceinfo* raceinfo = Raceinfo::sInstance;
    SectionMgr* sectionMgr = SectionMgr::sInstance;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (raceinfo == nullptr || sectionMgr == nullptr || controller == nullptr) return;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    ReadRaceHeaders(*controller, sub);
    s_lateAids |= static_cast<u16>(sub.availableAids) & ~s_spectateAids;
    if (raceinfo->stage < RACESTAGE_FINISHED) {
        s_spectateEndFrames = 0;
        // The race should be over here before the host is anywhere else. A console that can't keep up never gets there: a test console
        // at 10 frames a second went on watching a battle that was over (2026-12-18), the room waited for it at its vote for 3 minutes
        // and then broke up for everyone. So it goes where the host went
        const HostPlace place = FindHost(*controller, sub);
        if (place == HOST_RACING) {
            s_spectateBehindFrames = 0;
        } else if (++s_spectateBehindFrames > SPECTATE_BEHIND_FRAMES) {
            s_hostPlace = place;
            OS::Report("Late join: the host is %s and this console's live view isn't over: leaving it\n", place == HOST_VOTING ? "at the vote" : "back in the room");
            sectionMgr->SetNextSection(LeaveLiveView(), 0);
            sectionMgr->RequestSceneChange(0, 0xFF);
        }
        return;
    }
    if (s_hostPlace == HOST_RACING) {
        if (s_votePoll == 0) s_votePoll = 1;  // NetworkTick asks the host for the votes from here on
        s_hostPlace = FindHost(*controller, sub);
        if (s_hostPlace == HOST_RACING && s_hostVoteOpen) s_hostPlace = HOST_IN_LOBBY;
        if (s_hostPlace != HOST_RACING) OS::Report("Late join: the host is %s\n", s_hostPlace == HOST_VOTING ? "at the vote" : "back in the room");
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
    firstPlayerPoints = GetStatePoints(0);
    secondPlayerPoints = GetStatePoints(1);
    OS::Report("Late join: points from before, %d\n", firstPlayerPoints);
}

// The live view's own text, top left: "You will join the next race (n players). Please wait a moment." (CtrlRaceLiveMessage's onInit:
// its SetMessage, the text's id kept at +408 for its onUpdate, which shows it again whenever the number of players changes). Not so in
// a knockout: the console is out until the next one
static void LiveMessageInit(LayoutUIControl& message, u32 bmgId, const Text::Info* info) {
    if (s_spectating && (GetStateContext() & (1 << PULSAR_MODE_KO)) != 0) {
        bmgId = UI::BMG_DJ_WATCHING_KO;
        *reinterpret_cast<u32*>(reinterpret_cast<u8*>(&message) + 408) = bmgId;
    }
    message.SetMessage(bmgId, info);
}
kmCall(0x807efb70, LiveMessageInit);

static bool IsLiveViewSection(SectionId id) {
    return (id >= SECTION_P1_WIFI_VS_LIVEVIEW && id <= SECTION_P2_WIFI_VS_LIVEVIEW) || (id >= SECTION_P1_WIFI_BT_LIVEVIEW && id <= SECTION_P2_WIFI_BT_LIVEVIEW);
}

// Every screen change: where the room is; the guest's side ends with anything but the live view and the vote
static void TrackSection() {
    const SectionId id = SectionMgr::sInstance->curSection->sectionId;
    const bool wasRaceOpen = s_raceOpen;
    s_raceOpen = false;
    s_raceRunning = false;
    s_publicRaceOver = false;
    s_step = STEP_IDLE;  // the screens are new ones
    s_afterLiveView = SECTION_NONE;
    s_votePoll = 0;
    if (id >= SECTION_P1_WIFI_FROOM_VS_VOTING && id <= SECTION_P2_WIFI_FROOM_COIN_VOTING) {
        s_phase = PHASE_VOTE;
        s_spectating = false;
        s_watcherVote = -1;  // a member like any other from here
        const u32 kind = (id - SECTION_P1_WIFI_FROOM_VS_VOTING) % 4;  // VS, team VS, balloon, coin; then the same for two players
        if (wasRaceOpen) PublishHostStatus(false, IsBattleKind(kind));  // TrackRace says so when the race ends: once more, should that have been missed
    } else if (id >= SECTION_P1_WIFI_FRIEND_VS && id <= SECTION_P2_WIFI_FRIEND_COIN) {
        s_phase = PHASE_RACE;
        s_spectating = false;
        s_restorePoints = false;
        s_watcherVote = -1;
    } else {
        s_phase = PHASE_ROOM;
        if (!IsLiveViewSection(id)) {
            ClearPoints();  // the room's races are over, or the room is
            s_raceAids = 0;  // nobody is a newcomer at the next GP's first vote (GetNewcomers)
            s_spectating = false;
            s_restorePoints = false;
            s_cameLate = false;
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
