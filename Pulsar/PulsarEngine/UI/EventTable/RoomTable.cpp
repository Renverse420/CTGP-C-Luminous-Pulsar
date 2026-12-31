#include <kamek.hpp>
#include <core/RK/RKSystem.hpp>
#include <core/rvl/OS/OS.hpp>
#include <core/rvl/OS/OSCache.hpp>
#include <core/egg/Thread.hpp>
#include <core/egg/mem/ExpHeap.hpp>
#include <core/nw4r/ut/Font.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Text/FontMgr.hpp>
#include <IO/IO.hpp>
#include <IO/NANDIO.hpp>
#include <IO/RiivoIO.hpp>
#include <IO/SDIO.hpp>
#include <PulsarSystem.hpp>
#include <UI/UI.hpp>
#include <UI/EventTable/RoomTable.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamSelect.hpp>
#include <include/c_wchar.h>
#include <include/c_string.h>
#include <Network/PacketExpansion.hpp> //last: it leaves 1-byte packing on
#pragma pack() //a Wii stops at a float that isn't aligned
struct PackingCheck { u8 a; float b; };
static_assert(sizeof(PackingCheck) == 8, "RoomTable: 1-byte packing is still on");

//small rather than fast: the code counts against what the mod may take at startup (boot-memory note), and none of this is in a race
#pragma optimize_for_size on

namespace Pulsar {
namespace UI {
namespace RoomTable {

#include <UI/EventTable/QRCode.inc>
#include <UI/EventTable/TablePicture.inc>

//---------------- the table ----------------

//A name the host changed, kept for the player's next tables in this room
struct Rename {
    RFL::CreateID createID;
    u8 aid;
    u8 hudSlot;
    wchar_t name[maxNameLength + 1]; //empty: this one is free
};

//What the host's changes need besides the table: it stays when a new table starts
struct Changes {
    u16 revision; //the last change's number
    u16 sent[12]; //guest aid has been sent the changes up to this one (WriteChange)
    u8 next[12]; //the table's player it is sent after those
    Rename renames[maxPlayers];
};

struct Memory {
    Table table;
    Changes changes;
};

//In the second memory (System::AllocPermanent), made by System::Init: static memory counts against what the code may take at startup
static Table* table = nullptr;
static Changes* changes = nullptr;

void CreateTable() {
    Memory* memory = static_cast<Memory*>(System::AllocPermanent(sizeof(Memory)));
    if(memory == nullptr) return;
    table = &memory->table;
    changes = &memory->changes;
}

const Table& Get() { return *table; }
bool HasTable() { return table != nullptr && table->gpCount > 0; }
bool IsPending() { return table != nullptr && table->isPending; }
void ClearPending() { if(table != nullptr) table->isPending = false; }

static void Reset() {
    const u32 number = table->tableNumber;
    memset(table, 0, sizeof(Table));
    table->tableNumber = number + 1;
}

static bool IsNoMii(const RFL::CreateID& id) {
    const u8* bytes = reinterpret_cast<const u8*>(&id);
    for(u32 i = 0; i < sizeof(RFL::CreateID); ++i) if(bytes[i] != 0) return false;
    return true;
}

//as the Event Table's records: a console's player slot, and the same Mii unless the game gave none
static bool IsSamePlayer(const Player& player, u8 aid, u8 hudSlot, const RFL::CreateID& createID) {
    if(player.aid != aid || player.hudSlot != hudSlot) return false;
    if(IsNoMii(player.createID) || IsNoMii(createID)) return true;
    return memcmp(&player.createID, &createID, sizeof(RFL::CreateID)) == 0;
}

static Rename* FindRename(const Player& player) {
    for(u32 i = 0; i < maxPlayers; ++i) {
        Rename& rename = changes->renames[i];
        if(rename.name[0] != 0 && IsSamePlayer(player, rename.aid, rename.hudSlot, rename.createID)) return &rename;
    }
    return nullptr;
}

void AddGP(const GPResult* results, u32 count, bool hasTeams, u32 groupId) {
    if(table == nullptr || count == 0) return;
    if(table->gpCount >= maxGPs) Reset(); //a 4th GP: a new table
    const u32 gp = table->gpCount;
    for(u32 i = 0; i < count; ++i) {
        const GPResult& result = results[i];
        Player* player = nullptr;
        for(u32 k = 0; k < table->playerCount; ++k) {
            if(IsSamePlayer(table->players[k], result.aid, result.hudSlot, result.createID)) {
                player = &table->players[k];
                break;
            }
        }
        if(player == nullptr) {
            if(table->playerCount >= maxPlayers) continue;
            player = &table->players[table->playerCount++];
            memset(player, 0, sizeof(Player));
            for(u32 g = 0; g < maxGPs; ++g) player->points[g] = notPlayed;
        }
        if(!IsNoMii(result.createID)) player->createID = result.createID;
        player->aid = result.aid;
        player->hudSlot = result.hudSlot;
        player->team = result.team;
        player->isLocal = result.isLocal;
        if((player->changes & changedName) == 0) { //the host's name for them stays, in a new table too
            if(result.name[0] != 0) {
                memcpy(player->name, result.name, sizeof(result.name));
                player->name[sizeof(result.name) / sizeof(wchar_t) - 1] = 0;
            }
            const Rename* rename = FindRename(*player);
            if(rename != nullptr) {
                memcpy(player->name, rename->name, sizeof(player->name));
                player->changes |= changedName;
                player->revision = 0; //the host numbers it when it sends it (WriteChange)
            }
        }
        if(result.hasMii) {
            player->mii = result.mii;
            player->hasMii = true;
        }
        player->points[gp] = result.total;
    }
    table->gpCount = gp + 1;
    table->hasTeams = hasTeams;
    table->groupId = groupId;
    table->isPending = true;
    table->gpTime = OS::GetTime();
    OS::Report("Pulsar: room table GP %d of %d, %d players\n", table->gpCount, maxGPs, table->playerCount);
}

void OnRoomEntered(u32 sectionId, u32 groupId) {
    if(table == nullptr) return;
    const bool isAfterRace = sectionId == SECTION_P1_WIFI_FROM_FROOM_RACE || sectionId == SECTION_P2_WIFI_FROM_FROOM_RACE;
    const bool isOtherGroup = groupId != 0 && table->groupId != 0 && groupId != table->groupId;
    OS::Report("Pulsar: room entered, section %x group %08x (table's %08x)%s\n", sectionId, groupId, table->groupId,
        !isAfterRace || isOtherGroup ? ", new table" : "");
    if(!isAfterRace || isOtherGroup) {
        Reset();
        memset(changes->renames, 0, sizeof(changes->renames));
    }
    for(u32 aid = 0; aid < 12; ++aid) { //every guest gets all the changes again: one may be another console now, or have missed some
        changes->sent[aid] = static_cast<u16>(changes->revision - 0x4000);
        changes->next[aid] = 0;
    }
}

u32 GetPlayerTotal(const Player& player) {
    u32 total = 0;
    for(u32 g = 0; g < maxGPs; ++g) if(player.points[g] > 0) total += player.points[g];
    return total;
}

u32 SortPlayers(u8* order) {
    if(table == nullptr) return 0;
    const u32 count = table->playerCount;
    for(u32 i = 0; i < count; ++i) {
        const u32 total = GetPlayerTotal(table->players[i]);
        u32 k = i;
        while(k > 0 && GetPlayerTotal(table->players[order[k - 1]]) < total) {
            order[k] = order[k - 1];
            --k;
        }
        order[k] = i;
    }
    return count;
}

//---------------- the host's changes ----------------

static void OnChange() {
    ++table->changeCount;
    table->changeTime = OS::GetTime();
}

static u16 GetNextRevision() {
    if(++changes->revision == 0) ++changes->revision; //0 is no change
    return changes->revision;
}

//A name can have signs that only the game's fonts have (the keyboard's last sets; the PC launcher's Mii creator has them, too). The plain sign that comes nearest: for the table's link, and for its picture, which is
//drawn with the game's main font alone, from 0xF000 on (those are in other fonts, and here only signs that the main one has). Any other letter stays
static wchar_t GetPlainSign(wchar_t letter) {
    struct Range { u16 first; u16 count; const u16* signs; }; //nullptr: a square
    static const u16 digits[] ={ '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', ':', ',', '/', '-', '+' };
    static const u16 pixels[] ={ 'A', 'B', 'X', 'Y', 'L', 'R', '+', 'o', 0x263A, 0x2639, 0x2639, 0x263A, 0x2600, 0x2601, 0x2602, 0x2603, //clock, faces, sun, cloud, umbrella, snowman
        '!', '?', 0x2709, 0x260E, '+', 0x2660, 0x2666, 0x2665, 0x2663, 0x2192, 0x2190, 0x2191, 0x2193 }; //letter, phone, the cards' four, arrows
    static const u16 buttons[] ={ '2', '2', ' ', ' ', 'A', 'A', ' ', ' ', 'a', 'a', ' ', ' ', 'A', 'A', ' ', ' ', ' ', 'B', ' ', '1', '+', ' ', ' ', '+' };
    static const u16 prizes[] ={ 0x2605, 0x2605, 0x2605, 0x25CE, 0x25CE, 0x25CE, 0x25CE, 0x25CF, '8', 'Y', 'Y', 'Y', 'W' }; //stars, wheels, coin, balloons, trophies, crown
    static const u16 ranks[] ={ 0x25CE, 0x25CE, 0x25CE, 0x25CE, 'A', 'B', 'C', 'D', 'E' };
    static const u16 cross[] ={ 0xD7 };
    static const u16 ends[] ={ 'e', 'r', 'e', 'e', '?' };
    static const u16 small[] ={ 'b' };
    static const u16 trigger[] ={ 'B' };
    static const u16 starts[] ={ 'S', 'S' };
    static const u16 unknown[] ={ '?' };
    static const Range ranges[] ={ { 0x2460, 15, digits }, { 0xE000, 29, pixels }, { 0xE028, 1, cross }, { 0xE067, 5, ends }, { 0xF030, 24, buttons }, { 0xF050, 1, small }, { 0xF058, 1, trigger }, { 0xF05E, 2, starts },
        { 0xF061, 13, prizes }, { 0xF074, 9, ranks }, { 0xF103, 45, nullptr }, { 0xF000, 1, unknown }, { 0xF100, 1, unknown } };
    const u32 c = static_cast<u16>(letter);
    for(u32 i = 0; i < sizeof(ranges) / sizeof(ranges[0]); ++i) {
        const Range& range = ranges[i];
        if(c >= range.first && c < static_cast<u32>(range.first + range.count)) return range.signs == nullptr ? 0x25A0 : range.signs[c - range.first];
    }
    return letter;
}

//The player's name from now on, in this room's next tables too. No control characters: a message's escapes are some
static bool TakeName(Player& player, const wchar_t* name) {
    wchar_t taken[maxNameLength + 1];
    memset(taken, 0, sizeof(taken));
    u32 length = 0;
    for(u32 i = 0; i < maxNameLength && name[i] != 0; ++i) if(static_cast<u16>(name[i]) >= 0x20) taken[length++] = name[i];
    if(length == 0) return false;
    const bool isOther = memcmp(player.name, taken, sizeof(taken)) != 0;
    memcpy(player.name, taken, sizeof(taken));
    player.changes |= changedName;

    Rename* rename = FindRename(player);
    for(u32 i = 0; i < maxPlayers && rename == nullptr; ++i) if(changes->renames[i].name[0] == 0) rename = &changes->renames[i];
    if(rename == nullptr) { //24 names in one room: the oldest goes
        memmove(&changes->renames[0], &changes->renames[1], sizeof(Rename) * (maxPlayers - 1));
        rename = &changes->renames[maxPlayers - 1];
    }
    rename->createID = player.createID;
    rename->aid = player.aid;
    rename->hudSlot = player.hudSlot;
    memcpy(rename->name, taken, sizeof(taken));
    return isOther;
}

void SetName(u32 idx, const wchar_t* name) {
    if(table == nullptr || idx >= table->playerCount) return;
    Player& player = table->players[idx];
    u32 same = 0;
    while(same < maxNameLength && name[same] != 0 && name[same] == player.name[same]) ++same;
    if(name[same] == player.name[same]) return; //the same name
    if(!TakeName(player, name)) return;
    player.revision = GetNextRevision();
    OnChange();
}

void SetPoints(u32 idx, u32 gp, u32 points) {
    if(table == nullptr || idx >= table->playerCount || gp >= table->gpCount || points > maxPoints) return;
    Player& player = table->players[idx];
    if(player.points[gp] == static_cast<s16>(points)) return;
    player.points[gp] = points;
    player.changes |= 1 << gp;
    player.revision = GetNextRevision();
    OnChange();
}

static u16 Hash(const u8* bytes, u32 length) {
    u32 hash = 0x5A17;
    for(u32 i = 0; i < length; ++i) hash = hash * 31 + bytes[i];
    return static_cast<u16>(hash ^ hash >> 16);
}

static u16 GetMiiHash(const RFL::CreateID& id) { //0: no Mii
    if(IsNoMii(id)) return 0;
    const u16 hash = Hash(reinterpret_cast<const u8*>(&id), sizeof(RFL::CreateID));
    return hash != 0 ? hash : 1;
}

static u16 GetChecksum(const Network::PulROOMTable& row) { //of what comes after it
    const u8* start = reinterpret_cast<const u8*>(&row.revision);
    return Hash(start, sizeof(Network::PulROOMTable) - (start - reinterpret_cast<const u8*>(&row)));
}

//revisions go round after 65535
static bool IsAfter(u16 revision, u16 other) { return static_cast<s16>(static_cast<u16>(revision - other)) > 0; }

bool WriteChange(u8 aid, Network::PulROOMTable& dest) {
    if(table == nullptr || table->gpCount == 0 || aid >= 12) return false;
    Player* player = nullptr;
    for(u32 i = 0; i < table->playerCount; ++i) { //the oldest change this guest hasn't been sent
        Player& other = table->players[i];
        if(other.changes == 0) continue;
        if(other.revision == 0) other.revision = GetNextRevision(); //a new table's player, with the name from before
        if(IsAfter(other.revision, changes->sent[aid]) && (player == nullptr || IsAfter(player->revision, other.revision))) player = &other;
    }
    if(player != nullptr) changes->sent[aid] = player->revision;
    else for(u32 i = 0; i < table->playerCount && player == nullptr; ++i) { //all of them in turn: any packet can get lost
        const u32 idx = (changes->next[aid] + i) % table->playerCount;
        if(table->players[idx].changes == 0) continue;
        player = &table->players[idx];
        changes->next[aid] = idx + 1;
    }
    if(player == nullptr) return false;
    dest.gpCount = table->gpCount; //the rest of the packet is there already
    dest.place = player->aid << 4 | (player->hudSlot & 0xF);
    dest.changes = player->changes;
    dest.miiHash = GetMiiHash(player->createID);
    dest.revision = player->revision;
    for(u32 g = 0; g < maxGPs; ++g) dest.points[g] = player->points[g];
    for(u32 i = 0; i < maxNameLength; ++i) dest.name[i] = player->name[i];
    dest.checksum = GetChecksum(dest);
    return true;
}

//The GPs are counted from the last one: a console that came into the room later has fewer of them, or started its table at another one
void ReadChange(const Network::PulROOMTable& row) {
    if(table == nullptr || table->gpCount == 0) return;
    if(row.checksum != GetChecksum(row) || row.gpCount == 0 || row.gpCount > maxGPs) return;
    Player* player = nullptr;
    for(u32 i = 0; i < table->playerCount; ++i) { //console, slot and Mii; one of the two without a Mii if there is nobody closer
        Player& other = table->players[i];
        if(other.aid != row.place >> 4 || other.hudSlot != (row.place & 0xF)) continue;
        const u16 hash = GetMiiHash(other.createID);
        if(hash != row.miiHash && hash != 0 && row.miiHash != 0) continue;
        player = &other;
        if(hash == row.miiHash) break;
    }
    if(player == nullptr) return; //one who left before this console came
    if(player->revision != 0 && !IsAfter(row.revision, player->revision)) return;
    player->revision = row.revision;
    bool isChanged = false;
    const s32 shift = static_cast<s32>(table->gpCount) - row.gpCount;
    for(s32 g = 0; g < row.gpCount; ++g) {
        const s32 own = g + shift;
        const s16 points = row.points[g];
        if((row.changes & 1 << g) == 0 || own < 0 || points < 0 || points > maxPoints) continue;
        player->changes |= 1 << own;
        if(player->points[own] == points) continue;
        player->points[own] = points;
        isChanged = true;
    }
    if((row.changes & changedName) != 0) {
        wchar_t name[maxNameLength + 1];
        for(u32 i = 0; i < maxNameLength; ++i) name[i] = row.name[i];
        name[maxNameLength] = 0;
        if(TakeName(*player, name)) isChanged = true;
    }
    if(isChanged) OnChange();
}

//---------------- teams ----------------

struct TeamSums {
    u32 count;
    u8 order[TEAM_COUNT]; //the teams in play, best first
    s32 points[TEAM_COUNT][maxGPs];
    s32 totals[TEAM_COUNT];
};

//Each team's points per GP (its players', those who didn't play it count 0) and total
static void SumTeams(TeamSums& sums) {
    bool isInPlay[TEAM_COUNT];
    for(u32 t = 0; t < TEAM_COUNT; ++t) {
        isInPlay[t] = false;
        sums.totals[t] = 0;
        for(u32 g = 0; g < maxGPs; ++g) sums.points[t][g] = 0;
    }
    sums.count = 0;
    if(!table->hasTeams) return;
    for(u32 i = 0; i < table->playerCount; ++i) {
        const Player& player = table->players[i];
        if(player.team >= TEAM_COUNT) continue;
        isInPlay[player.team] = true;
        for(u32 g = 0; g < maxGPs; ++g) if(player.points[g] > 0) sums.points[player.team][g] += player.points[g];
        sums.totals[player.team] += GetPlayerTotal(player);
    }
    for(u32 t = 0; t < TEAM_COUNT; ++t) {
        if(!isInPlay[t]) continue;
        u32 k = sums.count++;
        while(k > 0 && sums.totals[sums.order[k - 1]] < sums.totals[t]) {
            sums.order[k] = sums.order[k - 1];
            --k;
        }
        sums.order[k] = t;
    }
}

//A BMG text without its escape sequences
static void CopyMsg(wchar_t* dest, u32 length, u32 bmgId, const wchar_t* fallback) {
    const wchar_t* msg = GetCustomMsg(bmgId);
    if(msg == nullptr) msg = fallback;
    u32 i = 0;
    for(; i + 1 < length && msg[i] != 0 && msg[i] != 0x1A; ++i) dest[i] = msg[i];
    dest[i] = 0;
}

void GetRankText(wchar_t* dest, u32 length, u32 rank) {
    if(rank >= 1 && rank <= 12) {
        CopyMsg(dest, length, BMG_EVENT_TABLE_RANK + rank - 1, L"-");
        return;
    }
    const u32 digit = rank < 20 ? 0 : rank % 10;
    swprintf(dest, length, L"%u%ls", rank, digit == 1 ? L"st" : digit == 2 ? L"nd" : digit == 3 ? L"rd" : L"th");
}

static void PointsText(wchar_t* dest, u32 length, s32 points) {
    if(points < 0) swprintf(dest, length, L"-");
    else swprintf(dest, length, L"%d", points);
}

//---------------- the picture ----------------

struct PictureJob { //its work memory (Picture::workSize) comes right after it
    Picture::Data data;
    const nw4r::ut::Font* font;
    char tables[IOS::ipcMaxPath];
    char folder[IOS::ipcMaxPath];
    char path[IOS::ipcMaxPath]; //the file; from the start for a GP whose picture is there already, which the new one takes the place of
    char baseName[16];
};
static const u32 changeDelay = 3000; //milliseconds after the host's last change: they often come one after the other

//All the picture's memory: a heap of its own in MEM2, made once at the game's start, when 55 MB are free there (Beta 154). Until then it
//came from the system heap, which has the least left of all when a room comes back after a GP. A menu's own heap won't do: the thread can
//still be drawing when the room goes on to the next race
static const u32 pictureTasks = 2;
static const u32 pictureStackSize = 0x4000;
static const u32 pictureJobSize = sizeof(PictureJob) + 31 & ~31;
static const u32 pictureThreadSize = sizeof(EGG::TaskThread) + sizeof(OS::Thread) + pictureStackSize
    + (sizeof(OS::Message) + sizeof(EGG::TaskThread::TJob)) * pictureTasks;
static_assert(sizeof(SDIO) >= sizeof(NANDIO) && sizeof(SDIO) >= sizeof(RiivoIO), "RoomTable: the picture's heap counts with the biggest file reader");
static const u32 pictureHeapSize = pictureJobSize + Picture::workSize + pictureThreadSize + sizeof(SDIO) + 0x400; //and what the heap and its 7 blocks need

static EGG::ExpHeap* pictureHeap = nullptr;
static PictureJob* job = nullptr; //this and the next two: made for the first picture, they stay for the others
static IO* pictureIO = nullptr;
static char picturePath[IOS::ipcMaxPath]; //the last picture's file, for the QR view's line
static EGG::TaskThread* pictureThread = nullptr;
static volatile u32 pictureState = PICTURE_NONE;
static IOType pictureIOType = IOType_ISO;

static void FillPicture(Picture::Data& data) {
    const u32 columns = table->gpCount;
    data.columns = columns;
    if(columns == 1) swprintf(data.title, 40, L"Room Table - GP 1");
    else swprintf(data.title, 40, L"Room Table - GP 1-%u", columns);
    for(u32 c = 0; c < maxGPs; ++c) swprintf(data.headers[c], 8, L"GP %u", c + 1);
    CopyMsg(data.totalHeader, 16, BMG_EVENT_TABLE_TOTAL, L"Total");

    u8 order[maxPlayers];
    const u32 count = SortPlayers(order);
    u32 rank = 0;
    for(u32 r = 0; r < count; ++r) {
        const Player& player = table->players[order[r]];
        Picture::Row& row = data.rows[r];
        const u32 total = GetPlayerTotal(player);
        if(r == 0 || total != GetPlayerTotal(table->players[order[r - 1]])) rank = r + 1;
        GetRankText(row.rank, 8, rank);
        u32 n = 0;
        for(; n < maxNameLength && player.name[n] != 0; ++n) row.name[n] = static_cast<u16>(player.name[n]) >= 0xF000 && static_cast<u16>(player.name[n]) < 0xF900 ? GetPlainSign(player.name[n]) : player.name[n];
        row.name[n] = 0;
        if(n == 0) swprintf(row.name, 16, L"Player");
        for(u32 c = 0; c < maxGPs; ++c) PointsText(row.cells[c], 8, player.points[c]);
        PointsText(row.total, 8, total);
        row.isLocal = player.isLocal;
        row.isTeam = false;
        row.hasColor = table->hasTeams && player.team < TEAM_COUNT;
        if(row.hasColor) ExtendedTeamSelect::GetTeamColor(static_cast<ExtendedTeamID>(player.team), row.color[0], row.color[1], row.color[2]);
    }
    data.playerRows = count;

    TeamSums sums;
    SumTeams(sums);
    const u32 teams = sums.count < 6 ? sums.count : 6;
    for(u32 k = 0; k < teams; ++k) {
        const u32 t = sums.order[k];
        Picture::Row& row = data.rows[count + k];
        if(k == 0 || sums.totals[t] != sums.totals[sums.order[k - 1]]) rank = k + 1;
        GetRankText(row.rank, 8, rank);
        CopyMsg(row.name, 16, BMG_EXTENDEDTEAMS_TEAM_NAME + t, L"Team");
        for(u32 c = 0; c < maxGPs; ++c) PointsText(row.cells[c], 8, c < columns ? sums.points[t][c] : -1);
        PointsText(row.total, 8, sums.totals[t]);
        row.isLocal = false;
        row.isTeam = true;
        row.hasColor = true;
        ExtendedTeamSelect::GetTeamColor(static_cast<ExtendedTeamID>(t), row.color[0], row.color[1], row.color[2]);
    }
    data.teamRows = teams;
}

//On the picture's own thread: the folders, a file name not taken yet ("22-51.png", then "22-51_2.png"...), the file. A changed table goes
//over its last picture instead: what is left of a longer one is filled up (PngWriter::End), as Riivolution's card and the NAND have no
//way to shorten a file that works for all of them
static void RunPicture(void* arg) {
    PictureJob& j = *static_cast<PictureJob*>(arg);
    IO& io = *pictureIO;
    io.CreateFolder(j.tables);
    io.CreateFolder(j.folder);
    bool isOpen = false;
    s32 oldSize = 0;
    if(j.path[0] != 0 && io.OpenFile(j.path, FILE_MODE_READ)) {
        oldSize = io.GetFileSize();
        io.Close();
        isOpen = io.OpenFile(j.path, FILE_MODE_WRITE);
    }
    for(u32 n = 1; n < 10 && !isOpen; ++n) {
        oldSize = 0;
        if(n == 1) snprintf(j.path, IOS::ipcMaxPath, "%s/%s.png", j.folder, j.baseName);
        else snprintf(j.path, IOS::ipcMaxPath, "%s/%s_%u.png", j.folder, j.baseName, n);
        const bool exists = io.OpenFile(j.path, FILE_MODE_READ);
        io.Close();
        if(exists) continue;
        isOpen = io.CreateAndOpen(j.path, FILE_MODE_WRITE);
        if(!isOpen) break;
    }
    const OS::Time start = OS::GetTime();
    const bool isSaved = isOpen && Picture::Save(j.data, *j.font, io, reinterpret_cast<u8*>(&j) + pictureJobSize, oldSize > 0 ? oldSize : 0);
    io.Close();
    OS::Report("Pulsar: room table picture %s: %s (%d ms)\n", j.path, isSaved ? "saved" : "NOT saved",
        OS::TicksToMilliseconds(OS::GetTime() - start));
    memcpy(picturePath, j.path, sizeof(picturePath));
    pictureState = isSaved ? PICTURE_SAVED : PICTURE_FAILED; //last: from here on the main thread may fill the job for the next one
}

void CreatePictureHeap(EGG::Heap* mem2) {
    pictureHeap = EGG::ExpHeap::Create(pictureHeapSize, mem2, 0);
    if(pictureHeap == nullptr) return;
    //zeros, as the system heap has them (System::CreateSystem): on a Wii there is what the last program left, and not every class made here
    //sets all of its fields
    const u32 size = pictureHeap->getAllocatableSize(0x20);
    void* block = pictureHeap->alloc(size, 0x20);
    if(block == nullptr) return;
    memset(block, 0, size);
    pictureHeap->free(block);
}

static bool MakePictureJob(IOType type) {
    if(pictureHeap == nullptr) return false;
    if(job == nullptr) job = EGG::Heap::alloc<PictureJob>(pictureJobSize + Picture::workSize, 0x20, pictureHeap);
    if(pictureIO == nullptr) {
        pictureIO = IO::CreateSeparate(type, pictureHeap, System::sInstance->taskThread);
        if(pictureIO != nullptr) pictureIO->Close(); //its file fields start set
    }
    if(pictureThread == nullptr) {
        //below the game's threads: it only runs while they wait (the screen's next frame, the disc, the network). Its stack comes from
        //the current heap whatever the heap given (the thread's constructor)
        const EGG::Heap* previous = pictureHeap->BecomeCurrentHeap();
        pictureThread = EGG::TaskThread::Create(pictureTasks, 28, pictureStackSize, pictureHeap);
        previous->BecomeCurrentHeap();
        if(pictureThread != nullptr) pictureThread->curTask = nullptr;
    }
    return job != nullptr && pictureIO != nullptr && pictureThread != nullptr;
}

static void SetPictureMade() {
    table->savedGPs = table->gpCount;
    table->savedChanges = table->changeCount;
}

void StartPicture(bool isNow) {
    if(table == nullptr || table->gpCount == 0) return;
    const bool isNewGP = table->savedGPs != table->gpCount;
    if(!isNewGP) {
        if(table->savedChanges == table->changeCount) return;
        if(!isNow && OS::TicksToMilliseconds(OS::GetTime() - table->changeTime) < changeDelay) return;
    }
    //the layouts' kart_kanji_font is the game's own; in the Korean game kart_font_korea, which it has in that one's place
    const nw4r::ut::Font* font = Text::FontMgr::sInstance != nullptr ? Text::FontMgr::sInstance->fonts[Text::KART_KANJI_FONT]
        : static_cast<Text::GameFont*>(nullptr);
    if(font == nullptr) return;
    const IO* mainIO = IO::sInstance;
    if(mainIO == nullptr || mainIO->type == IOType_ISO) { //an ISO without Riivolution, on a Wii: no SD card through Pulsar
        pictureState = PICTURE_NO_STORAGE;
        SetPictureMade();
        return;
    }
    if(pictureState == PICTURE_SAVING) return; //the last one is still being written: next time
    const bool isOver = !isNewGP && picturePath[0] != 0; //this GP's picture again
    if(!MakePictureJob(mainIO->type)) {
        pictureState = PICTURE_FAILED;
        SetPictureMade();
        return;
    }
    memset(job, 0, sizeof(PictureJob));
    pictureIOType = mainIO->type;
    FillPicture(job->data);
    job->font = font;
    OS::CalendarTime time;
    OS::TicksToCalendarTime(table->gpTime, &time); //the GP's: a picture made again has the same
    swprintf(job->data.date, 24, L"%04d-%02d-%02d  %02d:%02d", time.year, time.mon + 1, time.mday, time.hour, time.min);
    snprintf(job->tables, IOS::ipcMaxPath, "%s/Tables", System::sInstance->GetModFolder());
    snprintf(job->folder, IOS::ipcMaxPath, "%s/%04d-%02d-%02d", job->tables, time.year, time.mon + 1, time.mday);
    snprintf(job->baseName, 16, "%02d-%02d", time.hour, time.min);
    if(isOver) memcpy(job->path, picturePath, sizeof(job->path));
    else job->path[0] = 0;
    picturePath[0] = 0;
    SetPictureMade();
    pictureState = PICTURE_SAVING;
    if(!pictureThread->Request(&RunPicture, job, 0)) pictureState = PICTURE_FAILED;
}

PictureState GetPictureState() { return static_cast<PictureState>(pictureState); }

void GetPictureLocation(wchar_t* dest, u32 length) {
    if(picturePath[0] == 0) {
        dest[0] = 0;
        return;
    }
    const wchar_t* prefix = pictureIOType == IOType_RIIVO || pictureIOType == IOType_SD ? L"SD card: " : L"Dolphin: Wii/shared2/Pulsar";
    u32 n = 0;
    for(; n + 1 < length && prefix[n] != 0; ++n) dest[n] = prefix[n];
    for(const char* c = picturePath; n + 1 < length && *c != 0; ++c) dest[n++] = static_cast<u8>(*c);
    dest[n] = 0;
}

//---------------- the link ----------------

struct LinkWriter {
    char* dest;
    u32 size;
    u32 length;
    bool isFull;

    void Char(char c) {
        if(this->length + 1 >= this->size) {
            this->isFull = true;
            return;
        }
        this->dest[this->length++] = c;
    }
    void Raw(const char* s) { while(*s != 0) this->Char(*s++); }
    //one byte of the table's text, as a query string has it: letters and digits as they are, '+' for a space, %XX for the rest
    void Byte(u32 b) {
        static const char hex[] = "0123456789ABCDEF";
        if((b >= 'a' && b <= 'z') || (b >= 'A' && b <= 'Z') || (b >= '0' && b <= '9') || b == '-' || b == '_' || b == '.' || b == '~') {
            this->Char(static_cast<char>(b));
        }
        else if(b == ' ') this->Char('+');
        else {
            this->Char('%');
            this->Char(hex[b >> 4 & 0xF]);
            this->Char(hex[b & 0xF]);
        }
    }
    void Ascii(const char* s) { while(*s != 0) this->Byte(static_cast<u8>(*s++)); }
    void Number(s32 n) {
        char text[12];
        snprintf(text, 12, "%d", n);
        this->Ascii(text);
    }
    //UTF-8; a '#' first would be read as a setting, '[' and ']' as a flag
    void Name(const wchar_t* name, u32 max) {
        u32 written = 0;
        for(u32 i = 0; i < max && name[i] != 0; ++i) {
            u32 c = static_cast<u16>(GetPlainSign(name[i]));
            if(c < 0x20 || c == 0x1A) continue;
            if(c == '[') c = '(';
            else if(c == ']') c = ')';
            else if(c == '#' && written == 0) c = '_';
            if(c < 0x80) this->Byte(c);
            else if(c < 0x800) {
                this->Byte(0xC0 | c >> 6);
                this->Byte(0x80 | (c & 0x3F));
            }
            else {
                this->Byte(0xE0 | c >> 12);
                this->Byte(0x80 | (c >> 6 & 0x3F));
                this->Byte(0x80 | (c & 0x3F));
            }
            ++written;
        }
        if(written == 0) this->Ascii("Player");
    }
    void PlayerLine(const Player& player, u32 columns) {
        this->Name(player.name, maxNameLength);
        this->Byte(' ');
        for(u32 g = 0; g < columns; ++g) {
            if(g > 0) this->Byte('|');
            this->Number(player.points[g] > 0 ? player.points[g] : 0); //"-" isn't a score there
        }
        this->Byte('\n');
    }
};

u32 MakeLink(char* dest, u32 size) {
    if(table == nullptr || table->gpCount == 0 || size == 0) return 0;
    LinkWriter link;
    link.dest = dest;
    link.size = size;
    link.length = 0;
    link.isFull = false;
    link.Raw("https://gb.hlorenzi.com/table.png?data=");
    const u32 columns = table->gpCount;
    link.Ascii("#title Room Table GP 1");
    if(columns > 1) {
        link.Byte('-');
        link.Number(columns);
    }
    link.Byte('\n');
    u8 order[maxPlayers];
    const u32 count = SortPlayers(order);
    TeamSums sums;
    SumTeams(sums);
    if(sums.count > 0) {
        //a team's line ("Red - Team Red #ff0000"), then its players; players without a team at the end, as a team of their own
        for(u32 k = 0; k < sums.count; ++k) {
            const u32 t = sums.order[k];
            wchar_t name[16];
            CopyMsg(name, 16, BMG_EXTENDEDTEAMS_TEAM_NAME + t, L"Team");
            const wchar_t* tag = name;
            if(name[0] == 'T' && name[1] == 'e' && name[2] == 'a' && name[3] == 'm' && name[4] == ' ' && name[5] != 0) tag = name + 5;
            link.Name(tag, 15);
            link.Ascii(" - ");
            link.Name(name, 15);
            u8 r, g, b;
            ExtendedTeamSelect::GetTeamColor(static_cast<ExtendedTeamID>(t), r, g, b);
            char color[12];
            snprintf(color, 12, " #%02x%02x%02x", r, g, b);
            link.Ascii(color);
            link.Byte('\n');
            for(u32 i = 0; i < count; ++i) {
                const Player& player = table->players[order[i]];
                if(player.team == t) link.PlayerLine(player, columns);
            }
        }
        bool hasNoTeam = false;
        for(u32 i = 0; i < count; ++i) hasNoTeam |= table->players[order[i]].team >= TEAM_COUNT;
        if(hasNoTeam) {
            link.Ascii("X - No Team\n");
            for(u32 i = 0; i < count; ++i) {
                const Player& player = table->players[order[i]];
                if(player.team >= TEAM_COUNT) link.PlayerLine(player, columns);
            }
        }
    }
    else {
        link.Ascii("-\n"); //one team without a name: without a team's line the site makes teams of its own out of names that start alike
        for(u32 i = 0; i < count; ++i) link.PlayerLine(table->players[order[i]], columns);
    }
    if(link.isFull) return 0;
    dest[link.length] = 0;
    return link.length;
}

}//namespace RoomTable
}//namespace UI
}//namespace Pulsar
