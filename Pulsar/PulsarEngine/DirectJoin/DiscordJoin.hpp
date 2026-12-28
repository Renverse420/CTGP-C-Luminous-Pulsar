#ifndef _PUL_DIRECTJOIN_DISCORDJOIN_
#define _PUL_DIRECTJOIN_DISCORDJOIN_
#include <kamek.hpp>

/*
Discord's "Invite" and "Ask to Join" for Direct Join's friend rooms (2026-12-27), in the native version (WiiCompiled) only: Dolphin and a console have no such
call. The host's Discord offers its room as long as it is open and has a place left; a room code holds the host's address, so a guest's doesn't. Whoever
accepts has to be on the main menu (an invite waits until then) and goes online from there as by hand, with the notices, only that the code is there already
*/
namespace Pulsar {
namespace DirectJoin {

void UpdateDiscordInvite(); //every frame: what the host's Discord offers
bool TakeDiscordInvite(); //on the main menu: an invite was accepted, its code is kept for the connect screen
bool TakeInviteCode(u64& code); //the connect screen: that code, once
void DropInvite(); //the player goes online by hand: an invite they backed out of doesn't count any more

}//namespace DirectJoin
}//namespace Pulsar
#endif
