#ifndef _PUL_SERVERLIST_
#define _PUL_SERVERLIST_
#include <kamek.hpp>

namespace Pulsar {
namespace Network {

/*
Retro WFC's list of the consoles that can be joined, asked for with the game's own server browser (GameSpy's ServerBrowser). The game's matching (DWC) has one that
it needs for itself; this is a second one, that lives as long as its question. The answer says of each console its profile id, the number of its room (DWC's group
id), how many others are in that room, whether it hosts it, and whether the room is closed right now. Not where it is: Retro WFC tells that only to a console
that gets a place in the room.
All of it on the network thread, one question at a time. The library's own way to its server stops that thread until the connection stands, which takes a minute when
there is none: this one waits a second and a half at most, and doesn't ask for the server's address again, which DWC's own lists have found since the login
*/
namespace ServerList {

struct Console {
    u32 pid;
    u32 room;
    u8 others;  // in the room, besides this one
    bool isHost;
    bool isClosed;
};
static const u32 MAX_CONSOLES = 24;

enum State {
    STATE_NONE,
    STATE_ASKING,
    STATE_ANSWERED,  // until the next Ask or End
    STATE_FAILED
};

// Who wants more than a Console says reads the answer itself: called for each console, and once before the first with nullptr. Only the answer to its own question, and with
// what the game and the pack say there besides DWC's own keys
typedef void (*Reader)(void* entry);
u32 GetInt(void* entry, const char* key);
const char* GetString(void* entry, const char* key);  // never nullptr

bool Ask(const char* filter, Reader reader = nullptr);  // in the words of DWC's own ("dwc_groupid = 5 and ..."); false: not possible right now
State Think(Reader reader = nullptr);  // each pass of the network's loop, as long as there is a question. NONE: the question is somebody else's by now
u32 GetCount();
const Console& Get(u32 index);
void End();

}  // namespace ServerList
}  // namespace Network
}  // namespace Pulsar
#endif
