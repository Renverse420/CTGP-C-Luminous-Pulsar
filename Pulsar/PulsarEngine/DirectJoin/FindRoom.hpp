#ifndef _PUL_FINDROOM_
#define _PUL_FINDROOM_
#include <kamek.hpp>
#include <Network/WorldwideRooms.hpp>
#include <MarioKartWii/UI/Page/Page.hpp>

namespace Pages {
class SELECTStageMgr;
}

namespace Pulsar {
namespace DirectJoin {

struct LivePacket;
struct LiveInfo;

/*
Direct Connection's "Find a Room" (since Beta 180): the friend rooms of everybody who hosts one right now, next to creating a room and joining one with its code. Whoever picks
a room from the list asks its host (DirectJoinServer/djrooms.py has the rules, and the list has no codes and no addresses):
- a room in its lobby: the host is asked at once, and the player waits for the answer;
- a room that isn't in its lobby: the player is in at once and watches, and the host is asked at the next voting screen. Whoever isn't allowed in is shown out there.
  The same for a player who still waits for the answer when the races begin.
No answer within a minute, or by the end of the vote, counts as no. Whoever the host doesn't want can't ask that room again for ten minutes, nor find it by its number.
A host is in the list unless the host settings say otherwise (SETTINGHOST_RADIO_LISTED).
Whoever watches is in the room already: their question is only about the one who is connected from the address that the server had it from. Nobody else is ever shown out.
Whoever gives up with B, or comes in with the room's code after all, takes the question back
*/
namespace FindRoom {

bool IsListed();

// ---- a player who looks for a room: all on the menu thread, but OnAnswer
void Tick();  // Mgr::Update, while no room is looked for yet
void WatchList();  // the list is on the screen
void Pick(const Network::WorldwideRooms::Room& room);
void Cancel();
void TakeBack();  // the player has given up: the host isn't asked any more
enum Answer { ANSWER_NONE, ANSWER_WAIT, ANSWER_COME, ANSWER_DENIED, ANSWER_GONE, ANSWER_SILENT, ANSWER_FULL, ANSWER_LATER, ANSWER_NO_SERVER };
Answer GetAnswer();
bool IsWatching();  // with ANSWER_COME: it is racing
u32 GetRoomNumber();  // with ANSWER_COME
const wchar_t* GetHostName();  // the picked room's
void OnAnswer(const LivePacket& packet);

// ---- the room's host
void OnAsked(const LivePacket& packet, const LiveInfo& info);  // network thread
void ForgetAskers();  // another room
void OnLobbyShown();  // its page comes up
void OnLobbyStart();  // the host has started the races from there
void OnTakenOver();  // network thread: this console hosts the room from now on
bool IsInLobby();  // any thread: the room is in its lobby
bool IsHostBusy();  // any thread: but another page is open there, so that no question can show up. The time for the answer stands still then
void UpdateLobby(Page& room, bool isFree);  // each frame of the lobby, on every console. isFree: no other page is on top of it, or about to be
void OnRoomEntered(bool isWatching);  // this console has found its way into a friend room: by Find a Room, to watch?
void OnVoteBegin();
void UpdateGuestLobby();
void UpdateVote(Pages::SELECTStageMgr& stage);  // each frame of a friend room's vote, on every console
void OnHostClick(u32 choice);  // the question's buttons: 0 yes
bool IsHostAsked();  // the question is on the screen

}  // namespace FindRoom
}  // namespace DirectJoin
}  // namespace Pulsar
#endif
