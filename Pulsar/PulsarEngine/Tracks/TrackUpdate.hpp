#ifndef _PUL_TRACKUPDATE_
#define _PUL_TRACKUPDATE_
#include <types.hpp>
#include <Network/RSA.hpp>
#include <Network/SHA256.hpp>

/*
Track updates (since Beta 159): new race tracks and battle arenas, with their cups, names, icons, music and expert ghosts, without a new beta. The pack's project
managers publish them with a program of their own (the Track Tool), so that the pack's code, whose hash Retro WFC knows, stays as it is.

They are one line of their own: revision 0 is the tracks as Beta 159 brings them, then "Track Update 1", 2, 3... A pack's folder says in Binaries/Tracks.txt which one its
tracks are (nothing: 0). A newer one is downloaded like a beta (Update/UpdateClient) into a folder of its own next to the updates', and from the next start on the game gets its
files in place of the pack's and of a downloaded beta's (Update/UpdateStorage). What a revision has: every file that is different since revision 0, each with the revision that
brought it, so a pack whose folder has some of them already leaves those out.

What the server sends (DirectJoinServer/djtracks.py has the formats): a root signed with a project manager's key, and a list with that key's certificate, which the pack's own key
has signed. Only the files below are taken from one, never code (IsTrackPath).

Consoles only meet with the same tracks: Tracks.txt also has the track list's fingerprint, 0 for revision 0's, and the room key is sent and compared with it in it
(GetRoomKey). So the betas before this one, which know nothing of track updates, still meet this one as long as nobody has a track update
(but for battle worldwides on Retro WFC, where they send no room key).
*/
#define PUL_TRACKS_FOLDER "/LumRedux/Tracks" //as PUL_UPDATE_FOLDER (Update/UpdateState.hpp)

namespace Pulsar {
namespace Tracks {

static const u32 serverChannel = 0x129A; //the pack's track updates on the room server, as its pack number in every question (djtracks.py)
static const u32 firstBeta = 159; //the first one with track updates: a pack from before it has the tracks of revision 0, whatever is left over in its folder
static const char revisionFile[] = "/Binaries/Tracks.txt"; //line 1: the revision and the track list's fingerprint, then what changed in each (Update/Changelog)

//---------------- what the server has, big-endian, as the console ----------------

struct Certificate {
    static const u32 goodMagic = 0x4C555443; //'LUTC'
    u32 magic;
    u16 format; //1
    u16 zero0;
    u32 channel;
    u32 number;
    u32 created;
    u32 rights; //1: track updates
    u32 zero1[2];
    char name[32];
    RSAPublicKey key; //0x40
    u32 zero2[3];
    u8 signature[RSANUMBYTES]; //0x250, by the pack's own key
}; //0x350
size_assert(Certificate, 0x350);
static const u32 certificateSigned = sizeof(Certificate) - RSANUMBYTES;

struct Root { //its signature by the certificate's key follows
    static const u32 goodMagic = 0x4C555452; //'LUTR'
    u32 magic;
    u16 format; //1
    u16 zero0;
    u32 channel;
    u32 revision;
    u32 time;
    u32 oldest; //the oldest revision whose tracks the list can be put on
    u32 oldestBeta; //the oldest beta whose code can use these tracks
    u32 listSize;
    u8 listHash[SHA256_DIGEST_SIZE];
    char name[24]; //"Track Update 7"
    u32 fingerprint;
    u32 zero1[9];
};
size_assert(Root, 0x80);

struct ListFile {
    u8 sha256[SHA256_DIGEST_SIZE];
    u32 size;
    u32 since; //the revision that brought it: a pack whose folder has that one or a newer one has the file
    u8 kind; //1: a file, 2: gone
    u8 zero0;
    u16 zero1;
    char path[52]; //on the disc
};
size_assert(ListFile, 0x60);

struct List {
    static const u32 goodMagic = 0x4C55544C; //'LUTL'
    u32 magic;
    u16 format; //1
    u16 fileCount;
    u32 revision;
    u32 channel;
    u32 certificateSize; //sizeof(Certificate)
    u32 notesSize;
    u32 zero[2];
    Certificate certificate;
    ListFile files[1]; //then the notes: Note, its name, its text, up to the next 4
};
struct Note {
    u32 revision;
    u16 nameLength;
    u16 textLength;
};
static const u32 listHeaderSize = 0x20 + sizeof(Certificate);
static const u32 maxFiles = 1536; //a list has every path that is different since revision 0: one new order of all the tracks already fills two thirds of it. More than 2000 wouldn't fit in the network's heap
static const u32 listSizeMax = listHeaderSize + maxFiles * sizeof(ListFile) + 0x10000;

//---------------- what the game has downloaded ----------------

struct StoredFile {
    u8 name[6]; //in the folder, as 12 hex digits: the first ones of its SHA-256
    u8 flags; //1: gone, there is no file
    u8 zero;
    u32 size;
    char path[52]; //on the disc
};
size_assert(StoredFile, 0x40);

//Tracks.pul, the track update in use. Next.pul: the one that is being downloaded. Old0.pul to Old3.pul: lists that others took the place of, whose files can go at the next start
struct State {
    static const u32 goodMagic = 0x4C555453; //'LUTS'
    static const u32 headerSize = 0x60;
    u32 magic;
    u16 version; //1
    u16 fileCount;
    u8 sha1[20]; //0x8 of everything after it
    u32 revision; //0x1C
    u32 base; //0x20 the revision the pack's folder had: with an older one, files would be missing
    u32 fingerprint; //0x24
    u32 oldestBeta; //0x28
    char name[24]; //0x2C
    u32 zero[7]; //0x44
    StoredFile files[1]; //0x60
};
static const u32 stateHashStart = 0x1C;
inline u32 GetStateSize(u32 fileCount) { return State::headerSize + fileCount * sizeof(StoredFile); }

static const char stateFile[] = "@Tracks.pul"; //@: the tracks' folder (Update/UpdateStorage)
static const char tryFile[] = "@Try.pul"; //an Update::Trial: how far the track update in use has got
static const char nextFile[] = "@Next.pul";

//A path that a track update may have a file for: the pack's config, arenas, icons and Tracks.txt, a track, an expert ghost, a song. path: size characters at most, with a 0
bool IsTrackPath(const char* path, u32 size);

//---------------- in a room ----------------

u32 GetRoomKey(); //the pack's, for these tracks: what goes into the packets, and what others' are compared with

}//namespace Tracks
}//namespace Pulsar
#endif
