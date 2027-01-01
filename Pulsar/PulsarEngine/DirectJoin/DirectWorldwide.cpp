/*
Worldwide rooms on Direct Join (2026-12-13). Not in the pack Direct Join comes from.

A worldwide room needs a server for one thing only: to know who else is looking. Everything else is the game's own code, running between
the consoles, and it is left as it is:
 - the game's search (Pages::GlobeSearch, RKNet::Controller::StartSearchRegion) calls DWC_ConnectToAnybodyAsync, DWC's "anybody" matching;
 - a console that looks waits in DWC_MATCH_STATE_CL_SEARCH_HOST. It takes the first reservation that comes and becomes the room's host by
   that, all in DWC; later ones join the host. A host that leaves is replaced by DWC itself. A reservation that gets no answer, or a
   refusal, sends DWC back to looking by itself (no error), which the friend room's matching types do not do;
 - voting, the races, the room closing for a race's start and newcomers watching until the next one: RKNet and the pages, as on any server.

What the game would ask GameSpy's server list is answered by Direct Join's room server instead (DirectJoinServer/djserver.py, the
WorldwidePacket of DirectJoin.hpp):
 - while it looks alone, a console sends STATUS every 2 s. The server answers PEER (join this console), or NONE. It names the fullest open
   room; nobody while a room is only closed for a race's start (so everybody waits for the same room); else the console that has been
   looking the longest, so of two that look the newer joins the older and they never ask each other;
 - the named console gets PUNCH, and sends a packet toward the newcomer: both routers are open for each other;
 - the newcomer sends HELLOs to the named console until its HELLO_ACK comes. That one says in its flags whether the console can take
   anybody right now. Then the reservation goes out, as the server list's callback would have sent it (DWCi_SBCallback);
 - a room's host sends STATUS every 5 s, and at once when its players or its open/closed state change; a guest says once that it looks
   no more. So the server always knows each room's host, also after a host change;
 - since Beta 113 a host sends ROSTER with each STATUS: who plays in its room (Mii names, friend code, VR); a console that looks alone sends
   its own every 10 s. The room server keeps that for the pack's Discord bot, which shows the rooms in its channel (djserver.py's API).

Addresses. The room's list of players must hold everybody's public address, for the others to connect to: it is what the room server sees
us at (wwSelfIp/Port, into MatchControl::qr2IP/qr2Port before the search). Two consoles in one home (or two Dolphins on one PC) can't
reach each other there, as routers rarely send packets for their own public address back inside: the room server gives such two each
other's home-network address, a match command for a console behind our own public address goes to its home address (the room's list has
both), and so does the connection.

Threads: the stages before the search (WorldwideUpdate) run on the menu thread, as Mgr::Update. Everything else runs on the network
thread, where DWC runs: WorldwideTick is called from RKNet's loop, and the packets arrive in GT2's callback.
*/

#include <DirectJoin/DirectJoin.hpp>
#include <DirectJoin/LateJoin.hpp>
#include <DirectJoin/Net/IOSSocket.hpp>
#include <Tracks/TrackUpdate.hpp>
#include <runtimeWrite.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/USER.hpp>
#include <MarioKartWii/RKNet/SELECT.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/RKSYS/RKSYSMgr.hpp>
#include <MarioKartWii/RKSYS/LicenseMgr.hpp>
#include <core/rvl/DWC/DWCAccount.hpp>
#include <Network/Rating/PlayerRating.hpp>
#include <Network/WorldwideRooms.hpp>
#include <core/rvl/DWC/DWCCore.hpp>
#include <core/rvl/DWC/DWCMatch.hpp>
#include <core/rvl/OS/OS.hpp>
#include <include/c_string.h>
#include <PulsarSystem.hpp>

extern "C" {
BOOL DWC_ConnectToAnybodyAsync(u8 numEntry, const char* addFilter, void* matchedCb, void* matchedParam, void* newClientCb,
                               void* newClientParam, void* evalCb, void* evalParam, void* attemptCb, void* userData,
                               void* attemptParam);  // 800d1840
void DWC_ProcessFriendsMatch(void);  // 800d115c
u32 DWC_GetAidBitmap(void);  // 800d24b4
BOOL DWC_IsServerMyself(void);  // 800d2760
BOOL DWC_GetSuspendMatch(void);  // 800d49b4
}

namespace Pulsar {
namespace DirectJoin {

// The menus offer worldwide rooms (the "Worldwide / Friend Room" question, DirectJoinUI.cpp). Off, Direct Join is as it was before them
bool worldwideOffered = true;

static u32 NowMs() {
    return static_cast<u32>(OS::TicksToMilliseconds(OS::GetTime()));
}

// now is at or past `at`. Both are the console's clock in milliseconds, cut to 32 bits: a number that wraps around every 49 days, so
// `at` must be a time set from the clock (a "next time" left at 0 is in the past on some days and in the future on others: on 2026-12-13
// that kept every console whose clock wasn't in the right 25 days from ever asking the room server)
static bool IsPast(u32 now, u32 at) {
    return static_cast<s32>(now - at) >= 0;
}

static u32 CountPlayers() {
    u32 bitmap = DWC_GetAidBitmap();
    u32 count = 0;
    for (; bitmap != 0; bitmap >>= 1) count += bitmap & 1;
    return count;
}

void Mgr::StartWorldwide() {
    Reset();
    mode = MODE_WORLDWIDE;
    stage = STAGE_BRINGUP;
    // what the room server knows us by, with our profile id and the address it sees us at (until 2026-12-13 a number from the clock that
    // only matched answers to questions: anybody could speak for any profile id there)
    wwToken = ServerToken();
    wwPool = WORLDWIDE_POOL_VS;
    wwLastPlayers = -1;
    wwLastFlags = -1;
}

void Mgr::SendWorldwideStatus(u8 flags, u8 players) {
    const DWC::FriendsMatchControl* fmc = DWC::FriendsMatchControl::sInstance;
    const u32 serverIp = traversalIp;
    if (fmc == nullptr || fmc->gt2Socket == nullptr || serverIp == 0) return;
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    WorldwidePacket packet;
    memset(&packet, 0, sizeof(packet));
    packet.magic = WORLDWIDE_MAGIC;
    packet.version = WORLDWIDE_VERSION;
    packet.type = WorldwidePacket::STATUS;
    packet.players = players;
    packet.flags = flags;
    packet.roomKey = Tracks::GetRoomKey();  // the server only names games with the same one: the same pack and the same tracks
    packet.pid = GetSavedProfileId();
    packet.pool = wwPool;
    packet.groupId = mc != nullptr ? mc->groupId : 0;
    packet.ip = discoveredIp;  // as TraversalPacket's: only used by a server on our own network
    packet.port = localPort;
    packet.lanPort = localPort;
    packet.lanIp = lanIp;
    packet.token = wwToken;
    if ((flags & WorldwidePacket::FLAG_ONE_ROOM) != 0) packet.selfIp = Network::WorldwideRooms::GetWantedId();
    Net::SendToRaw(static_cast<s32>(fmc->gt2Socket->socket), serverIp, traversalPort, &packet, sizeof(packet));
}

// --- ROSTER (since Beta 113): who plays, for the room server's API ---

// A console's VR (BR in a battle pool) as the room shows it: its SELECT packet's while voting, kept for the races that follow (no SELECT
// packets then), else its USER packet's, 30000 at most. On the network thread, where the packets come in
static u32 rosterRating[12];
static u64 rosterRatingFc[12];
static u32 GetRosterRating(u8 aid, bool isBattle, const RKNet::USERPacket& user) {
    if (RKNet::SELECTHandler::sInstance != nullptr) {
        const u32 rating = Network::GetPlayerRating(aid, isBattle, 0);
        if (rating != 0) {
            rosterRating[aid] = rating;
            rosterRatingFc[aid] = user.fc;
            return rating;
        }
    }
    if (rosterRatingFc[aid] == user.fc && rosterRating[aid] != 0) return rosterRating[aid];
    return isBattle ? user.br : user.vr;
}

static void FillRosterEntry(WorldwideRosterEntry& entry, u8 aid, const RKNet::USERPacket& user, u8 players, u32 rating) {
    entry.fc = user.fc;
    entry.pid = static_cast<u32>(user.fc);  // a friend code's low 32 bits are the profile id
    entry.rating = rating;
    entry.players = players == 2 ? 2 : 1;
    entry.aid = aid;
    for (u32 i = 0; i < 2; ++i) {
        if (i == 1 && entry.players < 2) break;
        if ((user.rflPacket.presentMiis & (1 << i)) == 0) continue;
        memcpy(entry.names[i], user.rflPacket.rawMiis[i].miiName, sizeof(entry.names[i]));
    }
}

// Ours from the license, while we look alone: the USER packet to send isn't made before a room (its name, its friend code, its rating)
static bool FillOwnFromLicense(WorldwideRosterEntry& entry, bool isBattle) {
    const RKSYS::Mgr* rksys = RKSYS::Mgr::sInstance;
    if (rksys == nullptr || rksys->curLicenseId < 0 || rksys->curLicenseId >= 4) return false;
    const RKSYS::LicenseMgr& license = rksys->licenses[rksys->curLicenseId];
    entry.pid = static_cast<u32>(license.dwcAccUserData.gsProfileId);
    entry.fc = entry.pid != 0 ? DWC::CreateFriendKey(&license.dwcAccUserData) : 0;
    entry.rating = Network::GetLicenseRating(isBattle);
    entry.players = 1;
    memcpy(entry.names[0], license.miiName, sizeof(entry.names[0]));
    return true;
}

void Mgr::SendWorldwideRoster(bool isAlone) {
    const DWC::FriendsMatchControl* fmc = DWC::FriendsMatchControl::sInstance;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const RKNet::USERHandler* user = RKNet::USERHandler::sInstance;
    if (fmc == nullptr || fmc->gt2Socket == nullptr || traversalIp == 0 || controller == nullptr) return;
    const bool hasUser = user != nullptr && user->isInitialized;  // a room's players come from its USER packets (none yet as it forms)
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    const bool isBattle = (wwPool & 0xFFFF0000) == WORLDWIDE_POOL_BATTLE_KIND;
    WorldwideRosterPacket packet;
    memset(&packet, 0, sizeof(packet));
    u32 count = 0;
    // ours first: the USER packet we send (or the license, before the USER packets), our license's rating
    if (hasUser) {
        FillRosterEntry(packet.entries[count++], sub.localAid, user->toSendPacket, sub.localPlayerCount, Network::GetLicenseRating(isBattle));
    }
    else if (!FillOwnFromLicense(packet.entries[count++], isBattle)) return;
    if (!isAlone) {
        const u32 aids = DWC_GetAidBitmap();
        for (u8 aid = 0; aid < 12 && count < 12; ++aid) {
            if ((aids & (1 << aid)) == 0 || aid == sub.localAid) continue;
            WorldwideRosterEntry& entry = packet.entries[count++];
            if (!hasUser || (user->aidsThatHaveGivenMiis & (1 << aid)) == 0) {  // just joined: no names yet
                entry.aid = aid;
                entry.players = 1;
                continue;
            }
            const RKNet::USERPacket& theirs = user->receivedPackets[aid];
            FillRosterEntry(entry, aid, theirs, sub.connectionUserDatas[aid].playersAtConsole, GetRosterRating(aid, isBattle, theirs));
        }
    }
    WorldwidePacket& header = packet.header;
    header.magic = WORLDWIDE_MAGIC;
    header.version = WORLDWIDE_VERSION;
    header.type = WorldwidePacket::ROSTER;
    header.players = static_cast<u8>(count);
    header.flags = (RKNet::SELECTHandler::sInstance != nullptr ? WorldwidePacket::FLAG_VOTING : 0) |
                   (Raceinfo::sInstance != nullptr ? WorldwidePacket::FLAG_RACING : 0);  // the game closes the room for votes and races
    header.roomKey = Tracks::GetRoomKey();
    header.pid = GetSavedProfileId();
    header.pool = wwPool;
    header.groupId = mc != nullptr ? mc->groupId : 0;
    header.token = wwToken;
    const u32 size = sizeof(WorldwidePacket) + count * sizeof(WorldwideRosterEntry);
    Net::SendToRaw(static_cast<s32>(fmc->gt2Socket->socket), traversalIp, traversalPort, &packet, size);
}

// The stages before the game's search, on the menu thread: after the socket is up (BringUpDwcOffline) and the address task has found the
// room server (GuestStunTask), ask it where it sees us. Its answer arrives on the network thread (OnWorldwidePacket)
void Mgr::WorldwideUpdate() {
    if (stage != STAGE_WW_SERVER) return;
    const u32 now = NowMs();
    if (!discoveryDone) {
        if (stageFrames > 12 * 60) {  // the task never came back
            failReason = FAIL_NO_SERVER;
            stage = STAGE_FAILED;
        }
        wwPeerSinceMs = 0;
        return;
    }
    if (wwPeerSinceMs == 0) {  // the server's time to answer starts when its address is known, and the first STATUS goes out now
        wwPeerSinceMs = now != 0 ? now : 1;
        wwNextStatusMs = now;
    }
    if (traversalIp == 0) {
        OS::Report("DJ: worldwide: the room server's address wasn't found\n");
        failReason = FAIL_SERVER_NOT_FOUND;
        stage = STAGE_FAILED;
        return;
    }
    if (wwSelfIp != 0) {
        DWC::MatchControl* mc = DWC::MatchControl::sInstance;
        if (mc != nullptr) {
            mc->qr2IP = wwSelfIp;
            mc->qr2Port = wwSelfPort;
        }
        publicIp = wwSelfIp;
        OS::Report("DJ: worldwide: the room server sees us at %08x:%d\n", wwSelfIp, wwSelfPort);
        stage = STAGE_WW_READY;
        stageFrames = 0;
        return;
    }
    if (now - wwPeerSinceMs > WORLDWIDE_SERVER_TIMEOUT_MS) {
        OS::Report("DJ: worldwide: no answer from the room server\n");
        failReason = FAIL_NO_SERVER;
        stage = STAGE_FAILED;
        return;
    }
    if (IsPast(now, wwNextStatusMs)) {
        // with no flags: the server says where it sees us, and doesn't list us (no mode is picked yet: nobody may be sent to us)
        wwNextStatusMs = now + 1000;
        SendWorldwideStatus(0, 1);
    }
}

// --- Hook: the null server browser inside DWCi_ConnectToAnybodyAsync ---------------------
// As DirectMatch.cpp's SkipNullServerBrowserBail does for DWCi_ConnectToGameServerFromGroupId: with no GameSpy login there is no
// server browser, and the game answers that with DWCi_HandleSBError(5), which would end the search with an error. Going on with none is
// the state Direct Join's friend rooms already run in: its updates are suppressed (DirectJoinHooks.cpp), QR2 too.
static int SkipNullServerBrowserBailAnybody(int sbError) {
    if (Mgr::IsActive()) return 0;
    return DWC::DWCi_HandleSBError(sbError);
}
kmCall(0x800d53ac, SkipNullServerBrowserBailAnybody);

// --- Hook: the game's worldwide search (RKNet::Controller::ConnectToAnybodyAsync's DWC call) ---
// The game's own call, then what the server list's answer to "where am I" would have done: our own record at the head of the list, and
// the match's start (DWC_MATCH_STATE_CL_SEARCH_HOST for this matching type)
static BOOL WorldwideSearch(u8 numEntry, const char* addFilter, void* matchedCb, void* matchedParam, void* newClientCb,
                            void* newClientParam, void* evalCb, void* evalParam, void* attemptCb, void* userData,
                            void* attemptParam) {
    Mgr& mgr = Mgr::sInstance;
    if (!Mgr::IsWorldwide()) {
        addFilter = Network::WorldwideRooms::OnSearch(addFilter);  // the room the player has picked, if one
        return DWC_ConnectToAnybodyAsync(numEntry, addFilter, matchedCb, matchedParam, newClientCb, newClientParam, evalCb, evalParam,
                                         attemptCb, userData, attemptParam);
    }
    DWC::FriendsMatchControl* fmc = DWC::FriendsMatchControl::sInstance;
    if (fmc != nullptr) fmc->state = DWC::DWC_STATE_ONLINE;  // what the call wants, as DirectMatch.cpp's GuestConnectToRoom
    const BOOL ret = DWC_ConnectToAnybodyAsync(numEntry, addFilter, matchedCb, matchedParam, newClientCb, newClientParam, evalCb,
                                               evalParam, attemptCb, userData, attemptParam);
    if (ret == 0) {
        // RKNet's loop goes on as if the search ran: have it ask again (WorldwideTick), a few times
        OS::Report("DJ: worldwide: DWC refused the search (dwcState=%d)\n", fmc != nullptr ? fmc->state : -1);
        mgr.wwRetrySearch = mgr.wwRetries < 5;
        ++mgr.wwRetries;
        return 0;
    }
    mgr.OnWorldwideSearchStarted();
    return ret;
}
kmCall(0x806595a0, WorldwideSearch);

void Mgr::OnWorldwideSearchStarted() {
    DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc == nullptr) return;
    // which worldwide: the kind of race the game's mode page started (VS or battle), and the region it set (0x29B is Online TT)
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    const bool isBattle = controller != nullptr &&
                          (controller->roomType == RKNet::ROOMTYPE_BT_WW || controller->roomType == RKNet::ROOMTYPE_BT_REGIONAL);
    const u32 region = System::sInstance != nullptr ? System::sInstance->netMgr.region : 0x29A;
    wwPool = (isBattle ? WORLDWIDE_POOL_BATTLE_KIND : WORLDWIDE_POOL_VS_KIND) | (region & 0xFFFF);
    mc->qr2IP = wwSelfIp;
    mc->qr2Port = wwSelfPort;
    CompleteSelfLookup(false, true);
    wwPeerPid = 0;
    wwPeerSeen = false;
    wwSeenIp = 0;
    wwSaidLeft = false;
    wwLeftUntilMs = 0;
    wwRetries = 0;
    wwLastPlayers = -1;
    wwLastFlags = -1;
    wwNextStatusMs = NowMs();
    wwNextRosterMs = wwNextStatusMs;
    stage = STAGE_WW_ROOM;
    wwSearching = true;
    OS::Report("DJ: worldwide: looking for players (pool %08x, state %d)\n", wwPool, mc->state);
}

void Mgr::DropWorldwidePeer(const char* why, u32 avoidMs) {
    const u32 now = NowMs();
    if (wwPeerPid != 0) OS::Report("DJ: worldwide: giving up on pid %u (%s)\n", wwPeerPid, why);
    wwAvoidPid = wwPeerPid;
    wwAvoidUntilMs = now + avoidMs;
    wwPeerPid = 0;
    wwPeerSeen = false;
    wwNextStatusMs = now + 300;
}

// --- Hook: RKNet's network loop (RKNet::Controller::MainLoop's DWC_ProcessFriendsMatch) ---
static void ProcessFriendsMatchAndWorldwide() {
    DWC_ProcessFriendsMatch();
    Mgr::sInstance.CloseOldSocket();
    RepeatTellAddress();
    CloseHalfwayJoin();
    KnockAtRelayed();
    Mgr::sInstance.WorldwideTick();
    Mgr::sInstance.LiveTick();
    LateJoin::NetworkTick();  // a friend room's late join, on Retro WFC as well (LateJoin.cpp)
    Network::WorldwideRooms::NetworkTick();
}
kmCall(0x80657688, ProcessFriendsMatchAndWorldwide);

void Mgr::WorldwideTick() {
    if (mode != MODE_WORLDWIDE) return;
    RKNet::Controller* controller = RKNet::Controller::sInstance;
    DWC::FriendsMatchControl* fmc = DWC::FriendsMatchControl::sInstance;
    DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (controller == nullptr || fmc == nullptr || mc == nullptr || fmc->gt2Socket == nullptr) return;
    if (wwRetrySearch) {  // DWC refused the search: the loop asks again when it is idle with a room type set
        wwRetrySearch = false;
        if (controller->connectionState == RKNet::CONNECTIONSTATE_ROOM && controller->roomType != RKNet::ROOMTYPE_NONE) {
            fmc->state = DWC::DWC_STATE_ONLINE;
            controller->connectionState = RKNet::CONNECTIONSTATE_IDLE;
        }
        return;
    }
    const u32 now = NowMs();
    if (!wwSearching) {
        // no search under way (the game's mode page, before a search or between two): a message to the room server now and then keeps
        // the router's entry for our socket, so that our public port is still the one the server told us when the next search starts
        if (wwSelfIp != 0 && (stage == STAGE_WW_READY || stage == STAGE_WW_ROOM) && IsPast(now, wwNextStatusMs)) {
            wwNextStatusMs = now + WORLDWIDE_IDLE_MS;
            SendWorldwideStatus(0, 1);
        }
        return;
    }
    if (controller->roomType == RKNet::ROOMTYPE_NONE) {
        // the game left its search or its room (the loop closed the connections and cancelled the match): the room server forgets us,
        // until the game's next search
        OS::Report("DJ: worldwide: the game stopped looking\n");
        wwSearching = false;
        wwPeerPid = 0;
        wwPeerSeen = false;
        wwNextStatusMs = now + WORLDWIDE_IDLE_MS;
        SendWorldwideStatus(0, 1);
        return;
    }
    mc->sbUpdateRequestTime = 0;  // the server browser's updates never answer here: no timeout for them

    if (mc->state == DWC::DWC_MATCH_STATE_SEARCH_OWN) {
        // a newcomer that never arrived: DWC starts its search over, and asks the server list for itself again. Answer as at the start
        OS::Report("DJ: worldwide: DWC starts looking again\n");
        mc->qr2IP = wwSelfIp;
        mc->qr2Port = wwSelfPort;
        CompleteSelfLookup(false, true);
    }
    const s32 state = mc->state;
    const u32 players = CountPlayers();
    if (state == DWC::DWC_MATCH_STATE_CL_SEARCH_HOST && wwPeerPid != 0 && wwPeerSeen) {
        // our reservation is over, and DWC went back to looking by itself: at any of its steps. (Up to Beta 170 we only saw it when the
        // first one had failed: after a later one we waited for that console for ever)
        DropWorldwidePeer("no answer, refused or busy", 4000);
        Network::WorldwideRooms::OnWantedFailed(false);
    }
    if (state == DWC::DWC_MATCH_STATE_CL_GT2 && mc->inMeshMaking == 0 && mc->commandControl.command == DWC::MATCH_COMMAND_TELL_ADDR &&
        mc->commandControl.count < 4) {
        // the console we join doesn't connect to us. DWC says our address again 5 times, every 6 s, before it looks for another room; by then
        // that console has long given up (RepeatTellAddress). Once is enough: 12 s
        mc->commandControl.count = 4;
    }

    if (players < 2) {
        wwLastPlayers = -1;  // a room to come says so at once
        wwLastFlags = -1;
        if (state == DWC::DWC_MATCH_STATE_SV_WAITING) {
            // host of nobody (the others left, or a newcomer never arrived): it can't join anybody now, but can be joined
            if (IsPast(now, wwNextStatusMs)) {
                wwNextStatusMs = now + WORLDWIDE_LOOK_MS;
                SendWorldwideStatus(WorldwidePacket::FLAG_HOST, 1);
                if (IsPast(now, wwNextRosterMs)) {
                    wwNextRosterMs = now + WORLDWIDE_ROSTER_MS;
                    SendWorldwideRoster(true);
                }
            }
            return;
        }
        if (state != DWC::DWC_MATCH_STATE_CL_SEARCH_HOST) return;  // a reservation, ours or somebody's, is on its way
        if (wwPeerPid == 0) {
            if (IsPast(now, wwNextStatusMs)) {
                wwNextStatusMs = now + WORLDWIDE_LOOK_MS;
                //(for one room alone: without HOST, and the server sends nobody here)
                SendWorldwideStatus(WorldwidePacket::FLAG_WANT | (Network::WorldwideRooms::GetWantedId() != 0 ? WorldwidePacket::FLAG_ONE_ROOM : WorldwidePacket::FLAG_HOST), 1);
                if (IsPast(now, wwNextRosterMs)) {
                    wwNextRosterMs = now + WORLDWIDE_ROSTER_MS;
                    SendWorldwideRoster(true);
                }
            }
            return;
        }
        if (wwPeerSeen) return;
        if (now - wwPeerSinceMs > WORLDWIDE_HELLO_TIMEOUT_MS) {
            DropWorldwidePeer("unreachable", 8000);
            Network::WorldwideRooms::OnWantedFailed(true);
            return;
        }
        if (IsPast(now, wwNextHelloMs)) {
            wwNextHelloMs = now + WORLDWIDE_HELLO_MS;
            SendControl(wwPeerIp, wwPeerPort, ControlPacket::HELLO, 0, 0, 0, CONTROL_FLAG_WORLDWIDE);
            if (wwPeerLanIp != 0) SendControl(wwPeerLanIp, wwPeerLanPort, ControlPacket::HELLO, 0, 0, 0, CONTROL_FLAG_WORLDWIDE);
        }
        return;
    }

    // in a room
    wwPeerPid = 0;
    wwPeerSeen = false;
    if (DWC_IsServerMyself()) {
        const s32 flags = WorldwidePacket::FLAG_HOST | (DWC_GetSuspendMatch() ? WorldwidePacket::FLAG_CLOSED : 0);
        if (IsPast(now, wwNextStatusMs) || static_cast<s32>(players) != wwLastPlayers || flags != wwLastFlags) {
            wwNextStatusMs = now + WORLDWIDE_HOST_MS;
            wwLastPlayers = players;
            wwLastFlags = flags;
            wwLeftUntilMs = 0;
            SendWorldwideStatus(static_cast<u8>(flags), static_cast<u8>(players));
            SendWorldwideRoster(false);  // who plays here, with each STATUS
            wwNextRosterMs = now;  // and as soon as we look alone again
        }
    } else if (wwLastFlags != 0) {  // a guest now: the server is told that we look no more, a few times against a lost one
        wwLastFlags = 0;
        wwLastPlayers = players;
        wwLeftUntilMs = now + 2500;
        wwNextStatusMs = now;
    } else if (wwLeftUntilMs != 0 && IsPast(now, wwNextStatusMs)) {
        wwNextStatusMs = now + 1000;
        SendWorldwideStatus(0, static_cast<u8>(players));
        if (IsPast(now, wwLeftUntilMs)) wwLeftUntilMs = 0;
    }
}

// The room server's answers (DirectTransport.cpp's tap hands them over)
void Mgr::OnWorldwidePacket(u32 srcIp, u16 srcPort, const WorldwidePacket& packet) {
    if (mode != MODE_WORLDWIDE || traversalIp == 0 || srcIp != traversalIp || srcPort != traversalPort) return;  // only our server
    if (packet.version != WORLDWIDE_VERSION || packet.roomKey != Tracks::GetRoomKey() || packet.pool != wwPool) return;
    if (packet.type != WorldwidePacket::PUNCH && packet.token != wwToken) return;  // an earlier session's
    const u32 now = NowMs();
    traversalAnswerMs = now != 0 ? now : 1;
    DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (packet.selfIp != 0 && wwSelfIp == 0) {
        wwSelfPort = packet.selfPort;
        wwSelfIp = packet.selfIp;  // last: WorldwideUpdate reads the pair from the menu thread
    } else if (packet.selfIp != 0 && (packet.selfIp != wwSelfIp || packet.selfPort != wwSelfPort) && wwSearching && mc != nullptr &&
               mc->state == DWC::DWC_MATCH_STATE_CL_SEARCH_HOST && wwPeerPid == 0 && CountPlayers() < 2) {
        // the router gave our socket another public address meanwhile. While we look alone and are after nobody, what the room's list
        // will say about us can still follow: our own record and what reservations carry
        OS::Report("DJ: worldwide: the room server sees us at %08x:%d now\n", packet.selfIp, packet.selfPort);
        wwSelfPort = packet.selfPort;
        wwSelfIp = packet.selfIp;
        mc->qr2IP = packet.selfIp;
        mc->qr2Port = packet.selfPort;
        const int count = mc->nodeCount < 32 ? mc->nodeCount : 32;
        for (int i = 0; i < count; ++i) {
            if (mc->nodes[i].pid != static_cast<u32>(mc->profileID)) continue;
            mc->nodes[i].publicIP = packet.selfIp;
            mc->nodes[i].publicPort = packet.selfPort;
        }
    }
    wwCount = packet.count;
    switch (packet.type) {
        case WorldwidePacket::PEER: {
            wwBusy = false;
            if (!wwSearching || wwPeerPid != 0 || mc == nullptr) return;
            if (mc->state != DWC::DWC_MATCH_STATE_CL_SEARCH_HOST || CountPlayers() >= 2) return;  // not looking any more
            if (packet.pid == 0 || packet.pid == GetSavedProfileId() || packet.ip == 0 || packet.port == 0) return;
            if (packet.pid == wwAvoidPid && !IsPast(now, wwAvoidUntilMs)) return;
            wwPeerIp = packet.ip;
            wwPeerPort = packet.port;
            wwPeerLanIp = packet.lanIp;
            wwPeerLanPort = packet.lanPort;
            wwPeerSeen = false;
            wwPeerSinceMs = now;
            wwNextHelloMs = now;
            wwPeerPid = packet.pid;
            Network::WorldwideRooms::OnWantedAnswer(false, false, false);
            OS::Report("DJ: worldwide: the room server names pid %u at %08x:%d (%d there)\n", packet.pid, packet.ip, packet.port,
                       packet.players);
            break;
        }
        case WorldwidePacket::NONE:
            wwBusy = (packet.flags & WorldwidePacket::FLAG_BUSY) != 0;
            Network::WorldwideRooms::OnWantedAnswer(wwBusy, (packet.flags & WorldwidePacket::FLAG_FULL) != 0, (packet.flags & WorldwidePacket::FLAG_GONE) != 0);
            break;
        case WorldwidePacket::PUNCH:
            if (!wwSearching) return;
            OS::Report("DJ: worldwide: %08x:%d is coming, punching\n", packet.ip, packet.port);
            PunchTo(packet.ip, packet.port);
            if (packet.lanIp != 0) PunchTo(packet.lanIp, packet.lanPort);
            break;
        default:
            break;
    }
}

// A newcomer's HELLO. Answered by whoever looks for a worldwide room or is in one; the flags say whether it can take the newcomer now: a
// console that looks alone and isn't after somebody itself, a host of nobody, or a room's host that isn't busy with another newcomer
void Mgr::OnWorldwideHello(u32 srcIp, u16 srcPort, const ControlPacket& packet) {
    if (!wwSearching || (packet.flags & CONTROL_FLAG_WORLDWIDE) == 0) return;
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc == nullptr) return;
    const s32 state = mc->state;
    bool canTake;
    if (CountPlayers() < 2) {
        canTake = (state == DWC::DWC_MATCH_STATE_CL_SEARCH_HOST && wwPeerPid == 0) || state == DWC::DWC_MATCH_STATE_SV_WAITING;
    } else {
        canTake = DWC_IsServerMyself() && state == DWC::DWC_MATCH_STATE_SV_WAITING && !DWC_GetSuspendMatch();  // nor closed for a race's start
    }
    SendControl(srcIp, srcPort, ControlPacket::HELLO_ACK, mc->groupId, srcIp, srcPort,
                CONTROL_FLAG_WORLDWIDE | (canTake ? 0 : CONTROL_FLAG_CANT_TAKE));
}

// The named console's answer: the reservation goes to where it came from, as DWC's server list callback sends it (newNodeInfo, state,
// DWCi_SendResvCommand). DWC then goes on by itself: connected, or back to looking after 6 seconds without an answer or after a refusal
void Mgr::OnWorldwideHelloAck(u32 srcIp, u16 srcPort, const ControlPacket& packet) {
    DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (!wwSearching || mc == nullptr || (packet.flags & CONTROL_FLAG_WORLDWIDE) == 0) return;
    if (wwPeerPid == 0 || packet.pid != wwPeerPid || wwPeerSeen) return;
    // only from where our HELLOs went: the address the room server named, or the home-network one it gave for a console of our own home
    // (until 2026-12-13 the named console's profile id was enough, from any address: anybody could answer in its place)
    if (srcIp != wwPeerIp && (wwPeerLanIp == 0 || srcIp != wwPeerLanIp)) return;
    if (mc->state != DWC::DWC_MATCH_STATE_CL_SEARCH_HOST || CountPlayers() >= 2) return;
    if ((packet.flags & CONTROL_FLAG_CANT_TAKE) != 0) {
        DropWorldwidePeer("it can't take anybody now", 1000);
        return;
    }
    wwPeerSeen = true;
    wwPeerIp = srcIp;
    wwPeerPort = srcPort;
    wwSeenIp = packet.ipA;
    wwSeenPort = packet.portA;
    memset(&mc->newNodeInfo, 0, sizeof(mc->newNodeInfo));
    mc->newNodeInfo.pid = wwPeerPid;
    mc->newNodeInfo.publicIP = srcIp;
    mc->newNodeInfo.publicPort = srcPort;
    mc->newNodeInfo.localIP = wwPeerLanIp;
    mc->newNodeInfo.localPort = wwPeerLanPort != 0 ? wwPeerLanPort : srcPort;
    mc->newNodeInfo.aid = 0xFF;
    mc->newNodeInfo.hasPrivateAddresses = 0;  // as DirectMatch.cpp's FillHostNodeInfo
    mc->state = DWC::DWC_MATCH_STATE_CL_WAIT_RESV;
    OS::Report("DJ: worldwide: pid %u answered from %08x:%d, asking to join (it saw us at %08x:%d)\n", wwPeerPid, srcIp, srcPort,
               packet.ipA, packet.portA);
    DWC::DWCi_SendResvCommand(wwPeerPid, 0);
}

// Where to connect to whoever answered our reservation (DirectMatch.cpp's routing hook): the console the room server named, at the
// address its HELLO_ACK came from; a console behind our own public address (another guest of our home), at its home-network address;
// anybody else at the public address the room's list has
void Mgr::WorldwideRoute(DWC::MatchControl& mc) const {
    DWC::NodeInfo& node = mc.newNodeInfo;
    if (wwPeerPid != 0 && wwPeerSeen && node.pid == wwPeerPid) {
        node.publicIP = wwPeerIp;
        node.publicPort = wwPeerPort;
    } else if (mc.qr2IP != 0 && node.publicIP == mc.qr2IP && node.localIP != 0) {
        OS::Report("DJ: pid %u is in our home, connecting to %08x:%d\n", node.pid, node.localIP, node.localPort);
        node.publicIP = node.localIP;
        node.publicPort = node.localPort;
    }
}

// What TELL_ADDR tells that console to connect back to (DirectMatch.cpp's hooks), when it isn't our public address: the address the named
// console saw us at, or our home-network address for a console of our own home (WorldwideRoute may have put its home address in already)
bool Mgr::WorldwideTellAddress(const DWC::MatchControl& mc, u32& ip, u16& port) const {
    const DWC::NodeInfo& node = mc.newNodeInfo;
    if (wwPeerPid != 0 && wwPeerSeen && wwSeenIp != 0 && node.pid == wwPeerPid) {
        ip = wwSeenIp;
        port = wwSeenPort;
        return true;
    }
    if (node.localIP != 0 && lanIp != 0 && ((mc.qr2IP != 0 && node.publicIP == mc.qr2IP) || node.publicIP == node.localIP)) {
        ip = lanIp;
        port = localPort;
        return true;
    }
    return false;
}

// A match command (DirectTransport.cpp's SendMatchFrameDirect) for a console behind our own public address goes to its home-network
// address, which the room's list holds next to the public one (as the newcomer's own record does while it joins)
void Mgr::WorldwideHomeAddress(u32& ip, u16& port) const {
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc == nullptr || mc->qr2IP == 0 || ip != mc->qr2IP) return;
    const int count = mc->nodeCount < 32 ? mc->nodeCount : 32;
    for (int i = 0; i < count + 2; ++i) {
        const DWC::NodeInfo& node = i < count ? mc->nodes[i] : (i == count ? mc->newNodeInfo : mc->newClientInfo);
        if (node.publicIP != ip || node.publicPort != port || node.localIP == 0 || node.pid == static_cast<u32>(mc->profileID)) continue;
        ip = node.localIP;
        port = node.localPort;
        return;
    }
}

}  // namespace DirectJoin
}  // namespace Pulsar
