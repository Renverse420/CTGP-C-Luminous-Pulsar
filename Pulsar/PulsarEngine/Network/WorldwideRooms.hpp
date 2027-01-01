#ifndef _PUL_WORLDWIDEROOMS_
#define _PUL_WORLDWIDEROOMS_
#include <kamek.hpp>

namespace Pulsar {
namespace Network {

/*
The worldwide rooms as they are right now, for the menus (since Beta 179): how many people play each mode (the page where it is picked), the rooms themselves, and the
way into one that the player has picked (UI/RoomList.hpp). The idea of showing the count and of filtering the game's own list is Retro Rewind's.

Retro WFC: the list that the game's matching asks for its opponents (ServerList.hpp), asked once more for all modes together. A room's host adds a key of the pack's to what
the game says there: how many players, what they do, its own VR and name, which everybody in the room sees as well.
Direct Connection: the room server's list (LIST and ROOMS in DirectJoinServer/djrooms.py), made of what the rooms' hosts tell it anyway. The friend rooms for "Find a Room"
come the same way, as a kind of their own.

A picked room is a search like any other, but for this room only: it is joined as soon as it can take somebody, and until then the search goes on. Meanwhile nobody else who
looks for opponents finds this console. If the room ends before that, the search becomes the usual one
*/
namespace WorldwideRooms {

enum Kind { KIND_VS, KIND_BATTLE, KIND_OTT, KIND_FRIEND, KIND_COUNT, KIND_NONE = KIND_COUNT };  // FRIEND: Direct Connection's "Find a Room" (DirectJoin/FindRoom.hpp)
enum Place { PLACE_OPEN, PLACE_VOTE, PLACE_RACE };

struct Room {
    u32 id;  // Retro WFC: its number; Direct Connection: the room server's own for it, good for nothing else
    u32 rating;  // the host's, 0: not known
    u8 kind;
    u8 players;
    u8 consoles;
    u8 place;
    bool isClosed;  // for the moment: they vote, or their race is about to begin
    bool isFull;
    u8 race, races, mode;  // a friend room's: which race it is at (0: in the lobby), of how many (0: not fixed), and what it plays (LiveInfo's)
    bool IsVoting() const { return this->place == PLACE_VOTE || (this->isClosed && this->place != PLACE_RACE); }
    wchar_t name[11];  // the host's, empty: not known
};
static const u32 MAX_ROOMS = 40;

// Menu thread
void Watch();  // every frame that somebody looks: then the list is asked for again every few seconds
void Forget();  // what is known is from another session
u32 GetAnswer();  // the number of the last answer, 0: none yet, or none for a while
u32 GetPlayers(Kind kind);
u32 GetRoomCount(Kind kind);
u32 GetRooms(Kind kind, Room* rooms, u32 max);  // the one with the most players first, full ones at the end
void SetMode(Kind kind);  // the one the player has picked
Kind GetMode();

void Pick(const Room* room);  // before the search: this room only; nullptr: any, as always
bool GetPicked(Room& room);
enum Way { WAY_ANY, WAY_GOING, WAY_CLOSED, WAY_FULL, WAY_GONE, WAY_UNREACHABLE };  // the last two: it was picked, but is no more, or lets nobody in from here: the search goes on for any
Way GetWay();

// Network thread
void NetworkTick();
const char* OnSearch(const char* filter);  // Retro WFC: the game begins to search, with this filter
void OnList(const u8* data, u32 size);  // Direct Connection: the room server's ROOMS, behind its header
u32 GetWantedId();  // Direct Connection: for STATUS, 0: none
void OnWantedAnswer(bool isBusy, bool isFull, bool isGone);
void OnWantedFailed(bool isUnreachable);  // the way to its host came to nothing

}  // namespace WorldwideRooms
}  // namespace Network
}  // namespace Pulsar
#endif
