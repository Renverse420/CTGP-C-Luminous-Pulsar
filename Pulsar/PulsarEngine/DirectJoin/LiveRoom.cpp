#include <DirectJoin/DirectJoin.hpp>
#include <DirectJoin/JoinCode.hpp>
#include <DirectJoin/LastRoom.hpp>
#include <DirectJoin/FindRoom.hpp>
#include <DirectJoin/Net/IOSSocket.hpp>
#include <PulsarSystem.hpp>
#include <Settings/Settings.hpp>
#include <Network/RoomKey.hpp>
#include <Network/WorldwideRooms.hpp>
#include <Tracks/TrackUpdate.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/SELECT.hpp>
#include <MarioKartWii/RKSYS/RKSYSMgr.hpp>
#include <MarioKartWii/RKSYS/LicenseMgr.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/Race/Racedata.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <core/rvl/DWC/DWCMatch.hpp>
#include <core/rvl/OS/OS.hpp>
#include <include/c_string.h>
#include <MarioKartWii/RKNet/USER.hpp>

/*
A friend room of Direct Connection as the room server follows it (DirectJoin.hpp's LivePacket, DirectJoinServer/djrooms.py, which has the rules). A room code
stands for the address of the one who opened the room. When that one is gone and another console hosts it (Network/HostSwitch.cpp), the server still leads
there: by the code, and by the room's number, which those who were in it know. The room's host tells it every 3 seconds that it is the host; the first host as
well as any later one, so nothing has to be handed over when it vanishes.
A room server without djrooms.py passes over all of this: the host then goes on with the older REGISTER (DirectTransport.cpp), and only the first host's code works
*/

namespace Pulsar {
namespace DirectJoin {

static const u32 LIVE_MS = 3000;  // a host's ROOM
static const u32 LIVE_RETRY_MS = 2000;  // until the server takes it for the host
static const u32 LIVE_KNOWN_MS = 15000;  // after its last answer the older REGISTER goes out again
static const u32 FIND_MS = 2000;

static u32 NowMs() {
    const u32 now = static_cast<u32>(OS::TicksToMilliseconds(OS::GetTime()));
    return now != 0 ? now : 1;
}

u32 Mgr::GetRoomNumber() const {
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc != nullptr && mc->groupId != 0) return mc->groupId;
    return hostGroupId;
}

bool Mgr::IsLiveKnown() const { return liveAnswerMs != 0 && NowMs() - liveAnswerMs < LIVE_KNOWN_MS; }

static void CopyMiiName(wchar_t* dest, const wchar_t* name) {
    for (u32 i = 0; i < 10 && name[i] != 0; ++i) dest[i] = name[i];
}

// What the room plays: in the lobby what the host has set, in a Grand Prix what it began with (a new host keeps that, whatever its own settings say)
static u8 GetPlayedMode(bool isInLobby) {
    const Settings::Mgr& settings = Settings::Mgr::Get();
    if (isInLobby) {
        const bool hasTeams = settings.GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_RADIO_EXTENDEDTEAMS) == EXTENDEDTEAMS_ENABLED;
        const u8 mode = settings.GetHostLiveMode();
        return hasTeams && (mode == HOSTGAMEMODE_NORMAL || mode == HOSTGAMEMODE_BATTLE) ? mode | LiveInfo::MODE_TEAMS : mode;
    }
    const System* system = System::sInstance;
    u8 mode = HOSTGAMEMODE_NORMAL;
    if (system->IsContext(PULSAR_MODE_KO)) mode = HOSTGAMEMODE_KO;
    else if (system->IsContext(PULSAR_MODE_OTT)) mode = HOSTGAMEMODE_OTT;
    else if (Racedata::sInstance != nullptr && Racedata::sInstance->menusScenario.settings.gamemode == MODE_PRIVATE_BATTLE) mode = HOSTGAMEMODE_BATTLE;
    return system->IsContext(PULSAR_EXTENDEDTEAMS) && mode != HOSTGAMEMODE_KO ? mode | LiveInfo::MODE_TEAMS : mode;
}

static void FillLiveInfo(LiveInfo& info, const RKNet::Controller& controller) {
    const RKNet::ControllerSub& sub = controller.subs[controller.currentSub];
    memset(&info, 0, sizeof(info));
    info.consoles = static_cast<u8>(sub.connectionCount);
    info.players = static_cast<u8>(sub.playerCount);
    if (Raceinfo::sInstance != nullptr) info.place = LiveInfo::PLACE_RACE;
    else if (RKNet::SELECTHandler::sInstance != nullptr || !FindRoom::IsInLobby()) info.place = LiveInfo::PLACE_VOTE;  // (the character select and the loading, too)
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    if (info.place != LiveInfo::PLACE_LOBBY && sectionMgr != nullptr && sectionMgr->sectionParams != nullptr) {
        const s32 race = static_cast<s8>(sectionMgr->sectionParams->onlineParams.currentRaceNumber) + 1;
        info.race = race > 0 ? static_cast<u8>(race) : 1;  // (the first vote counts it up from -1)
        const u8 races = System::sInstance->netMgr.racesPerGP;
        info.races = races < 100 ? static_cast<u8>(races + 1) : 0;  // a knockout's is 0xFE: until one is left
    }
    info.mode = GetPlayedMode(info.place == LiveInfo::PLACE_LOBBY);
    info.flags = FindRoom::IsListed() ? 0 : LiveInfo::FLAG_HIDDEN;
    if (info.place == LiveInfo::PLACE_LOBBY && FindRoom::IsHostBusy()) info.flags |= LiveInfo::FLAG_BUSY;
    const RKNet::USERHandler* user = RKNet::USERHandler::sInstance;
    if (user != nullptr && user->isInitialized) {
        CopyMiiName(info.names[0], user->toSendPacket.rflPacket.rawMiis[0].miiName);
        if (sub.localPlayerCount > 1) CopyMiiName(info.names[1], user->toSendPacket.rflPacket.rawMiis[1].miiName);
    }
    const RKSYS::Mgr* save = RKSYS::Mgr::sInstance;
    if (save == nullptr || save->curLicenseId < 0 || save->curLicenseId >= 4) return;
    const RKSYS::LicenseMgr& license = save->licenses[save->curLicenseId];
    info.vr = license.vr.points;
    if (info.names[0][0] == 0) CopyMiiName(info.names[0], license.miiName);  // nobody else was in the room so far: no USER packets yet
}

void Mgr::SendLive(u8 type, u32 kickedIp, u32 kickedPid) {
    const s32 fd = GetGameSocket() != nullptr ? static_cast<s32>(GetGameSocket()->socket) : -1;
    const u32 serverIp = traversalIp;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (fd < 0 || serverIp == 0 || controller == nullptr) return;
    struct {
        LivePacket head;
        LiveInfo info;
    } message;
    LivePacket& head = message.head;
    memset(&head, 0, sizeof(head));
    head.magic = LIVE_MAGIC;
    head.version = LIVE_VERSION;
    head.type = type;
    head.roomKey = Network::HARD_CODED_ROOM_KEY;  // as the REGISTER and LOOKUP of its code; whether the tracks are the same is between the players
    head.pid = GetSavedProfileId();
    head.token = ServerToken();
    head.room = type == LivePacket::FIND ? findRoom : type == LivePacket::LEFT ? liveRoom : GetRoomNumber();
    head.ip = type == LivePacket::KICKED ? kickedIp : discoveredIp;  // for a server on our own network (as TraversalPacket's)
    head.port = localPort;
    head.lanPort = localPort;
    head.lanIp = lanIp;
    head.serial = kickedPid;
    if (type != LivePacket::FIND) {
        head.codeHi = static_cast<u32>(joinCode >> 32);
        head.codeLo = static_cast<u32>(joinCode);
    }
    if (head.room == 0) return;
    u32 size = sizeof(LivePacket);
    if (type == LivePacket::ROOM) {
        FillLiveInfo(message.info, *controller);
        size = sizeof(message);
    }
    Net::SendToRaw(fd, serverIp, traversalPort, &message, size);
}

// A message of its own about somebody who asks to come in: FindRoom.cpp
static void SendAbout(const Mgr& mgr, u8 type, u16 flags, u32 room, u32 serial, const LiveInfo* info) {
    const s32 fd = mgr.GetGameSocket() != nullptr ? static_cast<s32>(mgr.GetGameSocket()->socket) : -1;
    const u32 serverIp = mgr.traversalIp;
    if (fd < 0 || serverIp == 0 || room == 0) return;
    struct {
        LivePacket head;
        LiveInfo info;
    } message;
    memset(&message, 0, sizeof(message));
    LivePacket& head = message.head;
    head.magic = LIVE_MAGIC;
    head.version = LIVE_VERSION;
    head.type = type;
    head.flags = flags;
    head.roomKey = Network::HARD_CODED_ROOM_KEY;
    head.pid = Mgr::GetSavedProfileId();
    head.token = Mgr::ServerToken();
    head.room = room;
    head.ip = mgr.discoveredIp;  // for a server on our own network (as TraversalPacket's)
    head.port = mgr.localPort;
    head.serial = serial;
    if (info != nullptr) message.info = *info;
    Net::SendToRaw(fd, serverIp, mgr.traversalPort, &message, info != nullptr ? sizeof(message) : sizeof(LivePacket));
}

void Mgr::SendAsk(u32 listId, u32 serial, bool isTakenBack) {
    LiveInfo info;  // who asks: there are no USER packets yet, so the license's own
    memset(&info, 0, sizeof(info));
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    info.consoles = 1;
    info.players = sectionMgr != nullptr && sectionMgr->sectionParams->localPlayerCount == 2 ? 2 : 1;
    const RKSYS::Mgr* save = RKSYS::Mgr::sInstance;
    if (save != nullptr && save->curLicenseId >= 0 && save->curLicenseId < 4) {
        const RKSYS::LicenseMgr& license = save->licenses[save->curLicenseId];
        info.vr = license.vr.points;
        CopyMiiName(info.names[0], license.miiName);
    }
    SendAbout(*this, LivePacket::ASK, isTakenBack ? LivePacket::ASK_BACK : 0, listId, serial, &info);
}

void Mgr::SendAnswer(u32 asker, bool isYes) { SendAbout(*this, LivePacket::ANSWER, isYes ? LivePacket::ANSWER_YES : 0, GetRoomNumber(), asker, nullptr); }

// The worldwide rooms of everybody with the same tracks, as their hosts tell the server with STATUS and ROSTER (DirectWorldwide.cpp), or the friend rooms of everybody with this
// beta (whether their tracks are the same is between the players, as with a room code). The question is as long as its answer can be
void Mgr::AskList(u16 which) {
    const s32 fd = GetGameSocket() != nullptr ? static_cast<s32>(GetGameSocket()->socket) : -1;
    const u32 serverIp = traversalIp;
    if (fd < 0 || serverIp == 0) return;
    union {
        LivePacket head;
        u8 bytes[LivePacket::LIST_SIZE];
    } message;
    memset(&message, 0, sizeof(message));
    LivePacket& head = message.head;
    head.magic = LIVE_MAGIC;
    head.version = LIVE_VERSION;
    head.type = LivePacket::LIST;
    head.flags = which;
    head.roomKey = which == LivePacket::LIST_FRIENDS ? Network::HARD_CODED_ROOM_KEY : Tracks::GetRoomKey();
    head.pid = GetSavedProfileId();
    head.token = ServerToken();
    Net::SendToRaw(fd, serverIp, traversalPort, &message, sizeof(message));
}

void Mgr::OnLiveList(u32 srcIp, u16 srcPort, const LivePacket& packet, const u8* data, u32 size) {
    if (traversalIp == 0 || srcIp != traversalIp || srcPort != traversalPort) return;  // only our server
    if (packet.version != LIVE_VERSION || packet.token != ServerToken()) return;
    if (packet.type == LivePacket::ASKED) {
        if (size == sizeof(LiveInfo) && packet.roomKey == Network::HARD_CODED_ROOM_KEY && mode == MODE_HOST && stage == STAGE_IN_ROOM && packet.room == GetRoomNumber())
            FindRoom::OnAsked(packet, *reinterpret_cast<const LiveInfo*>(data));
        return;
    }
    if (packet.type != LivePacket::ROOMS) return;
    const bool isFriends = (packet.flags & LivePacket::LIST_FRIENDS) != 0;
    if (packet.roomKey != (isFriends ? Network::HARD_CODED_ROOM_KEY : Tracks::GetRoomKey())) return;
    Network::WorldwideRooms::OnList(data, size);
}

// Network thread, every pass: the room's host
void Mgr::LiveTick() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (mode != MODE_HOST || stage != STAGE_IN_ROOM || traversalIp == 0 || controller == nullptr || controller->roomType != RKNet::ROOMTYPE_FROOM_HOST) return;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    if (sub.localAid >= 12 || (sub.availableAids >> sub.localAid & 1) == 0) return;
    const u32 now = NowMs();
    if (sub.connectionCount == liveConsoles && liveNextMs != 0 && static_cast<s32>(now - liveNextMs) < 0) return;
    liveConsoles = sub.connectionCount;  // somebody came or left: said at once. Whether a host is alone decides who has the room (djrooms.py)
    liveRoom = GetRoomNumber();
    liveNextMs = now + (traversalRegistered ? LIVE_MS : LIVE_RETRY_MS);
    SendLive(LivePacket::ROOM);
}

// Menu thread, a player who looks for the room they were in: until its host answers
void Mgr::FindTick() {
    if (mode != MODE_GUEST || stage != STAGE_HELLO || hostSeen || traversalIp == 0 || findRoom == 0) return;
    const u32 now = NowMs();
    if (liveNextMs != 0 && static_cast<s32>(now - liveNextMs) < 0) return;
    liveNextMs = now + FIND_MS;
    SendLive(LivePacket::FIND);
}

// The room with this number, wherever its host is now
void Mgr::SetJoinRoom(u32 number) {
    findRoom = number;
    joinCode = 0;
    hostIp = 0;
    codeIp = 0;
    helloSent = false;
    hostFlags = 0;
    lateJoin = false;
    liveNextMs = 0;
    liveFind = LIVE_FIND_ASKED;
    if (stage == STAGE_HELLO) stageFrames = 0;
}

void Mgr::OnLivePacket(u32 srcIp, u16 srcPort, const LivePacket& packet) {
    if (traversalIp == 0 || srcIp != traversalIp || srcPort != traversalPort) return;  // only our server
    if (packet.version != LIVE_VERSION || packet.roomKey != Network::HARD_CODED_ROOM_KEY || packet.token != ServerToken()) return;
    const u32 now = NowMs();
    traversalAnswerMs = now;
    const bool isOurRoom = mode == MODE_HOST && stage == STAGE_IN_ROOM && packet.room == GetRoomNumber();
    const bool isSought = mode == MODE_GUEST && stage == STAGE_HELLO && findRoom != 0 && packet.room == findRoom;
    switch (packet.type) {
        case LivePacket::MINE: {
            if (!isOurRoom) return;
            if (liveAnswerMs == 0 || liveIsOthers) OS::Report("DJ: room server: this console hosts the room there\n");
            liveAnswerMs = now;
            liveIsOthers = false;
            traversalRegistered = true;
            traversalTaken = false;
            const u64 code = static_cast<u64>(packet.codeHi) << 32 | packet.codeLo;
            if (code != 0) {
                if (code != joinCode) OS::Report("DJ: room server: the room has another code now\n");
                joinCode = code;
            } else {  // the room's first host has another room with that code by now: one of our own
                joinCode = EncodeJoinCode(packet.ip, liveVariant++ & 7);
                liveNextMs = now;
            }
            break;
        }
        case LivePacket::OTHERS:
            if (!isOurRoom) return;
            if (!liveIsOthers) OS::Report("DJ: room server: another console hosts this room (%s)\n", (packet.flags & LivePacket::OTHERS_THERE) != 0 ? "it is there" : "or did");
            liveAnswerMs = now;
            liveIsOthers = (packet.flags & LivePacket::OTHERS_THERE) != 0;
            traversalRegistered = false;
            traversalTaken = true;
            break;
        case LivePacket::COMING:
            if (!isOurRoom) return;
            OS::Report("DJ: room server: somebody wants to come back, punching\n");
            PunchTo(packet.ip, packet.port);
            PunchTo(packet.lanIp, packet.lanPort);
            break;
        case LivePacket::THERE:
            if (!isSought) return;
            if (liveFind != LIVE_FIND_THERE) OS::Report("DJ: room server: the room's host is there\n");
            liveFind = LIVE_FIND_THERE;
            if (packet.lanIp != 0) {
                hostLanPort = packet.lanPort;
                hostPort = packet.lanPort;
                hostLanIp = packet.lanIp;
            }
            traversalHostPort = packet.port;
            traversalHostIp = packet.ip;  // last: Update reads the pair from the menu thread
            break;
        case LivePacket::WAIT:
        case LivePacket::COME:
        case LivePacket::NO:
            FindRoom::OnAnswer(packet);
            break;
        case LivePacket::NOWHERE:
            if (!isSought) return;
            liveFind = (packet.flags & LivePacket::NOWHERE_WAIT) != 0 ? LIVE_FIND_WAIT : LIVE_FIND_NOWHERE;
            break;
        default:
            break;
    }
}

}  // namespace DirectJoin
}  // namespace Pulsar
