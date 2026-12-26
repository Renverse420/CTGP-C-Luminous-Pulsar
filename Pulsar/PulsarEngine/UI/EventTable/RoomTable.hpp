#ifndef _PUL_ROOMTABLE_
#define _PUL_ROOMTABLE_
#include <kamek.hpp>
#include <core/rvl/RFL/RFLTypes.hpp>
#include <core/rvl/OS/OS.hpp>

namespace EGG { class Heap; }
namespace Pulsar {
namespace Network { struct PulROOMTable; }
namespace UI {

/*
    The friend room's table of whole GPs (asked 2026-12-15: "make tables show in room after gp ends for up to 3 gps and if possible save
    the tables as an image on the sd card or dolphin shared2 folder", then "and if you can make it upload the image on a free image hosting
    site and anyone can get the table from a QR code").

    When a GP's last race is counted (EventTablePage::RecordRace), every player's GP total goes into a table of up to 3 GPs (a column each,
    as a 12 race mogi has them); a 4th GP starts a new table. Back in the room, the Event Table page opens over it in its room mode with
    that table (ExpFroom), and - / L / Z there opens it again. A new room (another group, or the room entered from the WFC menus) starts
    a new table.

    The picture: after each GP the table is drawn by the CPU, in the game's kart_kanji_font, into a PNG file, on a thread of its own
    with a low priority (it only runs while the game waits for the screen). With Riivolution on a Wii it goes on the SD card,
    /<pack folder>/Tables/<date>/<time>.png; on Dolphin in the NAND, Wii/shared2/Pulsar/<pack folder>/Tables/<date>/<time>.png (Pulsar's
    own IO, NANDIO's root).

    The QR code: neither the Wii's SSL (TLS 1.0) nor Dolphin's (TLS 1.1 at most, Core/IOS/Network/SSL.cpp) reaches today's image hosts,
    so nothing is uploaded: the code holds a gb.hlorenzi.com table link (the table maker MKW lounges use) with the names and points in
    it, and that site draws the table when the link is opened. Its format, checked 2026-12-15: "#title ..." line, "Tag - Name #rrggbb"
    team lines, "Name 12|15|9" player lines ('|' between GPs, '+' for a space, "-" is not a valid score: 0 instead).

    The host's changes (asked 2026-12-23: "make the host be able to modify the table after the gp ends in the room by allowing them to
    change the name of the players and the points ... then make sure the qr code updates as well"): the table's page on the host's
    console changes a name or a GP's points (SetName, SetPoints). Everything else is worked out from the table, so totals, places, teams,
    code and picture follow. The guests get the changed players one at a time in the host's ROOM packets (WriteChange, ReadChange;
    Network/PulROOM.cpp), again and again, so that a lost packet or a console that comes later doesn't matter. A changed name stays with
    its player until the room is left, in a new table too (AddGP), a changed score with its GP. The picture is drawn again over the last
    one (StartPicture).
*/
namespace RoomTable {

static const u32 maxGPs = 3;
static const u32 maxPlayers = 24; //everybody who played one of the table's GPs, those who left included
static const s16 notPlayed = -1;
static const s16 maxPoints = 999; //the most the host can give a player for a GP
static const u32 maxNameLength = 16; //the most letters the host can give a player's name; a Mii's has up to 10
static const u8 changedName = 1 << maxGPs; //Player::changes' bit for the name; bit g is GP g's points

struct Player {
    RFL::CreateID createID; //all 0 if the game gave none
    u8 aid;
    u8 hudSlot;
    u8 team; //Extended Teams' team in their last GP, TEAM_COUNT (15) for none
    bool isLocal;
    bool hasMii;
    u8 changes; //what the host changed of them
    u16 revision; //the number of the host's last change of them, 0 for none (or not numbered yet)
    s16 points[maxGPs]; //notPlayed for a GP they weren't in
    wchar_t name[maxNameLength + 1];
    RFL::StoreData mii; //their Mii's data, for the face (hasMii)
};

struct Table {
    u32 groupId; //the room's (RKNet ControllerSub::groupId) when its last GP ended
    u32 gpCount; //0 to maxGPs
    u32 tableNumber; //counts the tables, for the picture's job
    u32 playerCount;
    bool hasTeams;
    bool isPending; //a GP just ended: the room shows the table once it's back (ExpFroom)
    u8 padding[2];
    OS::Time gpTime; //when its last GP ended
    OS::Time changeTime; //when the host's last change came
    u32 changeCount; //the host's changes that came, to know when to show the table again
    u32 savedGPs; //the gpCount and the changeCount the picture was made for (StartPicture)
    u32 savedChanges;
    Player players[maxPlayers];
};

//one player's result of a GP, from the Event Table's records
struct GPResult {
    RFL::CreateID createID;
    u8 aid;
    u8 hudSlot;
    u8 team;
    bool isLocal;
    bool hasMii;
    u8 padding;
    s16 total;
    wchar_t name[11];
    RFL::StoreData mii;
};

const Table& Get();
bool HasTable();
//a GP ended (its last race counted): its results become the table's next column; the 4th GP starts a new table
void AddGP(const GPResult* results, u32 count, bool hasTeams, u32 groupId);
//ExpFroom::OnActivate: a room not left after a race, or another group, starts over
void OnRoomEntered(u32 sectionId, u32 groupId);
bool IsPending();
void ClearPending();
u32 GetPlayerTotal(const Player& player); //notPlayed GPs count 0

//The table's order: the players best first (ties keep the table's order); returns their count
u32 SortPlayers(u8* order);
void GetRankText(wchar_t* dest, u32 length, u32 rank); //"1st", "2nd"...

//The host's changes: player is the table's (not a place), gp counts from 0
void SetName(u32 player, const wchar_t* name);
void SetPoints(u32 player, u32 gp, u32 points);
//One changed player into guest aid's ROOM packet (all of it after the game's own part and liveGameMode, which has to be set before): a
//change it hasn't been sent first, else the next of all the changed ones; false if the host changed nothing. And what a guest does with it
bool WriteChange(u8 aid, Network::PulROOMTable& dest);
void ReadChange(const Network::PulROOMTable& row);

//The picture: once per ended GP, then again over the same file when the host changed something, some seconds after the last change or
//at once (isNow). Any frame may ask
enum PictureState {
    PICTURE_NONE,
    PICTURE_SAVING,
    PICTURE_SAVED,
    PICTURE_FAILED,
    PICTURE_NO_STORAGE //no Riivolution and no Dolphin: nowhere to write
};
void StartPicture(bool isNow);
PictureState GetPictureState();
//System::Init, once: the picture's memory, from the MEM2 heap that is there as long as the game runs
void CreatePictureHeap(EGG::Heap* mem2);
void CreateTable(); //once, by System::Init
//"SD: /LumRedux/Tables/2026-12-15/22-51.png" or "Dolphin: Wii/shared2/Pulsar/LumRedux/..."
void GetPictureLocation(wchar_t* dest, u32 length);

//The QR code: the gb.hlorenzi.com link of the table; its length, 0 if it doesn't fit
static const u32 linkSize = 2956; //what a QR code holds (2953 bytes in version 40) and the end's 0
u32 MakeLink(char* dest, u32 size);

//A QR code (byte mode, error correction L, versions 1 to 40) of text in work (workSize bytes, at least QRWorkSize); returns the side
//in modules, 0 if the text is too long. QRModule reads it
static const u32 QRWorkSize = 3917 * 2 + 3706 * 2 + 64;
u32 MakeQR(const char* text, u32 length, u8* work);
u32 QRSideFor(u32 length); //the side MakeQR gives for text that long, 0 if too long
bool QRModule(const u8* work, u32 side, u32 x, u32 y);

}//namespace RoomTable
}//namespace UI
}//namespace Pulsar
#endif
