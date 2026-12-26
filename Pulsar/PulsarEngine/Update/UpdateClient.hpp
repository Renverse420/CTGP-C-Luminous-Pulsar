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

Since Beta 112:
- The files come over TCP (the server's port number, djserver.py's "Files over TCP"): a UDP part costs the game as much as 32 KB over TCP does, so the download is as fast as the
  network and the storage take, ten times and more. Where no connection comes about (an older server, a firewall), the parts come over UDP as before, also for the rest of a file
  whose connection broke.
- A file that was cut off goes on where it ended (its start is hashed again), also after the game was turned off.
- The check also reads the release's list: the window says what this pack still needs and about how long that takes (the last download's speed, kept in Speed.pul).
- A release's files say from which beta on they are as they are (announce.ps1's Since): the pack of that beta or a newer one has them on its disc, and they aren't downloaded.
- Longer notes (an announcement of format 2: 20 lines, shown 5 at a time) and a link, whose QR code the window shows for a beta that can't be downloaded in the game.

Since Beta 159 the check also asks for the newest track update (Tracks/TrackUpdate.hpp), and the download brings it, with a newer beta or alone. Its notes come after the beta's.
*/
namespace Pulsar {
namespace Update {
class Client {
public:
    //What the window has room for, as in djserver.py and announce.ps1
    static const u32 nameMax = 20;
    static const u32 textMax = 180; //format 1: 5 lines, separated by \n
    static const u32 longTextMax = 600; //format 2: 20 lines
    static const u32 pageLines = 5; //the window shows that many at a time
    static const u32 linkMax = 100;

    struct News { //of the newest beta
        char name[nameMax + 1];
        char ownName[nameMax + 1]; //this one's
        char text[longTextMax + 1];
        char link[linkMax + 1]; //"": none
        u32 downloadSize; //0: this pack can't download it; else the release's bytes for this disc
        u32 neededSize; //what this pack still needs of it: without what its disc has and what is stored already
        u32 seconds; //about how long that takes, 0: not known
        bool isInstall; //the launcher puts it into the pack's folder after the restart (UpdateInstall.hpp); else it runs on top of the pack
        bool isTracksOnly; //there is no newer beta: name and text are the track update's, ownName is the one there is, or this beta
        //the track update that comes with the download, "" without one; its bytes and seconds are in the ones above
        char tracksName[nameMax + 1];
        u32 betaNeeded; //of neededSize, without the track update's
    };

    //What changed in the betas between this one and the newest, newest first (djserver.py's PAST, since Beta 103): the window shows each on a page of
    //its own after the newest beta's. Only what the server still has, maxOlder at most; a server from before PAST gives none
    static const u32 maxOlder = 9;
    struct OlderNote {
        const char* name;
        const char* text;
    };
    static u32 GetOlderCount(); //that came with the news GetNews gives
    static OlderNote GetOlder(u32 index); //0: the beta just before the newest one; "" twice past the count. Good until the next check has ended

    //The newest track update alone, for a player who goes online: everybody there needs the same tracks. False: this one's are the newest, or nobody has said otherwise, or
    //this pack can't download it, or it was downloaded once and didn't start here
    static bool IsAnswerOld(); //the last check was a while ago, or there was none: before the player goes online it is worth another question
    static bool NeedsTracks();
    static void GetTracksNews(News& news); //as GetNews's, for it alone, without its text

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

    static bool StartDownload(bool isTracksOnly = false); //of the beta the news is about and its track update, or of the track update alone (with the beta, if it needs that)
    static void StopDownload(); //it takes a moment: then the state is DOWNLOAD_STOPPED
    static DownloadState GetDownload(u32& done, u32& total); //bytes
    static u32 GetSecondsLeft(); //of the download that runs, from its speed so far; 0: not known yet
    static bool GetSpace(u32& neededKb, u32& freeKb); //after DOWNLOAD_NOSPACE: true if it was the SD card that is too full, with how much it takes and has
    static bool IsBusy(); //a thread of this is running

    static void Stop(); //the game's network thread, before it starts the network: waits until this has closed it
};
}//namespace Update
}//namespace Pulsar
#endif
