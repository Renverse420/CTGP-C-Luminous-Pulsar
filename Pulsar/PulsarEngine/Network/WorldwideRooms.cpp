#include <Network/WorldwideRooms.hpp>
#include <Network/ServerList.hpp>
#include <Network/Rating/PlayerRating.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/RKNet/SELECT.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/RKSYS/RKSYSMgr.hpp>
#include <MarioKartWii/RKSYS/LicenseMgr.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Section/SectionParams.hpp>
#include <core/rvl/DWC/DWCMatch.hpp>
#include <core/rvl/OS/OS.hpp>
#include <include/c_string.h>
#include <PulsarSystem.hpp>
#include <Update/UpdateStorage.hpp>
#include <Permanent.hpp>

// See WorldwideRooms.hpp

extern "C" {
extern char* DWCiAddFilter;  // 803862f8: DWC's own copy of the filter it searches with
void qr2_send_statechanged(void* qr2);
BOOL DWC_GetSuspendMatch();
}

namespace Pulsar {
namespace Network {
namespace WorldwideRooms {

static const u32 ASK_MS = 4000;
static const u32 WATCHED_MS = 1500;  // so long after the last Watch
static const u32 KNOWN_MS = 20000;
static const u32 WANTED_ASK_MS = 3000;
static const u32 WANTED_GONE_MS = 15000;  // a room whose host has just vanished has none for a moment
static const u32 WANTED_CLOSED_MS = 5000;  // a race's first seconds: closed, but not for long
static const u32 WANTED_UNREACHABLE = 3;  // tries: the two routers don't get along. At the 5th in a row DWC takes the console offline
static const u32 WANTED_REFUSED = 8;  // tries: its host is there, and lets others in first, or doesn't let this console in at all
static const u8 KEY_REGION = 100;  // the game's "rk"
static const u8 KEY_ROOM = 104;  // the pack's own; the game has 100 to 103

struct Answer {
    u32 number;
    u32 atMs;
    u16 players[KIND_COUNT];
    u32 count;
    Room rooms[MAX_ROOMS];
};
struct Block {
    Answer answers[2];  // the menus read one while the network thread fills the other
    char room[64];  // what KEY_ROOM says
};
static Permanent<Block> s_block;
static vu32 s_shown = 0;
static vu32 s_watchedMs = 0;
static u32 s_numbers = 0;
static u32 s_nextAskMs = 0;  // 0: at once (and never to be compared with the clock: on some days 0 is in its future)
static bool s_isAsking = false;

static Kind s_mode = KIND_VS;
static Room s_wanted;
static vu32 s_wantedId = 0;
static vu32 s_way = WAY_ANY;
static u32 s_wantedNextMs = 0;
static u32 s_wantedSeenMs = 0;
static bool s_isWantedAsked = false;
static bool s_wasWantedFound = false;
static bool s_isWantedOpen = false;
static u32 s_wantedClosedMs = 0;  // since when it has been closed, 0: it isn't
static u32 s_wantedGoneMs = 0;  // Direct Connection: since when the server doesn't have it
static u32 s_wantedTries = 0;
static u32 s_wantedUnreachable = 0;
static bool s_isTrying = false;
static char s_region[16];  // what "rk" says while a picked room is looked for, and after it
static char s_ownRegion[16];
static char s_anyFilter[112];

static u32 NowMs() {
    const u32 now = static_cast<u32>(OS::TicksToMilliseconds(OS::GetTime()));
    return now != 0 ? now : 1;
}
static bool IsPast(u32 now, u32 at) { return at == 0 || static_cast<s32>(now - at) >= 0; }

// The pack's number (PulsarSystem.cpp) is its region in the game's words, the next one is Online TT's
static u32 GetPackRegion() { return *reinterpret_cast<const u32*>(0x800017D0); }

static Kind GetKind(bool isBattle, u32 region) {
    if (region == GetPackRegion()) return isBattle ? KIND_BATTLE : KIND_VS;
    return region == GetPackRegion() + 1 && !isBattle ? KIND_OTT : KIND_NONE;
}

static Kind ReadRegion(const char* rk) {  // "vs_666"
    if (rk == nullptr || rk[0] == 0 || rk[1] == 0 || rk[2] != '_') return KIND_NONE;
    u32 region = 0;
    for (const char* c = rk + 3; *c != 0; ++c) {
        if (*c < '0' || *c > '9') return KIND_NONE;
        region = region * 10 + (*c - '0');
    }
    return GetKind(rk[0] == 'b', region);
}

// Which tracks this console plays with: consoles with others can't meet. 0: without a track update
static u32 GetTracks() {
    const u32 tracks = Update::Storage::GetTrackFingerprint();
    const u32 folded = (tracks ^ tracks >> 16) & 0xFFFF;
    return folded != 0 || tracks == 0 ? folded : 1;
}

static bool HasNoPlace(u32 players) {  // for everybody at this console
    const SectionMgr* mgr = SectionMgr::sInstance;
    return players + (mgr != nullptr && mgr->sectionParams != nullptr && mgr->sectionParams->localPlayerCount == 2 ? 2 : 1) > 12;
}

// ---------------------------------------------------------------------------------------------------------------------------------
// The menus' side
void Watch() { s_watchedMs = NowMs(); }

void Forget() {
    s_block->answers[0].number = 0;
    s_block->answers[1].number = 0;
}

static const Answer& GetShown() { return s_block->answers[s_shown]; }

u32 GetAnswer() {
    const Answer& answer = GetShown();
    return answer.number != 0 && NowMs() - answer.atMs < KNOWN_MS ? answer.number : 0;
}

u32 GetPlayers(Kind kind) { return GetShown().players[kind]; }

u32 GetRoomCount(Kind kind) {
    const Answer& answer = GetShown();
    u32 count = 0;
    for (u32 i = 0; i < answer.count; ++i) count += answer.rooms[i].kind == kind ? 1 : 0;
    return count;
}

// The list's order: the room with the most players first, and those that are full at the end
static bool IsBehind(const Room& room, const Room& other) {
    if (room.isFull != other.isFull) return room.isFull;
    return room.players != other.players ? room.players < other.players : room.id > other.id;
}

u32 GetRooms(Kind kind, Room* rooms, u32 max) {
    const Answer& answer = GetShown();
    u32 count = 0;
    for (u32 i = 0; i < answer.count && count < max; ++i) {
        if (answer.rooms[i].kind != kind) continue;
        Room room = answer.rooms[i];
        if (HasNoPlace(room.players)) room.isFull = true;
        u32 at = count++;
        for (; at > 0 && IsBehind(rooms[at - 1], room); --at) rooms[at] = rooms[at - 1];
        rooms[at] = room;
    }
    return count;
}

void SetMode(Kind kind) { s_mode = kind; }
Kind GetMode() { return s_mode; }

void Pick(const Room* room) {
    s_wantedId = 0;
    s_way = WAY_ANY;
    if (room == nullptr) return;
    s_wanted = *room;
    s_wantedNextMs = NowMs();
    s_wantedSeenMs = s_wantedNextMs;
    s_wasWantedFound = false;
    s_isWantedOpen = !room->isFull && !room->IsVoting();
    s_wantedClosedMs = 0;
    s_wantedGoneMs = 0;
    s_wantedTries = 0;
    s_wantedUnreachable = 0;
    s_isTrying = false;
    s_way = room->isFull ? WAY_FULL : room->IsVoting() ? WAY_CLOSED : WAY_GOING;
    s_wantedId = room->id;
}

bool GetPicked(Room& room) {
    if (s_wantedId == 0) return false;
    room = s_wanted;
    return true;
}

Way GetWay() { return static_cast<Way>(s_way); }

// ---------------------------------------------------------------------------------------------------------------------------------
// Retro WFC
static Answer& Begin() {
    Answer& answer = s_block->answers[s_shown ^ 1];
    answer.count = 0;
    for (u32 i = 0; i < KIND_COUNT; ++i) answer.players[i] = 0;
    return answer;
}

static void Finish() {
    Answer& answer = s_block->answers[s_shown ^ 1];
    answer.atMs = NowMs();
    answer.number = ++s_numbers;
    s_shown ^= 1;
}

static u32 ReadHex(const char* text, u32 digits) {
    u32 value = 0;
    for (u32 i = 0; i < digits; ++i) {
        const char c = text[i];
        value = value << 4 | (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 0);
    }
    return value;
}

// KEY_ROOM: "1", players and place (2 digits each), the tracks (4), the rating (8), the host's name (10 characters of 4)
static const u32 ROOM_TEXT_HEAD = 1 + 2 + 2 + 4 + 8;
static const u32 ROOM_TEXT_LENGTH = ROOM_TEXT_HEAD + 40;

static u32 ReadPlayers(void* entry) {  // what the host says, if it can be: a console can have two, which only the host knows
    const u32 consoles = ServerList::GetInt(entry, "numplayers") + 1;
    const char* text = ServerList::GetString(entry, "lum");
    if (text[0] != '1' || strlen(text) != ROOM_TEXT_LENGTH) return consoles;
    const u32 said = ReadHex(text + 1, 2);
    return said >= consoles && said <= 12 ? said : consoles;
}

static bool HasOtherTracks(void* entry) {  // (a host with an older beta doesn't say)
    const char* text = ServerList::GetString(entry, "lum");
    return text[0] == '1' && strlen(text) == ROOM_TEXT_LENGTH && ReadHex(text + 5, 4) != GetTracks();
}

static void ReadEntry(void* entry) {  // the list's answer, console by console; nullptr before the first
    static Answer* answer;
    if (entry == nullptr) {
        answer = &Begin();
        return;
    }
    const Kind kind = ReadRegion(ServerList::GetString(entry, "rk"));
    if (kind == KIND_NONE || HasOtherTracks(entry)) return;
    const u32 others = ServerList::GetInt(entry, "numplayers");
    if (ServerList::GetInt(entry, "dwc_hoststate") != 2) {
        if (others == 0) ++answer->players[kind];  // looks for opponents, alone
        return;
    }
    const u32 id = ServerList::GetInt(entry, "dwc_groupid");
    if (id == 0 || others > 11) return;
    const u32 players = ReadPlayers(entry);
    Room room;
    memset(&room, 0, sizeof(room));
    room.id = id;
    room.kind = kind;
    room.consoles = static_cast<u8>(others + 1);
    room.isClosed = ServerList::GetInt(entry, "dwc_suspend") != 0;
    room.isFull = others >= 11;
    room.place = room.isClosed ? PLACE_VOTE : others != 0 ? PLACE_RACE : PLACE_OPEN;
    const char* text = ServerList::GetString(entry, "lum");
    if (text[0] == '1' && strlen(text) == ROOM_TEXT_LENGTH) {
        const u32 place = ReadHex(text + 3, 2);
        if (place <= PLACE_RACE) room.place = static_cast<u8>(place);
        room.rating = ReadHex(text + 9, 8);
        if (room.rating > 1000000) room.rating = 0;
        for (u32 i = 0; i < 10; ++i) {
            const u32 c = ReadHex(text + ROOM_TEXT_HEAD + i * 4, 4);
            if (c == 0) break;
            room.name[i] = c < 0x20 || c == 0xFFFF ? L' ' : static_cast<wchar_t>(c);  // no line breaks, and nothing that the game's texts take for a command
        }
    }
    room.players = static_cast<u8>(players);
    for (u32 i = 0; i < answer->count; ++i) {
        Room& other = answer->rooms[i];
        if (other.id != id || other.kind != kind) continue;
        if (room.consoles >= other.consoles) return;  // a host who vanished is in the list for another minute, next to the room's new one, who has a console less
        answer->players[kind] -= other.players;
        answer->players[kind] += players;
        other = room;
        return;
    }
    answer->players[kind] += players;
    if (answer->count < MAX_ROOMS) answer->rooms[answer->count++] = room;
}

static bool IsPublicRoom(const RKNet::Controller& controller) {
    return controller.roomType >= RKNet::ROOMTYPE_VS_WW && controller.roomType <= RKNet::ROOMTYPE_BT_REGIONAL;
}

/*What this console says of its room, if it hosts one. DWC tells the server how things are as players come and go, and every minute; but not when the room closes for a vote
or opens again, so until Beta 178 an open room could be a minute without being found. Now the host tells it then as well. The library lets one message out every 10 seconds, and
keeps the next one until it may go: so none is wasted on a race's first seconds, when the room is about to open*/
static void Publish(const RKNet::Controller& controller, DWC::MatchControl& mc) {
    const RKNet::ControllerSub& sub = controller.subs[controller.currentSub];
    const bool isBattle = controller.roomType == RKNet::ROOMTYPE_BT_WW || controller.roomType == RKNet::ROOMTYPE_BT_REGIONAL;
    const bool isClosed = DWC_GetSuspendMatch() != 0;
    const Raceinfo* race = Raceinfo::sInstance;
    const u32 place = race != nullptr && race->stage < RACESTAGE_FINISHED ? PLACE_RACE : isClosed || RKNet::SELECTHandler::sInstance != nullptr ? PLACE_VOTE : PLACE_OPEN;
    const u32 players = sub.playerCount != 0 && sub.playerCount <= 12 ? sub.playerCount : 1;
    const u32 rating = GetLicenseRating(isBattle);
    static u32 said = 0, saidRating = 0;
    const u32 now = players << 8 | place << 4 | (isClosed ? 1 : 0) | 0x10000;
    if (now == said && rating == saidRating && s_block->room[0] == '1') return;
    const bool isNews = now != said;
    said = now;
    saidRating = rating;
    wchar_t name[10];
    memset(name, 0, sizeof(name));
    const RKSYS::Mgr* save = RKSYS::Mgr::sInstance;
    if (save != nullptr && save->curLicenseId >= 0 && save->curLicenseId < 4) memcpy(name, save->licenses[save->curLicenseId].miiName, sizeof(name));
    char text[sizeof(s_block->room)];
    u32 length = snprintf(text, sizeof(text), "1%02x%02x%04x%08x", players, place, GetTracks(), rating);
    bool isOver = false;
    for (u32 i = 0; i < 10; ++i) {
        if (name[i] == 0) isOver = true;
        length += snprintf(text + length, sizeof(text) - length, "%04x", isOver ? 0 : name[i]);
    }
    memcpy(s_block->room, text, sizeof(text));
    const bool isHost = sub.connectionCount >= 2 && sub.hostAid == sub.localAid;
    if (isNews && isHost && !(place == PLACE_RACE && isClosed) && mc.qr2 != nullptr) qr2_send_statechanged(mc.qr2);
}

static void SetWay(bool isFull, bool isClosed) {
    const u32 now = NowMs();
    if (!isClosed || isFull) s_wantedClosedMs = 0;
    else if (s_wantedClosedMs == 0) s_wantedClosedMs = s_way == WAY_CLOSED ? now - WANTED_CLOSED_MS : now;
    s_way = isFull ? WAY_FULL : s_wantedClosedMs != 0 && now - s_wantedClosedMs >= WANTED_CLOSED_MS ? WAY_CLOSED : WAY_GOING;
}

static void GiveUpWanted(const char* why, Way way = WAY_GONE) {
    OS::Report("Worldwide rooms: the picked room %s, looking for any\n", why);
    s_wantedId = 0;
    s_way = way;
}

// The search with Retro WFC's list. DWC asks for hosts with a free place whose room isn't closed, every few seconds, and takes the first it finds: with the room's number in
// its filter it only finds this one. While it looks, whoever looks for opponents would find this console as well: not with another region than theirs
const char* OnSearch(const char* filter) {
    DWC::AddMatchKeyString(KEY_ROOM, "lum", s_block->room);
    if (s_block->room[0] == 0) s_block->room[0] = '0';
    if (s_wantedId == 0) return filter;
    static char text[112];
    const char* from = strchr(filter, '\'');
    const char* to = from != nullptr ? strchr(from + 1, '\'') : static_cast<const char*>(nullptr);
    const u32 length = to != nullptr ? to - from - 1 : 0;
    if (length == 0 || length + 2 > sizeof(s_region) || strlen(filter) >= sizeof(s_anyFilter)) {
        GiveUpWanted("can't be asked for");
        return filter;
    }
    memcpy(s_ownRegion, from + 1, length);
    s_ownRegion[length] = 0;
    snprintf(s_region, sizeof(s_region), "%sw", s_ownRegion);
    DWC::AddMatchKeyString(KEY_REGION, "rk", s_region);
    strcpy(s_anyFilter, filter);
    u32 at = snprintf(text, sizeof(text), "rk = '%s' and dwc_groupid = %u", s_ownRegion, s_wantedId);
    while (at < strlen(filter)) at += snprintf(text + at, sizeof(text) - at, " and dwc_mver = 90");  // at least as long: DWC's copy has to hold that one later (WantedTick)
    OS::Report("Worldwide rooms: looking for the picked room only\n");
    return text;
}

static void UseAnyFilter() {
    if (DWCiAddFilter != nullptr && s_anyFilter[0] != 0 && strlen(DWCiAddFilter) >= strlen(s_anyFilter)) strcpy(DWCiAddFilter, s_anyFilter);
}

static void ReadNothing(void* entry) {}

static void ReadWanted(void* entry) {
    if (entry == nullptr || ServerList::GetInt(entry, "dwc_groupid") != s_wantedId || ServerList::GetInt(entry, "dwc_hoststate") != 2) return;
    s_wasWantedFound = true;
    const bool isFull = HasNoPlace(ReadPlayers(entry)), isClosed = ServerList::GetInt(entry, "dwc_suspend") != 0;
    s_isWantedOpen = !isFull && !isClosed;
    SetWay(isFull, isClosed);
}

static void UseOwnRegion(bool isOwn) {  // what the others find: our region once we have a room
    if (s_region[0] == 0 || (strcmp(s_region, s_ownRegion) == 0) == isOwn) return;
    snprintf(s_region, sizeof(s_region), isOwn ? "%s" : "%sw", s_ownRegion);
}

// Whether it is being looked for right now
static bool WantedTick(const RKNet::Controller& controller, DWC::MatchControl& mc, u32 now) {
    const RKNet::ControllerSub& sub = controller.subs[controller.currentSub];
    const bool isSearching = mc.state == DWC::DWC_MATCH_STATE_CL_SEARCH_HOST && sub.connectionCount < 2;
    if (!isSearching) {
        UseOwnRegion(true);
        if (s_wantedId == 0) return false;
        if (sub.connectionCount >= 2) {  // in
            s_wantedId = 0;
            UseAnyFilter();  // should the room end at once, DWC goes on looking by itself
        } else if (mc.state >= DWC::DWC_MATCH_STATE_CL_WAIT_RESV && mc.state <= DWC::DWC_MATCH_STATE_CL_SYN) {
            s_isTrying = true;
        }
        return false;
    }
    if (s_wantedId == 0) return false;
    if (s_isTrying) {  // back from a try
        s_isTrying = false;
        if (s_isWantedOpen) ++s_wantedTries;
        if (mc.nnFailureCount >= WANTED_UNREACHABLE || s_wantedTries >= WANTED_REFUSED) {
            mc.nnFailureCount = 0;
            UseAnyFilter();
            GiveUpWanted("can't be joined", WAY_UNREACHABLE);
            UseOwnRegion(true);
            return false;
        }
    }
    UseOwnRegion(false);
    if (s_isWantedAsked) {
        const ServerList::State state = ServerList::Think(&ReadWanted);
        if (state == ServerList::STATE_ASKING) return true;
        s_isWantedAsked = false;
        s_wantedNextMs = now + WANTED_ASK_MS;
        if (state != ServerList::STATE_ANSWERED) {
            s_wantedSeenMs = now;  // no answer says nothing
        } else if (s_wasWantedFound) {
            s_wantedSeenMs = now;
            if (s_isWantedOpen) mc.sbUpdateTime = 0;  // DWC looks at once, not at the end of its pause
        } else if (now - s_wantedSeenMs > WANTED_GONE_MS) {
            UseAnyFilter();
            GiveUpWanted("is gone");
            UseOwnRegion(true);
        }
        return true;
    }
    if (!IsPast(now, s_wantedNextMs)) return true;
    char filter[96];
    snprintf(filter, sizeof(filter), "dwc_groupid = %u and dwc_hoststate = 2 and dwc_pid != %u", s_wantedId, static_cast<u32>(mc.profileID));
    s_wasWantedFound = false;
    s_isWantedAsked = ServerList::Ask(filter, &ReadWanted);
    s_wantedNextMs = now + WANTED_ASK_MS;
    return true;
}

static void ListTick(const DWC::MatchControl& mc, u32 now) {
    if (s_isAsking) {
        const ServerList::State state = ServerList::Think(&ReadEntry);
        if (state == ServerList::STATE_ASKING) return;
        s_isAsking = false;
        s_nextAskMs = now + ASK_MS;
        if (state == ServerList::STATE_ANSWERED) Finish();
        return;
    }
    if (!IsPast(now, s_nextAskMs) || now - s_watchedMs > WATCHED_MS) return;
    char filter[160];
    const u32 region = GetPackRegion();
    snprintf(filter, sizeof(filter), "dwc_mver = 90 and dwc_mtype = 0 and dwc_pid != %u and (rk = 'vs_%d' or rk = 'bt_%d' or rk = 'vs_%d')", static_cast<u32>(mc.profileID), region, region, region + 1);
    s_isAsking = ServerList::Ask(filter, &ReadEntry);
    s_nextAskMs = now + ASK_MS;
}

// ---------------------------------------------------------------------------------------------------------------------------------
// Direct Connection
struct Listing {
    u16 all, first, here, modes;
};
struct ListedMode {
    u32 pool, players;
};
struct ListedRoom {
    enum Flags { FLAG_CLOSED = 1, FLAG_FULL = 2 };
    u32 id, pool;
    u8 consoles, players, place, flags, race, races, mode, zero;
    u32 rating;
    wchar_t name[10];
};
size_assert(ListedRoom, 40);

static Kind ReadPool(u32 pool) { return GetKind((pool & 0xFFFF0000) == DirectJoin::WORLDWIDE_POOL_BATTLE_KIND, pool & 0xFFFF); }

void OnList(const u8* data, u32 size) {
    const Listing& listing = *reinterpret_cast<const Listing*>(data);
    if (size < sizeof(Listing) || size != sizeof(Listing) + listing.modes * sizeof(ListedMode) + listing.here * sizeof(ListedRoom)) return;
    Answer& answer = Begin();
    const ListedMode* modes = reinterpret_cast<const ListedMode*>(data + sizeof(Listing));
    for (u32 i = 0; i < listing.modes; ++i) {
        const Kind kind = ReadPool(modes[i].pool);
        if (kind != KIND_NONE) answer.players[kind] = modes[i].players < 0xFFFF ? static_cast<u16>(modes[i].players) : 0xFFFF;
    }
    const ListedRoom* rooms = reinterpret_cast<const ListedRoom*>(modes + listing.modes);
    for (u32 i = 0; i < listing.here && answer.count < MAX_ROOMS; ++i) {
        const ListedRoom& listed = rooms[i];
        const Kind kind = listed.pool == 0 ? KIND_FRIEND : ReadPool(listed.pool);
        if (kind == KIND_NONE || listed.id == 0) continue;
        if (kind == KIND_FRIEND) answer.players[kind] += listed.players;
        Room& room = answer.rooms[answer.count++];
        memset(&room, 0, sizeof(room));
        room.id = listed.id;
        room.rating = listed.rating;
        room.kind = kind;
        room.players = listed.players;
        room.consoles = listed.consoles;
        room.place = listed.place <= PLACE_RACE ? listed.place : static_cast<u8>(PLACE_OPEN);
        room.isClosed = (listed.flags & ListedRoom::FLAG_CLOSED) != 0;
        room.isFull = (listed.flags & ListedRoom::FLAG_FULL) != 0;
        room.race = listed.race;
        room.races = listed.races;
        room.mode = listed.mode;
        for (u32 c = 0; c < 10 && listed.name[c] != 0; ++c) room.name[c] = listed.name[c];
    }
    Finish();
}

u32 GetWantedId() { return s_wantedId; }

void OnWantedAnswer(bool isBusy, bool isFull, bool isGone) {
    if (s_wantedId == 0) return;
    const u32 now = NowMs();
    if (!isGone) {
        s_wantedGoneMs = 0;
        SetWay(isFull, isBusy);
    } else if (s_wantedGoneMs == 0) {
        s_wantedGoneMs = now;  // perhaps its host has just left, and the next one hasn't said a word yet
    } else if (now - s_wantedGoneMs > WANTED_GONE_MS) {
        GiveUpWanted("is gone");
    }
}

void OnWantedFailed(bool isUnreachable) {
    if (s_wantedId == 0) return;
    ++s_wantedTries;
    if (isUnreachable) ++s_wantedUnreachable;
    if (s_wantedUnreachable >= WANTED_UNREACHABLE || s_wantedTries >= WANTED_REFUSED) GiveUpWanted("can't be joined", WAY_UNREACHABLE);
}

// ---------------------------------------------------------------------------------------------------------------------------------
void NetworkTick() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (controller == nullptr || mc == nullptr) return;
    const u32 now = NowMs();
    if (DirectJoin::Mgr::IsActive()) {
        if (!DirectJoin::Mgr::IsWorldwide()) return;
        if (controller->subs[controller->currentSub].connectionCount >= 2) s_wantedId = 0;  // in
        if (!IsPast(now, s_nextAskMs) || now - s_watchedMs > WATCHED_MS) return;
        s_nextAskMs = now + ASK_MS;
        DirectJoin::Mgr::sInstance.AskList(DirectJoin::LivePacket::LIST_WORLDWIDE);
        return;
    }
    bool isWantedNow = false;
    if (IsPublicRoom(*controller)) {
        Publish(*controller, *mc);
        isWantedNow = WantedTick(*controller, *mc, now);
    }
    if (s_isWantedAsked && !isWantedNow) {  // found meanwhile, or given up: nobody needs that answer any more, but there is one request at a time
        ServerList::End();
        s_isWantedAsked = false;
    }
    if (!s_isWantedAsked) ListTick(*mc, now);
}

}  // namespace WorldwideRooms
}  // namespace Network
}  // namespace Pulsar
