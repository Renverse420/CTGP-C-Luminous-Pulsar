#ifndef _PUL_UPDATECLIENT_
#define _PUL_UPDATECLIENT_
#include <kamek.hpp>

/*
"Beta 93 is available!": once per start of the game, the main menu tells the player that a newer beta is out and what changed in it, and can download it
(the window: UpdatePage). The license page's button asks as often as the player wants (LicensePage). This is the part that talks to the room server (DirectJoin::GetTraversalServer; DirectJoinServer/djserver.py, "News" and "Releases").

The pack's maker announces a beta and uploads its files with DirectJoinServer/announce.ps1. Both are signed, and the game only believes what fits the public key
in UpdateKey.hpp: nobody else can put a message in front of the players or a file into their game, neither the server nor anybody between it and the game. The
questions say nothing about the player. Which beta this is stands in the code itself (CodeVersion), in the update in use or in the pack's Binaries/Version.txt (its number, then
its name); make-beta-zip.ps1 writes the first and the last. Without any of them nothing is asked.

The check runs from the moment the main menu first opens, the download when the player wants it, both on a thread of their own. They use the game's network library
as the game does when it goes online (RKNet::Controller::MainLoop and ConnectToWFC), with memory from the same heap (the network's, 620 KB, there from the start and empty while
offline), and close everything again. Only one of the two can have the library at a time: nothing begins while the game is online, and if the player goes online before
the check is over, the game's network thread first waits for it to stop. That is a tenth of a second in the usual case, longer only while the console looks up the
server's name. Without a connection, a server or an answer nothing happens, and the next check is at the next start of the game; one that had to stop for the player to go
online is made when the main menu is back.

The download writes the files next to the ones in use (UpdateStorage) and checks each against its SHA-256 in the signed release. Only once all are there does it write the State, which
the loader reads at the next start. Whatever stops it before that leaves everything as it was, and the files that are complete needn't be downloaded again.
*/
namespace Pulsar {
namespace Update {
class Client {
public:
    //What the window has room for, as in djserver.py and announce.ps1
    static const u32 nameMax = 20;
    static const u32 textMax = 180; //5 lines, separated by \n

    struct News { //of the newest beta
        char name[nameMax + 1];
        char ownName[nameMax + 1]; //this one's
        char text[textMax + 1];
        u32 downloadSize; //0: this pack can't download it
    };

    //What changed in the betas between this one and the newest, newest first (djserver.py's PAST, since Beta 103): the window shows each on a page of
    //its own after the newest beta's. Only what the server still has, maxOlder at most; a server from before PAST gives none
    static const u32 maxOlder = 9;
    struct Note {
        char name[nameMax + 1];
        char text[textMax + 1];
    };
    static u32 GetOlderCount(); //that came with the news GetNews gives
    static const Note& GetOlder(u32 index); //0: the beta just before the newest one

    enum DownloadState {
        DOWNLOAD_NONE,
        DOWNLOAD_RUNNING,
        DOWNLOAD_DONE, //at the next start the loader uses it
        DOWNLOAD_NOANSWER,
        DOWNLOAD_NOSPACE, //or the storage can't be written to
        DOWNLOAD_STOPPED
    };

    enum Answer { //to a check
        ANSWER_NONE, //the server didn't say anything
        ANSWER_NEWEST, //this is the newest beta, or nothing is announced
        ANSWER_NEWER
    };

    static bool GetOwnName(wchar_t* name); //which beta this is, "Beta 94": nameMax characters at most. False if nothing says so
    static u32 GetOwnNumber(); //0 then

    static void Update(); //whoever waits for a thread of this, every frame: one that has ended gives its memory back
    static void CheckOnce(); //the main menu, every frame: asks once per start of the game
    static bool StartCheck(); //the license page's button: asks again, or joins the check that is under way
    static Answer GetAnswer(); //of the last check, once IsBusy is over
    static bool IsDownloaded(); //the newest beta, since the game started: it only has to be started again
    static const News* GetNews(); //nullptr unless a newer beta is out and the player hasn't been told
    static void SetNewsShown();

    static bool StartDownload(); //of the beta the news is about
    static void StopDownload(); //it takes a moment: then the state is DOWNLOAD_STOPPED
    static DownloadState GetDownload(u32& done, u32& total); //bytes
    static bool IsBusy(); //a thread of this is running

    static void Stop(); //the game's network thread, before it starts the network: waits until this has closed it
};
}//namespace Update
}//namespace Pulsar
#endif
