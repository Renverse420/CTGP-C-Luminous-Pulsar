#ifndef _PUL_UPDATECHECK_
#define _PUL_UPDATECHECK_
#include <kamek.hpp>

/*
"Beta 92 is available!": once per start of the game, the main menu tells the player that a newer beta is out, and what changed in it
(the window: MiscUI.cpp, the main menu's hooks).

Which beta is the newest comes from the room server (DirectJoin::GetTraversalServer; DirectJoinServer/djserver.py, "News"), to which the pack's
maker announces it (DirectJoinServer/announce.ps1). The announcement is signed, and the game only believes one that fits the public key in
UpdateKey.hpp: nobody else can put a message in front of the players, neither the server nor anybody between it and the game. The question
says nothing about the player or their version.
Which beta this is stands in the pack's Binaries/Version.txt: its number on the first line, its name on the second. make-beta-zip.ps1 writes it, as
the code is built before its beta has a number. Without that file nothing is asked.

The check runs in the background, on a thread of its own, from the moment the main menu first opens. It uses the game's network library as the game
does when it goes online (RKNet::Controller::MainLoop and ConnectToWFC), with memory from the same heap (the network's, 620 KB, there from the start
and empty while offline), and closes everything again. Only one of the two can have the library at a time: the check doesn't begin while the game is
online, and if the player goes online before it is over, the game's network thread first waits for it to stop. That is a tenth of a second in
the usual case, longer only while the console looks up the server's name.
Without a connection, a server or an answer nothing happens, and the next try is at the next start of the game. A check that had to stop
for the player to go online is tried again when the main menu is back.
*/
namespace Pulsar {
namespace Network {
class UpdateCheck {
public:
    //What the window has room for, as in djserver.py and announce.ps1
    static const u32 nameMax = 20;
    static const u32 textMax = 180; //5 lines, separated by \n

    static void Update(); //the main menu, every frame
    static bool HasNews(); //a newer beta is out and the player hasn't been told
    static void TakeNews(wchar_t* name, wchar_t* ownName, wchar_t* text); //for the window: nameMax + 1, nameMax + 1 and textMax + 1 characters; HasNews is false after it
    static void Stop(); //the game's network thread, before it starts the network: waits until the check has closed it
};
}//namespace Network
}//namespace Pulsar
#endif
