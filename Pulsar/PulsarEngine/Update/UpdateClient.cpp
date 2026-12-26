#include <core/rvl/OS/OS.hpp>
#include <core/rvl/OS/OSthread.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/rvl/ipc/ipc.hpp>
#include <core/rvl/NET/NETDigest.hpp>
#include <core/egg/Thread.hpp>
#include <core/egg/mem/Heap.hpp>
#include <core/RK/RKSystem.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <Network/RSA.hpp>
#include <Network/SHA256.hpp>
#include <Update/CodeVersion.hpp>
#include <Update/UpdateKey.hpp>
#include <Update/UpdateStorage.hpp>
#include <Update/UpdateInstall.hpp>
#include <Update/UpdateClient.hpp>
#include <Tracks/TrackUpdate.hpp>

//The game's network library ("SO") and what goes with it, as in the Wii's SDK. Errors are negative. All its buffers must be in MEM2: the network
//heap is. (Direct Join's own sockets, DirectJoin/Net/IOSSocket, need a connection that is already up)
extern "C" {
struct SOConfig {
    void* (*alloc)(u32 id, s32 size);
    void (*free)(u32 id, void* block, s32 size);
};
struct SOWork {
    SOConfig config;
    s32 users; //0x8 -2: stopped, -1: starting or stopping, else the calls that run
    s32 device; //0xC /dev/net/ip/top, -1: none
    void* buffer; //0x10
    s32 blockCount; //0x14
};
struct SOAddress {
    u8 length;
    u8 family;
    u16 port;
    u32 ip;
};
struct SOHost {
    const char* name;
    char** aliases;
    s16 family;
    s16 addressLength;
    const u32* const* addresses; //0xC
};
struct SOPollEntry {
    s32 socket;
    u32 wanted; //1: something to read, 8: can be written to (a connection that has come about)
    u32 got; //and 0x20: an error, 0x40: the other end hung up
};
s32 SOInit(const SOConfig* config); //801ebec0
s32 SOFinish(); //801ec088
s32 SOStartup(); //801ec184 waits for the connection, a minute at most
s32 SOCleanup(); //801ec5b8
SOWork* SOiGetSysWork(); //801ec768
s32 SOSocket(s32 family, s32 type, s32 protocol); //801ecff4
s32 SOClose(s32 socket); //801ed0e4
s32 SOConnect(s32 socket, const SOAddress* to); //801ed270
s32 SORecvFrom(s32 socket, void* buffer, s32 size, s32 flags, SOAddress* from); //801ed454
s32 SORecv(s32 socket, void* buffer, s32 size, s32 flags); //801ed47c
s32 SOSendTo(s32 socket, const void* data, s32 size, s32 flags, const SOAddress* to); //801ed4a0
s32 SOSend(s32 socket, const void* data, s32 size, s32 flags); //801ed4c8
s32 SOFcntl(s32 socket, s32 command, ...); //801ed4ec
s32 SOPoll(SOPollEntry* entries, u32 count, s64 ticks); //801ed6d0
const SOHost* SOGetHostByName(const char* name); //801edf00
s32 NCDGetLinkStatus(); //801d0c6c
s32 NWC24SuspendScheduler(); //801e5754 WiiConnect24, which uses the connection by itself
s32 NWC24ResumeScheduler(); //801e5908
//the game's own: its network heap's two functions for the library, behind the network's mutex, and its NWC24SuspendScheduler, which notes errors
void* RKNetSOAlloc(u32 id, s32 size); //80658418 RKNet::Controller::SOAlloc: 0x20-aligned
void RKNetSOFree(u32 id, void* block, s32 size); //80658498
void RKNetSuspendScheduler(void* nwc24Mgr); //806760dc

BOOL OSCreateThread(OS::Thread* thread, void* (*function)(void*), void* arg, void* stackTop, u32 stackSize, s32 priority, u16 attributes); //801a9e84
BOOL OSJoinThread(OS::Thread* thread, void** result); //801aa3ac
s32 OSResumeThread(OS::Thread* thread); //801aa58c
void OSSleepTicks(s64 ticks); //801aaca8
}

namespace Pulsar {
namespace Update {

//The library's numbers, as IOS has them (and Dolphin, Core/IOS/Network)
enum {
    SO_EAGAIN = -6, //nothing there yet (a socket that doesn't wait)
    SO_EALREADY = -7,
    SO_EINPROGRESS = -26,
    SO_EISCONN = -30, //the connection is there
    SO_F_SETFL = 4,
    SO_O_NONBLOCK = 4
};

//---------------- the messages, as djserver.py's notes have them. Big-endian, as the console ----------------

enum MessageType {
    MESSAGE_ASK = 1,
    MESSAGE_NEWS = 2,
    MESSAGE_NONE = 3,
    MESSAGE_ROOT = 7,
    MESSAGE_ROOTIS = 8,
    MESSAGE_GET = 9,
    MESSAGE_PART = 10,
    MESSAGE_GONE = 11,
    MESSAGE_PAST = 16 //a beta's number follows: the server answers with that beta's announcement (NEWS) or NONE
};
struct Header {
    u32 magic; //'PULU'
    u8 version; //1
    u8 type;
    u16 length; //of what follows
    u32 nonce; //the question's, which its answer repeats
    u32 zero;
};
size_assert(Header, 0x10);
//Which pack's news and files the room server gives (djserver.py's PACKS), in every question's last header word: Luminous Redux's
static const u32 serverPack = 0;
static const u32 formatWanted = 2; //after ASK, and after PAST's number: the newest announcements this understands (format 2: djserver.py's notes)

struct Announcement {
    u32 magic; //'LUPD'
    u16 format; //1, or 2: then u16 linkLength and u16 zero follow textLength
    u16 zero;
    u32 number;
    u32 serial;
    u16 nameLength;
    u16 textLength;
};
static const u32 announcementHeaderSize = 0x14;
static const u32 announcement2HeaderSize = 0x18;

struct Root { //of a release; its signature follows
    u32 magic; //'LUPR'
    u16 format; //1
    u16 zero;
    u32 number;
    u32 serial;
    u32 oldest; //the oldest beta its files can be added to
    u32 listSize;
    u8 listHash[SHA256_DIGEST_SIZE];
    u32 bytes[4]; //P, E, J, K
    char name[24];
};
size_assert(Root, 0x60);

struct ListFile {
    char region; //0: for all
    u8 kind; //1: the code, 2: a file on the disc
    u16 since; //a file: the pack of this beta or a newer one has it on its disc (announce.ps1's Get-Packing); 0: every pack needs it. Zero before Beta 112
    u32 size;
    u8 sha256[SHA256_DIGEST_SIZE];
    u8 sha1[20]; //the code's
    char path[36];
};
size_assert(ListFile, 0x60);
struct List {
    u32 magic; //'LUPL'
    u16 format; //1
    u16 count;
    u32 number;
    u32 launcherOldest; //the oldest beta whose pack the launcher can install this release into (UpdateInstall.hpp), 0: the list has no files for that. Zero before
                        //Beta 129; older games and the server don't look at it
    ListFile files[1];
};
static const u32 listHeaderSize = 0x10;
static const u32 listSizeMax = listHeaderSize + 200 * sizeof(ListFile);

struct GetQuestion {
    Header header;
    u8 pass[8];
    u8 file[16]; //the start of its SHA-256
    u32 index;
    u32 zero[5];
};
size_assert(GetQuestion, 0x40);
struct PartAnswer {
    Header header;
    u32 index;
    u8 part[1];
};
static const u32 partHeaderSize = 0x14;

//Over TCP (since Beta 112): a question for a file from a byte on; its answer, then the bytes
struct TcpQuestion {
    u32 magic; //'PULT'
    u8 version; //1
    u8 type; //1: a file
    u16 zero;
    u32 pack; //as Header.zero
    u32 zero2;
    u8 file[16];
    u32 start;
    u32 length; //0: up to the end
    u32 zero3[6];
};
size_assert(TcpQuestion, 0x40);
struct TcpAnswer {
    u32 magic;
    u8 version;
    u8 status; //0: the bytes follow, 2: no such file, 3: busy
    u16 zero;
    u32 length; //what follows
    u32 size; //the whole file's
};
size_assert(TcpAnswer, 0x10);

static const u32 messageSize = 1024; //an ASK's or a ROOT's: always this long, so that no answer is longer than its question
static const u32 partSize = 1024;
static const u32 answerSizeMax = 1088; //a part with its header, up to the next 0x20
static const u32 ringParts = 64; //parts that can be on their way or wait for the ones before them
static const u32 writeParts = 32; //written to the storage at once
static const u32 tcpChunk = 32 * 1024; //read, hashed and written at once over TCP: writeParts parts, so that the UDP parts can go on from where it ended
static const u32 tcpWaitMs = 15000; //without a byte: the connection is given up

//Everything a thread needs, from the network heap. What goes to IOS comes first: 0x20-aligned
struct Work {
    u8 question[messageSize];
    u8 answer[answerSizeMax];
    u8 get[0x40];
    u8 tcpQuestion[0x40];
    u8 tcpAnswer[0x20];
    u8 stack[0x4000];
    u32 signature[RSANUMWORDS];
    OS::Thread thread;

    s32 socket;
    s32 tcp; //the TCP connection, -1: none
    SOAddress server;
    u8 pass[8];
    Root root;
    Tracks::Root trackRoot; //of the newest track update, not checked before its list is there: the list has the key it is signed with (IsTrackList)
    u8 trackSignature[RSANUMBYTES];
};
struct DownloadWork : Work {
    struct Asked {
        u32 time; //0: not yet
        bool isHere;
        bool isTwice; //then its answer says nothing about how long answers take
    };
    Asked asked[ringParts];
    //A check's: what changed in the betas between this one and the newest (ReadPast). Here while the thread runs; when it has ended, the main thread moves
    //them into a block of their own size (KeepOlder)
    struct Note {
        char name[Client::nameMax + 1];
        char text[Client::longTextMax + 1];
    };
    Note older[Client::maxOlder];
    u32 olderCount;
};

enum Job {
    JOB_NONE,
    JOB_CHECK,
    JOB_DOWNLOAD
};
enum CheckState {
    CHECK_WAITING, //for the main menu
    CHECK_RUNNING,
    CHECK_OVER
};
static CheckState checkState = CHECK_WAITING;
static volatile Job job = JOB_NONE; //of the thread, while there is one
static Work* volatile work = nullptr; //there is one while the thread is there
static u32 workSize = 0;
static volatile bool isStopAsked = false;
static volatile bool isFinished = false; //the thread has closed everything and is about to end
static volatile bool hasAnswer = false; //to the check: any, also that nothing is announced
static volatile bool hasNews = false;
static bool isByHand = false; //the check is the license page's: without an answer, the main menu's comes when it would have come
static CheckState stateBefore = CHECK_WAITING;
static volatile bool isTcpRefused = false; //no connection came about: the UDP parts until the next check by hand

//Which pack a question is about: the beta's, or its track updates (djserver.py's PACKS, djtracks.py)
static u32 askedPack = serverPack;

static u32 ownNumber = 0;
static u32 newNumber = 0;
static u32 newRevision = 0; //a newer track update than this pack's, which it can download
static char newTracksName[Client::nameMax + 1];
static u32 tracksNeeded = 0, tracksSize = 0, tracksSeconds = 0; //as News's neededSize, downloadSize and seconds
static u32 tracksBeta = 0; //the oldest beta whose code can use them
static volatile u32 downloadedRevision = 0;
static bool isTracksDownload = false; //the files that are stored now are a track update's
static bool wantsBeta = false, wantsTracks = false; //the download's
static volatile u32 downloadedNumber = 0;
static Client::News news;
//The betas between this one and the newest, newest first: one block of the system heap, as long as their names and texts are, and none when the last check
//brought none (until Beta 122 nine notes of 622 bytes here and nine more in the window's page: 11 KB of the code's own memory on every console)
struct OlderBlock {
    u32 count;
    Client::OlderNote notes[1]; //count of them, then their texts
};
static OlderBlock* olderBlock = nullptr;
static u32 olderCount = 0; //those of olderBlock that came with the news
static u32 askedNumber = 0; //the beta PAST asks about

static volatile Client::DownloadState downloadState = Client::DOWNLOAD_NONE;
static volatile u32 downloadDone = 0;
static volatile u32 downloadTotal = 0;
static volatile u32 downloadMoved = 0; //what really came over the network, for its speed
static volatile u32 downloadStart = 0; //ms
static u32 movedTcp = 0, movedUdp = 0; //for Speed.pul

static void SleepMs(u32 ms) { OSSleepTicks(static_cast<s64>(OS::GetTimerClock() / 1000) * ms); }
static u32 GetMs() { return static_cast<u32>(OS::TicksToMilliseconds(OS::GetTime())); }
static s64 MsTicks(u32 ms) { return static_cast<s64>(OS::GetTimerClock() / 1000) * ms; }
static u32 Min(u32 a, u32 b) { return a < b ? a : b; }

//Binaries/Version.txt on the disc: the pack's number, then its name. On the main thread
static bool ReadDiscVersion(u32& number, char* name) {
    const s32 entry = DVD::ConvertPathToEntryNum("/Binaries/Version.txt");
    DVD::FileInfo info;
    if(entry < 0 || !DVD::FastOpen(entry, &info)) return false;
    alignas(0x20) u8 file[0x40];
    const u32 size = info.length < sizeof(file) ? info.length : sizeof(file);
    const s32 read = size == 0 ? -1 : DVD::ReadPrio(&info, file, (size + 31) & ~31, 0, 2);
    DVD::Close(&info);
    if(read < 0) return false;

    u32 at = 0, length = 0;
    number = 0;
    for(; at < size && file[at] >= '0' && file[at] <= '9' && number < 100000; ++at) number = number * 10 + file[at] - '0';
    while(at < size && (file[at] == '\r' || file[at] == '\n')) ++at;
    for(; at < size && file[at] >= ' ' && file[at] < 0x7F && length < Client::nameMax; ++at) name[length++] = file[at];
    name[length] = '\0';
    return length != 0 && number != 0;
}

//This beta's number and name: what the code says itself, else the update in use, else the pack. On the main thread, before the first check; only a build that never went into a
//beta's zip reads the disc for it
static bool ReadOwnVersion() {
    if(ownNumber != 0) return true;
    if(codeVersion.number != 0) {
        for(u32 i = 0; i < Client::nameMax; ++i) news.ownName[i] = codeVersion.name[i];
        ownNumber = codeVersion.number;
        return true;
    }
    const State* active = Storage::GetActive();
    if(active != nullptr) {
        strncpy(news.ownName, active->name, Client::nameMax);
        ownNumber = active->number;
        return true;
    }
    u32 number;
    if(!ReadDiscVersion(number, news.ownName)) return false;
    ownNumber = number;
    return true;
}

static bool IsSignedBy(Work& work, const RSAPublicKey& key, const void* data, u32 size, const u8* signature) {
    SHA256Context sha;
    SHA256Init(&sha);
    SHA256Update(&sha, data, size);
    const u8* digest = SHA256Final(&sha);
    memcpy(work.signature, signature, RSANUMBYTES); //RSAVerify calculates in place, with whole words
    return RSAVerify(&key, reinterpret_cast<u8*>(work.signature), digest);
}

static bool IsSigned(Work& work, const u8* data, u32 size) { //the signature follows the data
    if(IsSignedBy(work, updateKey, data, size, data + size)) return true;
    OS::Report("Pulsar: update: something that isn't signed by the pack's maker\n");
    return false;
}

//---------------- questions and answers ----------------

//The next message from the server within this time, in work.answer: its length, or 0
static u32 Receive(Work& work, u32 ms) {
    SOPollEntry entry = { work.socket, 1, 0 }; //1: something to read
    const s32 ready = SOPoll(&entry, 1, MsTicks(ms));
    SOAddress from = { sizeof(SOAddress), 2, 0, 0 };
    const s32 size = ready > 0 ? SORecvFrom(work.socket, work.answer, answerSizeMax, 0, &from) : ready;
    if(size < 0) SleepMs(ms < 100 ? ms : 100); //an error comes back at once
    const Header& header = *reinterpret_cast<const Header*>(work.answer);
    if(size < static_cast<s32>(sizeof(Header)) || from.ip != work.server.ip || from.port != work.server.port || header.magic != 'PULU' || header.version != 1
        || size != sizeof(Header) + header.length) return 0;
    return size;
}

//Asks again every 1.5 seconds, for waitMs, until it gets an answer that this understands. Up to two values go after the header (ASK's format, PAST's beta number and format)
static bool Ask(Work& work, MessageType type, bool (*understand)(Work& work, const Header& answer), u32 waitMs = 6000, u32 valueCount = 0, u32 value = 0, u32 value2 = 0) {
    memset(work.question, 0, messageSize);
    Header& question = *reinterpret_cast<Header*>(work.question);
    question.magic = 'PULU';
    question.version = 1;
    question.type = type;
    question.nonce = OS::GetTick();
    question.zero = askedPack;
    u32* values = reinterpret_cast<u32*>(work.question + sizeof(Header));
    values[0] = value;
    values[1] = value2;
    question.length = valueCount * sizeof(u32);
    const u32 start = GetMs();
    for(u32 waited = 0, next = 0; waited < waitMs && !isStopAsked; waited = GetMs() - start) {
        if(waited >= next) {
            SOSendTo(work.socket, work.question, messageSize, 0, &work.server);
            next += 1500;
        }
        const Header& answer = *reinterpret_cast<const Header*>(work.answer);
        if(Receive(work, 100) != 0 && answer.nonce == question.nonce && understand(work, answer)) return true;
    }
    return false;
}

//An announcement (NEWS) of format 1 or 2, signed: its number, and its name, text and link into these places (nameMax, longTextMax and linkMax characters and a 0)
static bool ReadAnnouncement(Work& work, const Header& answer, u32& number, char* name, char* text, char* link) {
    const u8* data = work.answer + sizeof(Header);
    const Announcement& said = *reinterpret_cast<const Announcement*>(data);
    if(answer.length < announcementHeaderSize + RSANUMBYTES || said.magic != 'LUPD' || said.zero != 0 || (said.format != 1 && said.format != 2)) return false;
    const bool isLong = said.format == 2;
    const u32 start = isLong ? announcement2HeaderSize : announcementHeaderSize;
    const u32 linkLength = isLong ? *reinterpret_cast<const u16*>(data + announcementHeaderSize) : 0;
    if(isLong && *reinterpret_cast<const u16*>(data + announcementHeaderSize + 2) != 0) return false;
    if(said.nameLength == 0 || said.nameLength > Client::nameMax || said.textLength > (isLong ? Client::longTextMax : Client::textMax) || linkLength > Client::linkMax) return false;
    const u32 signedSize = start + said.nameLength + said.textLength + linkLength;
    if(answer.length != signedSize + RSANUMBYTES || !IsSigned(work, data, signedSize)) return false;
    number = said.number;
    const char* from = reinterpret_cast<const char*>(data + start);
    memcpy(name, from, said.nameLength);
    name[said.nameLength] = '\0';
    memcpy(text, from + said.nameLength, said.textLength);
    text[said.textLength] = '\0';
    memcpy(link, from + said.nameLength + said.textLength, linkLength);
    link[linkLength] = '\0';
    return true;
}

static bool ReadNews(Work& work, const Header& answer) {
    if(answer.type == MESSAGE_NONE) {
        OS::Report("Pulsar: update: nothing is announced\n");
        return true;
    }
    if(answer.type != MESSAGE_NEWS) return false;
    u32 number;
    char name[Client::nameMax + 1], text[Client::longTextMax + 1], link[Client::linkMax + 1];
    if(!ReadAnnouncement(work, answer, number, name, text, link)) return false;
    if(number > ownNumber) {
        strcpy(news.name, name);
        strcpy(news.text, text);
        strcpy(news.link, link);
        newNumber = number;
    }
    OS::Report("Pulsar: update: the newest is %d, this is %d\n", number, ownNumber);
    return true;
}

//An earlier beta's announcement (PAST), signed as the news: NONE, the server no longer has it (or it was never announced)
static bool ReadPast(Work& work, const Header& answer) {
    if(answer.type == MESSAGE_NONE) return true;
    if(answer.type != MESSAGE_NEWS) return false;
    u32 number;
    char name[Client::nameMax + 1], text[Client::longTextMax + 1], link[Client::linkMax + 1];
    if(!ReadAnnouncement(work, answer, number, name, text, link) || number != askedNumber) return false;
    DownloadWork& check = static_cast<DownloadWork&>(work);
    if(check.olderCount < Client::maxOlder) {
        DownloadWork::Note& note = check.older[check.olderCount++];
        strcpy(note.name, name);
        strcpy(note.text, text);
    }
    return true;
}

static char GetRegion() { return *reinterpret_cast<const char*>(0x80000003); }

static u32 GetRegionIndex() {
    switch(GetRegion()) {
        case 'E': return 1;
        case 'J': return 2;
        case 'K': return 3;
        default: return 0;
    }
}

//The release's root, with a pass for its files. An answer without a root says that there are no files
static bool ReadRoot(Work& work, const Header& answer) {
    if(answer.type != MESSAGE_ROOTIS || answer.length < sizeof(work.pass)) return false;
    work.root.magic = 0;
    const u8* data = work.answer + sizeof(Header) + sizeof(work.pass);
    if(answer.length == sizeof(work.pass)) return true;
    const Root& root = *reinterpret_cast<const Root*>(data);
    if(answer.length != sizeof(work.pass) + sizeof(Root) + RSANUMBYTES || root.magic != 'LUPR' || root.format != 1 || root.zero != 0 || !IsSigned(work, data, sizeof(Root))) return false;
    memcpy(work.pass, work.answer + sizeof(Header), sizeof(work.pass));
    memcpy(&work.root, &root, sizeof(Root));
    work.root.name[sizeof(work.root.name) - 1] = '\0';
    return true;
}

//The root of the newest track update, as the server says: whose it is, its list tells (IsTrackList). An answer without one: there is none yet
static bool ReadTrackRoot(Work& work, const Header& answer) {
    if(answer.type != MESSAGE_ROOTIS || answer.length < sizeof(work.pass)) return false;
    work.trackRoot.magic = 0;
    const u8* data = work.answer + sizeof(Header) + sizeof(work.pass);
    if(answer.length == sizeof(work.pass)) return true;
    const Tracks::Root& root = *reinterpret_cast<const Tracks::Root*>(data);
    if(answer.length != sizeof(work.pass) + sizeof(Tracks::Root) + RSANUMBYTES || root.magic != Tracks::Root::goodMagic || root.format != 1 || root.channel != Tracks::serverChannel) return false;
    memcpy(work.pass, work.answer + sizeof(Header), sizeof(work.pass));
    memcpy(&work.trackRoot, &root, sizeof(Tracks::Root));
    memcpy(work.trackSignature, data + sizeof(Tracks::Root), RSANUMBYTES);
    work.trackRoot.name[Client::nameMax] = '\0';
    return true;
}

//A new pass for the files that are asked for now. False: there is a newer release, or no answer
static bool AskPass(Work& work) {
    u8* listHash = isTracksDownload ? work.trackRoot.listHash : work.root.listHash;
    u8 before[SHA256_DIGEST_SIZE];
    memcpy(before, listHash, sizeof(before));
    return Ask(work, MESSAGE_ROOT, isTracksDownload ? &ReadTrackRoot : &ReadRoot) && memcmp(before, listHash, sizeof(before)) == 0;
}

//Whether the release is the announced beta's, and newer than this pack
static bool IsReleaseOfNewest(const Root& root) {
    return root.magic == 'LUPR' && root.number == newNumber && root.number > Storage::GetPackVersion() && root.listSize > listHeaderSize && root.listSize <= listSizeMax;
}

//Whether it makes the announced beta out of this pack by running on top of it. (The launcher's way goes by the list: CanInstallFrom)
static bool IsRightRelease(const Root& root) {
    return IsReleaseOfNewest(root) && root.oldest <= Storage::GetPackVersion() && root.bytes[GetRegionIndex()] != 0;
}

static bool IsList(const List& list, u32 size, u32 number) {
    return list.magic == 'LUPL' && list.format == 1 && list.number == number && size == listHeaderSize + list.count * sizeof(ListFile);
}

//The launcher's way (UpdateInstall.hpp): the files that only an install can use have this in place of a disc's letter, so that every older game skips them
static const char launcherRegion = 'L';
//The release at hand is taken that way: the launcher is one that installs, and the list has what it takes for a pack as old as this one. Set from the list by
//the check and by the download, which never run at the same time
static bool isInstall = false;
static volatile u32 spaceNeededKb = 0, spaceFreeKb = 0; //when the card turned out too full

static bool CanInstallFrom(const List& list) {
    return Storage::CanInstall() && list.launcherOldest != 0 && list.launcherOldest <= Storage::GetPackVersion();
}

//The launcher's own files (its program, its runtime-ext, its loader) come in a bundle of their own with this letter, named after the launcher's version:
//"/~update/M000B00.pul" is 0.11.0's. Part of an install only under a launcher that may replace its own files, and only when it is newer than the one that runs
static const char launcherOwnRegion = 'M';
static bool IsNewerLauncher(const ListFile& file) {
    static const char start[] = "/~update/M";
    if(!Storage::CanUpdateLauncher() || strncmp(file.path, start, sizeof(start) - 1) != 0) return false;
    u32 version = 0;
    for(u32 i = 0; i < 6; ++i) {
        const char c = file.path[sizeof(start) - 1 + i];
        u32 digit;
        if(c >= '0' && c <= '9') digit = c - '0';
        else if(c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return false;
        version = version << 4 | digit;
    }
    return version > Storage::GetLauncherVersion();
}

//Whether this pack takes a file of the list: one for its disc, and not one its pack has already. For an install: every file that changed, and the launcher's
//(the whole CodeR.pul among them) in place of this disc's code
static bool IsTaken(const ListFile& file) {
    if(isInstall) {
        if(file.kind != 2) return false;
        if(file.region == launcherOwnRegion) return IsNewerLauncher(file);
        if(file.region != 0 && file.region != launcherRegion) return false;
        return file.since == 0 || file.since > Storage::GetPackVersion();
    }
    if(file.region != 0 && file.region != GetRegion()) return false;
    return file.kind != 2 || file.since == 0 || file.since > Storage::GetPackVersion();
}

static void GetStoredName(char* name, const u8* sha256) {
    if(isTracksDownload) {
        Storage::GetTrackFileName(name, sha256);
        return;
    }
    snprintf(name, 16, "%02x%02x%02x%02x%02x%02x", sha256[0], sha256[1], sha256[2], sha256[3], sha256[4], sha256[5]); }

//How much of a file the storage has: all of it (perhaps damaged: the download checks), or the start that a download goes on from (whole chunks)
static u32 GetStoredLength(s32 fd, u32 size) {
    const s32 length = Storage::Seek(fd, 0, IOS::SEEK_END);
    if(length <= 0) return 0;
    return static_cast<u32>(length) >= size ? size : static_cast<u32>(length) & ~(tcpChunk - 1);
}

static u32 GetStoredLength(const char* name, u32 size) {
    const s32 fd = Storage::Open(name, false);
    if(fd < 0) return 0;
    const u32 length = GetStoredLength(fd, size);
    Storage::Close(fd);
    return length;
}

//The bytes this pack takes of the release; withoutStored: less what the storage has of them
static u32 GetNeeded(const List& list, bool withoutStored) {
    u32 needed = 0;
    for(u32 i = 0; i < list.count; ++i) {
        const ListFile& file = list.files[i];
        if(!IsTaken(file)) continue;
        needed += file.size;
        if(!withoutStored) continue;
        char name[16];
        GetStoredName(name, file.sha256);
        needed -= GetStoredLength(name, file.size);
    }
    return needed;
}

//---------------- how fast it goes ----------------

//The last download's speed each way, bytes a second: Speed.pul in the update's folder
struct Speed {
    static const u32 goodMagic = 0x4C555056; //'LUPV'
    u32 magic;
    u32 tcp;
    u32 udp;
    u32 zero[5];
}; //0x20
static const char speedFile[] = "Speed.pul";
static const u32 guessTcp = 1536 * 1024; //before the first download: what a console's storage takes, about
static const u32 guessUdp = 300 * 1024; //1 KB parts, measured in Dolphin (2026-12-18)

static u32 GuessSeconds(u32 bytes, bool isTcp) {
    alignas(0x20) Speed speed;
    if(!Storage::ReadWhole(speedFile, &speed, sizeof(Speed)) || speed.magic != Speed::goodMagic) memset(&speed, 0, sizeof(Speed));
    u32 rate = isTcp ? speed.tcp : speed.udp;
    if(rate < 16 * 1024) rate = isTcp ? guessTcp : guessUdp;
    return 1 + bytes / rate;
}

//After a download that moved enough to say: its speed, if it all went one way. Over all its time, with the stored files' checks: what the next estimate is about
static void NoteSpeed() {
    const u32 moved = movedTcp + movedUdp;
    const u32 movingMs = GetMs() - downloadStart;
    if(moved < 512 * 1024 || movingMs < 1000 || (movedTcp != 0 && movedUdp != 0)) return;
    alignas(0x20) Speed speed;
    if(!Storage::ReadWhole(speedFile, &speed, sizeof(Speed)) || speed.magic != Speed::goodMagic) {
        memset(&speed, 0, sizeof(Speed));
        speed.magic = Speed::goodMagic;
    }
    const u32 rate = moved / movingMs * 1000;
    if(movedTcp != 0) speed.tcp = rate;
    else speed.udp = rate;
    Storage::WriteWhole(speedFile, &speed, sizeof(Speed));
    OS::Report("Pulsar: update: %d KB/s over %s\n", rate / 1024, movedTcp != 0 ? "TCP" : "UDP");
}

//---------------- the download ----------------

static u8* ring = nullptr; //ringParts parts, 0x20-aligned

//How far a file is: its first done bytes are written (or in the buffer), and hashed
struct Transfer {
    SHA256Context sha;
    u32 done;
};

//The rest of a file over UDP, its parts in any order: into the buffer, or through the ring to fd. transfer.done is a multiple of writeParts parts
static Client::DownloadState DownloadUdp(DownloadWork& work, const u8* sha256, u32 size, u8* buffer, s32 fd, Transfer& transfer) {
    const u32 count = (size + partSize - 1) / partSize;
    GetQuestion& question = *reinterpret_cast<GetQuestion*>(work.get);
    memset(&question, 0, sizeof(GetQuestion));
    question.header.magic = 'PULU';
    question.header.version = 1;
    question.header.type = MESSAGE_GET;
    question.header.nonce = OS::GetTick();
    question.header.zero = askedPack;
    memcpy(question.file, sha256, sizeof(question.file));
    memset(work.asked, 0, sizeof(work.asked));

    u32 first = transfer.done / partSize; //the first part that isn't written yet, always a multiple of writeParts
    u32 window = 8 << 8; //how many parts may be on their way, in 1/256: more and more as they come, a quarter less when some get lost
    u32 answerTime = 300; //how long answers take, in ms
    u32 lastPart = GetMs(), lastLoss = 0, lastPass = 0, passes = 0;

    while(first < count) {
        if(isStopAsked) return Client::DOWNLOAD_STOPPED;
        u32 now = GetMs();
        if(now - lastPart > 12000) return Client::DOWNLOAD_NOANSWER;

        const u32 patience = answerTime * 2 + 150;
        u32 onTheirWay = 0;
        const u32 end = Min(first + ringParts, count);
        for(u32 i = first; i < end && onTheirWay < window >> 8; ++i) {
            DownloadWork::Asked& asked = work.asked[i % ringParts];
            if(asked.isHere) continue;
            ++onTheirWay;
            if(asked.time != 0 && now - asked.time < patience) continue;
            if(asked.time != 0) {
                asked.isTwice = true;
                if(now - lastLoss > patience) { //once for all that got lost together
                    lastLoss = now;
                    window = window - window / 4;
                    if(window < 2 << 8) window = 2 << 8;
                }
            }
            memcpy(question.pass, work.pass, sizeof(question.pass));
            question.index = i;
            SOSendTo(work.socket, &question, sizeof(GetQuestion), 0, &work.server);
            asked.time = now == 0 ? 1 : now;
        }

        u32 received = Receive(work, 50);
        for(int more = 0; received != 0; ++more) {
            const PartAnswer& answer = *reinterpret_cast<const PartAnswer*>(work.answer);
            if(answer.header.nonce != question.header.nonce) {} //another file's, late
            else if(answer.header.type == MESSAGE_GONE) {
                if(work.answer[sizeof(Header)] != 1) return Client::DOWNLOAD_NOANSWER; //no such file: there is a newer release by now
                //the pass is only good for an hour or two, for one address, and until the server restarts: a new one, and go on
                if(passes == 0 || GetMs() - lastPass > 2000) { //else the question was from before the new one
                    if(++passes > 3) return Client::DOWNLOAD_NOANSWER;
                    if(!AskPass(work)) return isStopAsked ? Client::DOWNLOAD_STOPPED : Client::DOWNLOAD_NOANSWER;
                    for(u32 i = 0; i < ringParts; ++i) if(!work.asked[i].isHere) work.asked[i].time = 0; //what was asked with the old pass
                    lastPass = GetMs();
                    break;
                }
            }
            else if(answer.header.type == MESSAGE_PART && received > partHeaderSize && answer.index >= first && answer.index < end) {
                DownloadWork::Asked& asked = work.asked[answer.index % ringParts];
                const u32 length = Min(partSize, size - answer.index * partSize);
                if(!asked.isHere && received == partHeaderSize + length) {
                    u8* to = buffer != nullptr ? buffer + answer.index * partSize : ring + (answer.index % ringParts) * partSize;
                    memcpy(to, answer.part, length);
                    asked.isHere = true;
                    lastPart = now = GetMs();
                    if(!asked.isTwice) answerTime = (answerTime * 7 + (now - asked.time)) / 8;
                    window += lastLoss == 0 ? 1 << 8 : (1 << 16) / window; //faster until the first time something gets lost
                    if(window > 48 << 8) window = 48 << 8;
                    downloadDone += length;
                    downloadMoved += length;
                    movedUdp += length;
                }
            }
            if(more == 32) break; //back to the questions
            received = Receive(work, 0);
        }

        //what is complete from the first part on, half a ring at a time
        while(first < count) {
            const u32 parts = Min(writeParts, count - first);
            u32 here = 0;
            while(here < parts && work.asked[(first + here) % ringParts].isHere) ++here;
            if(here < parts) break;
            const u32 length = Min(parts * partSize, size - first * partSize);
            const u8* from = buffer != nullptr ? buffer + first * partSize : ring + (first % ringParts) * partSize;
            SHA256Update(&transfer.sha, from, length);
            if(buffer == nullptr && Storage::Write(fd, from, length) != static_cast<s32>(length)) return Client::DOWNLOAD_NOSPACE;
            memset(&work.asked[first % ringParts], 0, parts * sizeof(DownloadWork::Asked));
            first += parts;
            transfer.done += length;
        }
    }
    return Client::DOWNLOAD_DONE;
}

//---------------- over TCP ----------------

static void CloseTcp(Work& work) {
    if(work.tcp < 0) return;
    SOClose(work.tcp);
    work.tcp = -1;
}

//A connection to the server's TCP port (the number of its UDP one), within 2.5 seconds. The socket doesn't wait (the player's Cancel would have to wait for it): SOPoll does,
//100 ms at a time. False: none came about, and the UDP parts do it until the next check by hand
static bool ConnectTcp(Work& work) {
    if(work.tcp >= 0) return true;
    if(isTcpRefused) return false;
    const s32 socket = SOSocket(2, 1, 0); //internet, TCP
    if(socket < 0) return false;
    SOFcntl(socket, SO_F_SETFL, SO_O_NONBLOCK);
    s32 ret = SOConnect(socket, &work.server);
    for(const u32 start = GetMs(); (ret == SO_EINPROGRESS || ret == SO_EAGAIN || ret == SO_EALREADY) && !isStopAsked && GetMs() - start < 2500;) {
        SOPollEntry entry = { socket, 8, 0 };
        const s32 ready = SOPoll(&entry, 1, MsTicks(100));
        if(ready > 0 && (entry.got & 8) != 0) ret = SOConnect(socket, &work.server); //SO_EISCONN: it is there
        else if(ready > 0 && (entry.got & 0x60) != 0) break;
    }
    if(ret != 0 && ret != SO_EISCONN) {
        SOClose(socket);
        if(!isStopAsked) {
            isTcpRefused = true;
            OS::Report("Pulsar: update: no TCP connection (%d): the files come in UDP parts\n", ret);
        }
        return false;
    }
    work.tcp = socket;
    return true;
}

static bool SendTcp(Work& work, const void* data, u32 size) {
    for(u32 sent = 0, start = GetMs(); sent < size;) {
        if(isStopAsked || GetMs() - start > tcpWaitMs) return false;
        const s32 ret = SOSend(work.tcp, static_cast<const u8*>(data) + sent, size - sent, 0);
        if(ret > 0) sent += ret;
        else if(ret != SO_EAGAIN) return false;
        else {
            SOPollEntry entry = { work.tcp, 8, 0 };
            SOPoll(&entry, 1, MsTicks(100));
        }
    }
    return true;
}

//Exactly size bytes, as they come. False: the connection ended, an error, tcpWaitMs without a byte, or the player's Cancel
static bool ReceiveTcp(Work& work, void* buffer, u32 size) {
    for(u32 got = 0, last = GetMs(); got < size;) {
        if(isStopAsked || GetMs() - last > tcpWaitMs) return false;
        SOPollEntry entry = { work.tcp, 1, 0 };
        const s32 ready = SOPoll(&entry, 1, MsTicks(100));
        if(ready < 0) return false;
        if(ready == 0) continue;
        const s32 read = SORecv(work.tcp, static_cast<u8*>(buffer) + got, size - got, 0);
        if(read == SO_EAGAIN) continue;
        if(read <= 0) return false; //0: the server ended it
        got += read;
        last = GetMs();
    }
    return true;
}

//The rest of a file over TCP, tcpChunk at a time: into the buffer, or through the ring to fd. NOANSWER: the connection didn't do; transfer.done says how far it got
static Client::DownloadState DownloadTcp(DownloadWork& work, const u8* sha256, u32 size, u8* buffer, s32 fd, Transfer& transfer) {
    if(!ConnectTcp(work)) return isStopAsked ? Client::DOWNLOAD_STOPPED : Client::DOWNLOAD_NOANSWER;
    TcpQuestion& question = *reinterpret_cast<TcpQuestion*>(work.tcpQuestion);
    memset(&question, 0, sizeof(TcpQuestion));
    question.magic = 'PULT';
    question.version = 1;
    question.type = 1;
    question.pack = askedPack; //the room server serves a TCP question the pack it names (djserver.py's PACKS)
    memcpy(question.file, sha256, sizeof(question.file));
    question.start = transfer.done;
    const TcpAnswer& answer = *reinterpret_cast<const TcpAnswer*>(work.tcpAnswer);
    if(!SendTcp(work, &question, sizeof(TcpQuestion)) || !ReceiveTcp(work, work.tcpAnswer, sizeof(TcpAnswer)) || answer.magic != 'PULT' || answer.version != 1
        || answer.status != 0 || answer.length != size - transfer.done) {
        if(!isStopAsked) OS::Report("Pulsar: update: TCP: no file (%d)\n", answer.magic == 'PULT' ? answer.status : -1);
        if(answer.magic == 'PULT' && answer.status == 3) isTcpRefused = true; //busy: the UDP parts
        CloseTcp(work);
        return isStopAsked ? Client::DOWNLOAD_STOPPED : Client::DOWNLOAD_NOANSWER;
    }
    while(transfer.done < size) {
        const u32 length = Min(tcpChunk, size - transfer.done);
        u8* to = buffer != nullptr ? buffer + transfer.done : ring;
        if(!ReceiveTcp(work, to, length)) {
            CloseTcp(work); //what came of this chunk is lost: the next try asks from transfer.done
            return isStopAsked ? Client::DOWNLOAD_STOPPED : Client::DOWNLOAD_NOANSWER;
        }
        SHA256Update(&transfer.sha, to, length);
        if(buffer == nullptr && Storage::Write(fd, to, length) != static_cast<s32>(length)) return Client::DOWNLOAD_NOSPACE;
        transfer.done += length;
        downloadDone += length;
        downloadMoved += length;
        movedTcp += length;
    }
    return Client::DOWNLOAD_DONE;
}

//A file of the release from transfer.done on: over TCP while that works (a broken connection once more), the rest in UDP parts. Its SHA-256 is right at the end, or it failed
static Client::DownloadState GetFile(DownloadWork& work, const u8* sha256, u32 size, u8* buffer, s32 fd, Transfer& transfer) {
    const u32 doneBefore = downloadDone; //a damaged file's progress goes back
    Client::DownloadState ret = Client::DOWNLOAD_NOANSWER;
    for(u32 tries = 0; transfer.done < size && ret == Client::DOWNLOAD_NOANSWER && tries < 2 && !isTcpRefused && !isStopAsked; ++tries) {
        ret = DownloadTcp(work, sha256, size, buffer, fd, transfer);
    }
    if(transfer.done < size && ret == Client::DOWNLOAD_NOANSWER && !isStopAsked) ret = DownloadUdp(work, sha256, size, buffer, fd, transfer);
    if(isStopAsked) return Client::DOWNLOAD_STOPPED;
    if(ret == Client::DOWNLOAD_NOSPACE) return ret;
    if(transfer.done < size) return Client::DOWNLOAD_NOANSWER;
    if(memcmp(SHA256Final(&transfer.sha), sha256, SHA256_DIGEST_SIZE) == 0) return Client::DOWNLOAD_DONE;
    downloadDone = doneBefore;
    OS::Report("Pulsar: update: a file came damaged\n");
    return Client::DOWNLOAD_NOANSWER;
}

//Hashes what the storage has of a file, from its start: length bytes, false if it can't read them
static bool HashStored(s32 fd, u32 length, SHA256Context& sha) {
    if(Storage::Seek(fd, 0, IOS::SEEK_START) < 0) return false;
    for(u32 left = length; left != 0;) {
        if(isStopAsked) return false;
        const u32 chunk = Min(left, tcpChunk);
        if(Storage::Read(fd, ring, chunk) != static_cast<s32>(chunk)) return false;
        SHA256Update(&sha, ring, chunk);
        left -= chunk;
    }
    return true;
}

static Client::DownloadState StoreFile(DownloadWork& work, const ListFile& file, StoredFile& stored) {
    GetStoredName(stored.stored, file.sha256);
    stored.size = file.size;
    if(file.kind == 1) memcpy(stored.path, file.sha1, sizeof(file.sha1));
    else {
        memcpy(stored.path, file.path, sizeof(file.path));
        stored.path[sizeof(file.path) - 1] = '\0';
    }
    if(isStopAsked) return Client::DOWNLOAD_STOPPED;
    //what the storage has: whole (from a download that was stopped, or the update in use has the same), or its start, from which it goes on (since Beta 112)
    Transfer transfer;
    SHA256Init(&transfer.sha);
    transfer.done = 0;
    s32 fd = Storage::Open(stored.stored, true);
    if(fd >= 0) {
        const u32 kept = GetStoredLength(fd, file.size);
        if(kept != 0 && HashStored(fd, kept, transfer.sha)) transfer.done = kept;
        if(transfer.done == file.size) {
            if(memcmp(SHA256Final(&transfer.sha), file.sha256, SHA256_DIGEST_SIZE) == 0) {
                Storage::Close(fd);
                return Client::DOWNLOAD_DONE;
            }
            transfer.done = 0; //damaged: from its start
        }
        if(transfer.done == 0) SHA256Init(&transfer.sha);
        else OS::Report("Pulsar: update: %s goes on from %d KB\n", stored.stored, transfer.done / 1024);
    }
    else {
        fd = Storage::Create(stored.stored); //noted already (StoreFiles)
        if(fd < 0) return Client::DOWNLOAD_NOSPACE;
    }
    if(isStopAsked) {
        Storage::Close(fd);
        return Client::DOWNLOAD_STOPPED;
    }
    const u32 resumed = transfer.done;
    Client::DownloadState ret = Storage::Seek(fd, transfer.done, IOS::SEEK_START) < 0 ? Client::DOWNLOAD_NOSPACE : GetFile(work, file.sha256, file.size, nullptr, fd, transfer);
    if(ret == Client::DOWNLOAD_NOANSWER && resumed != 0 && transfer.done == file.size && !isStopAsked) { //all there, but wrong: the start that was stored was. Once more, from the beginning
        SHA256Init(&transfer.sha);
        transfer.done = 0;
        ret = Storage::Seek(fd, 0, IOS::SEEK_START) < 0 ? Client::DOWNLOAD_NOSPACE : GetFile(work, file.sha256, file.size, nullptr, fd, transfer);
    }
    if(Storage::Close(fd) < 0 && ret == Client::DOWNLOAD_DONE) ret = Client::DOWNLOAD_NOSPACE;
    //What is there now is what counts: read once more on a console, whose SD card can lose what it was given. Not in Dolphin, whose NAND is a folder on the PC: a
    //quarter of the time, and the file was hashed as it was written
    if(ret == Client::DOWNLOAD_DONE && Storage::IsOnCard()) {
        Transfer check;
        SHA256Init(&check.sha);
        fd = Storage::Open(stored.stored, false);
        const bool isRight = fd >= 0 && HashStored(fd, file.size, check.sha) && memcmp(SHA256Final(&check.sha), file.sha256, SHA256_DIGEST_SIZE) == 0;
        if(fd >= 0) Storage::Close(fd);
        if(!isRight) ret = isStopAsked ? Client::DOWNLOAD_STOPPED : Client::DOWNLOAD_NOSPACE;
    }
    return ret;
}

static Client::DownloadState StoreFiles(DownloadWork& work, const List& list, State& state) {
    memset(&state, 0, sizeof(State));
    state.magic = State::goodMagic;
    state.version = 1;
    state.number = work.root.number;
    state.base = Storage::GetPackVersion();
    memcpy(state.name, work.root.name, sizeof(state.name));
    state.region = GetRegion();
    { //the names of all files this pack takes, noted before any is made (Storage::Note), in one write
        char names[State::maxFiles + 1][16];
        const char* noted[State::maxFiles + 1];
        u32 count = 0;
        for(u32 i = 0; i < list.count && count <= State::maxFiles; ++i) {
            if(!IsTaken(list.files[i])) continue;
            GetStoredName(names[count], list.files[i].sha256);
            noted[count] = names[count];
            ++count;
        }
        Storage::Note(noted, count);
    }
    for(u32 i = 0; i < list.count; ++i) {
        const ListFile& file = list.files[i];
        if(!IsTaken(file)) continue; //another disc's, or the pack has it
        StoredFile* stored;
        if(file.kind == 1) stored = &state.code;
        else if(file.kind == 2 && state.fileCount < State::maxFiles) stored = &state.files[state.fileCount++];
        else return Client::DOWNLOAD_NOANSWER; //more than this beta understands: announce.ps1 doesn't make such a list
        const Client::DownloadState ret = StoreFile(work, file, *stored);
        if(ret != Client::DOWNLOAD_DONE) return ret;
    }
    if(state.code.size == 0) return Client::DOWNLOAD_NOANSWER;

    NET::SHA1Context sha1;
    NET::SHA1Init(&sha1);
    const u32 size = State::headerSize + state.fileCount * sizeof(StoredFile);
    NET::SHA1Update(&sha1, reinterpret_cast<const u8*>(&state) + stateHashStart, size - stateHashStart);
    NET::SHA1GetDigest(&sha1, state.sha1);
    if(!Storage::Use(state, *reinterpret_cast<State*>(ring))) return Client::DOWNLOAD_NOSPACE;
    Storage::CleanUp();
    downloadedNumber = state.number;
    OS::Report("Pulsar: update: %s is ready for the next start\n", state.name);
    return Client::DOWNLOAD_DONE;
}

//---------------- for the launcher to install (UpdateInstall.hpp) ----------------

static const u32 listFilesMax = (listSizeMax - listHeaderSize) / sizeof(ListFile);

//Where a file of the disc lies in the pack's folder on the card: announce.ps1's Get-DiscPath the other way round
static bool GetCardPath(char* to, u32 size, const char* disc) {
    static const struct {
        const char* disc;
        const char* card;
    } folders[4] = {
        { "/Race/Course/", PUL_PACK_FOLDER "/Tracks/" },
        { "/Binaries/", PUL_PACK_FOLDER "/Binaries/" },
        { "/Experts/", PUL_PACK_FOLDER "/Ghosts/Experts/" },
        { "/Sound/strm/", PUL_PACK_FOLDER "/CTBRSTM/" }
    };
    for(u32 i = 0; i < 4; ++i) {
        const u32 length = strlen(folders[i].disc);
        if(strncmp(disc, folders[i].disc, length) != 0 || disc[length] == '\0') continue;
        for(const char* rest = disc + length; *rest != '\0'; ++rest) if(*rest == '/') return false; //a file right in the folder, as the XML maps it
        return snprintf(to, size, "%s%s", folders[i].card, disc + length) < static_cast<int>(size);
    }
    if(strcmp(disc, "/CommonAssets.szs") == 0 || strcmp(disc, "/RaceAssets.szs") == 0 || strcmp(disc, "/UIAssets.szs") == 0) {
        return snprintf(to, size, PUL_PACK_FOLDER "/Assets%s", disc) < static_cast<int>(size);
    }
    return false;
}

static bool IsBundle(const ListFile& file) { return strncmp(file.path, bundleFolder, sizeof(bundleFolder) - 1) == 0; }

//How many files a stored bundle has; 0: it is none
static u32 CountBundleFiles(const char* stored) {
    const s32 fd = Storage::Open(stored, false);
    if(fd < 0) return 0;
    alignas(0x20) BundleHeader header;
    u32 count = 0;
    if(Storage::Read(fd, &header, sizeof(BundleHeader)) == sizeof(BundleHeader) && header.magic == BundleHeader::goodMagic && header.version == 1) count = header.count;
    Storage::Close(fd);
    return count;
}

//An op for each file of a stored bundle. A bundle of the launcher's files names them as they lie on the card, the others as the disc has them. flags: for
//each of its ops (INSTALL_LAUNCHER for the launcher's own files)
static bool AddBundleOps(InstallOp* ops, u32& made, u32 opCount, const char* stored, u16 source, bool isLaunchers, u16 flags) {
    const s32 fd = Storage::Open(stored, false);
    if(fd < 0) return false;
    alignas(0x20) BundleHeader header;
    bool isRight = Storage::Read(fd, &header, sizeof(BundleHeader)) == sizeof(BundleHeader) && header.magic == BundleHeader::goodMagic && header.version == 1;
    for(u32 i = 0; isRight && i < header.count; ++i) {
        alignas(0x20) BundleEntry entry;
        if(made >= opCount || Storage::Read(fd, &entry, sizeof(BundleEntry)) != sizeof(BundleEntry)) {
            isRight = false;
            break;
        }
        entry.path[sizeof(entry.path) - 1] = '\0';
        InstallOp& op = ops[made++];
        if(isLaunchers) isRight = entry.path[0] == '/' && snprintf(op.target, sizeof(op.target), "%s", entry.path) < static_cast<int>(sizeof(op.target));
        else isRight = GetCardPath(op.target, sizeof(op.target), entry.path);
        const bool isGone = (entry.flags & 1) != 0;
        op.source = isGone ? installNoSource : source;
        op.flags = (isGone ? INSTALL_DELETE : 0) | flags;
        op.offset = isGone ? 0 : entry.offset;
        op.size = isGone ? 0 : entry.size;
    }
    Storage::Close(fd);
    return isRight;
}

//The op with this target becomes the last one
static void MoveLast(InstallOp* ops, u32 count, const char* target) {
    for(u32 i = 0; i + 1 < count; ++i) {
        if(strcmp(ops[i].target, target) != 0) continue;
        InstallOp moved;
        memcpy(&moved, &ops[i], sizeof(InstallOp));
        for(u32 j = i; j + 1 < count; ++j) memcpy(&ops[j], &ops[j + 1], sizeof(InstallOp));
        memcpy(&ops[count - 1], &moved, sizeof(InstallOp));
        return;
    }
}

//Whether the card has room for what is still to come and for the files that the launcher takes out of the bundles before it replaces anything. Without
//an answer about the card: yes
static bool HasFree(u32 kb) {
    spaceNeededKb = spaceFreeKb = 0;
    const s32 freeKb = Storage::GetFreeKb();
    if(freeKb < 0 || static_cast<u32>(freeKb) >= kb) return true;
    spaceNeededKb = kb;
    spaceFreeKb = freeKb;
    OS::Report("Pulsar: update: the card has %d KB free, the update takes %d KB\n", freeKb, kb);
    return false;
}

static bool HasRoom(const List& list, u32 tracksToo) {
    u32 kb = (GetNeeded(list, true) + tracksToo) / 1024 + 2048;
    for(u32 i = 0; i < list.count; ++i) if(IsTaken(list.files[i]) && IsBundle(list.files[i])) kb += list.files[i].size / 1024;
    return HasFree(kb);
}

//The download's end the launcher's way: every file stored as always, then no State but the list of what the launcher is to do with them. sources: room for
//InstallHeader::maxSources of them
static Client::DownloadState StoreInstall(DownloadWork& work, const List& list, InstallSource* sources) {
    if(list.count > listFilesMax) return Client::DOWNLOAD_NOANSWER;
    { //the names of all files, noted before any is made (Storage::Note), a batch a write
        static const u32 batch = 32;
        char names[batch][16];
        const char* noted[batch];
        u32 count = 0;
        for(u32 i = 0; i < list.count; ++i) {
            if(!IsTaken(list.files[i])) continue;
            GetStoredName(names[count], list.files[i].sha256);
            noted[count] = names[count];
            if(++count < batch) continue;
            Storage::Note(noted, count);
            count = 0;
        }
        if(count != 0) Storage::Note(noted, count);
    }

    u16 sourceOf[listFilesMax]; //each taken file's stored one
    u8 uses[InstallHeader::maxSources]; //by how many ops: 1 lets the launcher move the file itself
    u32 sourceCount = 0, opCount = 0;
    memset(uses, 0, sizeof(uses));
    for(u32 i = 0; i < list.count; ++i) {
        const ListFile& file = list.files[i];
        sourceOf[i] = installNoSource;
        if(!IsTaken(file)) continue;
        StoredFile stored;
        const Client::DownloadState ret = StoreFile(work, file, stored);
        if(ret != Client::DOWNLOAD_DONE) return ret;
        u32 s = 0;
        while(s < sourceCount && strncmp(sources[s].name, stored.stored, sizeof(stored.stored)) != 0) ++s;
        if(s == sourceCount) {
            if(sourceCount == InstallHeader::maxSources) return Client::DOWNLOAD_NOANSWER;
            memset(&sources[s], 0, sizeof(InstallSource));
            strncpy(sources[s].name, stored.stored, sizeof(sources[s].name) - 1);
            sources[s].size = file.size;
            ++sourceCount;
        }
        sourceOf[i] = static_cast<u16>(s);
        if(IsBundle(file)) {
            const u32 count = CountBundleFiles(stored.stored);
            if(count == 0 || count > InstallHeader::maxOps) return Client::DOWNLOAD_NOANSWER;
            opCount += count;
            uses[s] = 2;
        }
        else {
            ++opCount;
            if(uses[s] < 2) ++uses[s];
        }
    }
    if(opCount == 0 || opCount > InstallHeader::maxOps) return Client::DOWNLOAD_NOANSWER;

    const u32 size = sizeof(InstallHeader) + sourceCount * sizeof(InstallSource) + opCount * sizeof(InstallOp);
    const u32 blockSize = nw4r::ut::RoundUp(size, 0x20);
    u8* block = static_cast<u8*>(RKNetSOAlloc(0, blockSize));
    if(block == nullptr) return Client::DOWNLOAD_NOSPACE;
    memset(block, 0, blockSize);
    InstallHeader& head = *reinterpret_cast<InstallHeader*>(block);
    InstallSource* listSources = reinterpret_cast<InstallSource*>(block + sizeof(InstallHeader));
    InstallOp* ops = reinterpret_cast<InstallOp*>(listSources + sourceCount);
    memcpy(listSources, sources, sourceCount * sizeof(InstallSource));

    u32 made = 0;
    bool isRight = true;
    for(u32 i = 0; isRight && i < list.count; ++i) {
        if(sourceOf[i] == installNoSource) continue;
        const ListFile& file = list.files[i];
        const bool isOwn = file.region == launcherOwnRegion; //the launcher's own files: it puts them in place last, whatever their place here
        const bool isLaunchers = file.region == launcherRegion || isOwn;
        if(IsBundle(file)) isRight = AddBundleOps(ops, made, opCount, sources[sourceOf[i]].name, sourceOf[i], isLaunchers, isOwn ? INSTALL_LAUNCHER : 0);
        else if(isLaunchers || made >= opCount) isRight = false; //(the launcher's files only come in bundles: their paths are longer than a list entry's)
        else {
            char path[sizeof(file.path) + 1];
            memcpy(path, file.path, sizeof(file.path));
            path[sizeof(file.path)] = '\0';
            InstallOp& op = ops[made++];
            isRight = GetCardPath(op.target, sizeof(op.target), path);
            op.source = sourceOf[i];
            op.flags = uses[sourceOf[i]] == 1 ? INSTALL_WHOLE : 0;
            op.offset = 0;
            op.size = file.size;
        }
    }
    Client::DownloadState ret = Client::DOWNLOAD_NOANSWER; //a list that this can't make an install of: announce.ps1 doesn't make such
    if(isRight && made == opCount) {
        //the two files that say which beta the pack is change last, right after each other
        MoveLast(ops, opCount, PUL_PACK_FOLDER "/Binaries/CodeR.pul");
        MoveLast(ops, opCount, PUL_PACK_FOLDER "/Binaries/Version.txt");
        head.magic = InstallHeader::goodMagic;
        head.version = 1;
        head.number = work.root.number;
        head.base = Storage::GetPackVersion();
        memcpy(head.name, work.root.name, sizeof(head.name));
        head.sourceCount = static_cast<u16>(sourceCount);
        head.opCount = static_cast<u16>(opCount);
        head.totalSize = size;
        SHA256Context sha;
        SHA256Init(&sha);
        SHA256Update(&sha, block + installHashStart, size - installHashStart);
        memcpy(head.hash, SHA256Final(&sha), SHA256_DIGEST_SIZE);

        //written, and read once more: a card can lose what it was given
        ret = Client::DOWNLOAD_NOSPACE;
        if(Storage::WriteInstall(block, size)) {
            const s32 fd = Storage::Open(installFile, false);
            bool isSame = fd >= 0;
            for(u32 at = 0; isSame && at < size;) {
                const u32 chunk = Min(size - at, tcpChunk);
                isSame = Storage::Read(fd, ring, chunk) == static_cast<s32>(chunk) && memcmp(ring, block + at, chunk) == 0;
                at += chunk;
            }
            if(fd >= 0) Storage::Close(fd);
            if(isSame) ret = Client::DOWNLOAD_DONE;
            else Storage::Delete(installFile);
        }
    }
    RKNetSOFree(0, block, blockSize);
    if(ret != Client::DOWNLOAD_DONE) return ret;
    Storage::CleanUp();
    downloadedNumber = work.root.number;
    OS::Report("Pulsar: update: %s is ready for the launcher to install (%d files from %d stored ones)\n", work.root.name, opCount, sourceCount);
    return Client::DOWNLOAD_DONE;
}

static Client::DownloadState DownloadBeta(DownloadWork& work) {
    if(!Ask(work, MESSAGE_ROOT, &ReadRoot) || !IsReleaseOfNewest(work.root)) return Client::DOWNLOAD_NOANSWER;
    const bool isRight = IsRightRelease(work.root);
    if(!isRight && !Storage::CanInstall()) return Client::DOWNLOAD_NOANSWER;
    if(!Storage::MakeFolder()) return Client::DOWNLOAD_NOSPACE;
    const u32 listSize = work.root.listSize;
    const u32 sourcesSize = Storage::CanInstall() ? InstallHeader::maxSources * sizeof(InstallSource) : 0;
    const u32 bufferSize = ringParts * partSize + nw4r::ut::RoundUp(listSize, 0x20) + sizeof(State) + sourcesSize;
    ring = static_cast<u8*>(RKNetSOAlloc(0, bufferSize));
    if(ring == nullptr) return Client::DOWNLOAD_NOSPACE;
    List* list = reinterpret_cast<List*>(ring + ringParts * partSize);
    State* state = reinterpret_cast<State*>(ring + ringParts * partSize + nw4r::ut::RoundUp(listSize, 0x20));
    InstallSource* sources = reinterpret_cast<InstallSource*>(reinterpret_cast<u8*>(state) + sizeof(State));
    Transfer transfer;
    SHA256Init(&transfer.sha);
    transfer.done = 0;
    Client::DownloadState ret = GetFile(work, work.root.listHash, listSize, reinterpret_cast<u8*>(list), -1, transfer);
    downloadDone = downloadMoved = movedTcp = movedUdp = 0; //the list doesn't count
    downloadStart = GetMs();
    const u32 tracksToo = downloadTotal > news.betaNeeded ? downloadTotal - news.betaNeeded : 0; //the track update's bytes, which come after this
    if(ret == Client::DOWNLOAD_DONE) {
        isInstall = IsList(*list, listSize, work.root.number) && CanInstallFrom(*list);
        if(!IsList(*list, listSize, work.root.number) || (!isInstall && !isRight)) ret = Client::DOWNLOAD_NOANSWER;
        else {
            downloadTotal = GetNeeded(*list, true) + tracksToo; //what comes over the network: as the window said before (Measure)
            if(isInstall && !HasRoom(*list, tracksToo)) ret = Client::DOWNLOAD_NOSPACE;
            else ret = isInstall ? StoreInstall(work, *list, sources) : StoreFiles(work, *list, *state);
        }
    }
    if(ret == Client::DOWNLOAD_DONE && !wantsTracks) NoteSpeed();
    CloseTcp(work);
    RKNetSOFree(0, ring, bufferSize);
    ring = nullptr;
    return ret;
}

//---------------- a track update (Tracks/TrackUpdate.hpp) ----------------

//Whether the list is the root's, and both are from a project manager of the pack: the certificate in it is signed with the pack's own key, the root with the certificate's.
//And whether it only has what a track update may have: a wrong one must not get any further than this
static bool IsTrackList(Work& work, const Tracks::List& list, u32 size) {
    const Tracks::Root& root = work.trackRoot;
    const Tracks::Certificate& certificate = list.certificate;
    if(size < Tracks::listHeaderSize || list.magic != Tracks::List::goodMagic || list.format != 1 || list.revision != root.revision || list.channel != Tracks::serverChannel
        || list.certificateSize != sizeof(Tracks::Certificate) || list.fileCount == 0 || list.fileCount > Tracks::maxFiles || list.notesSize > 0x10000
        || size != Tracks::listHeaderSize + list.fileCount * sizeof(Tracks::ListFile) + list.notesSize) return false;
    if(certificate.magic != Tracks::Certificate::goodMagic || certificate.format != 1 || certificate.channel != Tracks::serverChannel || (certificate.rights & 1) == 0
        || !IsSignedBy(work, updateKey, &certificate, Tracks::certificateSigned, certificate.signature)
        || !IsSignedBy(work, certificate.key, &root, sizeof(Tracks::Root), work.trackSignature)) {
        OS::Report("Pulsar: tracks: an update that isn't signed by one of the pack's project managers\n");
        return false;
    }
    for(u32 i = 0; i < list.fileCount; ++i) {
        const Tracks::ListFile& file = list.files[i];
        if((file.kind != 1 && file.kind != 2) || file.size > 64 * 1024 * 1024 || (file.kind == 2 && file.size != 0) || !Tracks::IsTrackPath(file.path, sizeof(file.path))) return false;
    }
    return true;
}

//(What is gone: always. A zip that was unpacked over an older pack leaves the ghosts and songs of tracks that are no longer there)
static bool IsTrackFileTaken(const Tracks::ListFile& file) { return file.kind == 2 || file.since > Storage::GetPackRevision(); }

//The newest track update's root and list, checked: the list in a block of the network's heap (listSize bytes, up to the next 0x20), or nullptr
static Tracks::List* GetTrackList(DownloadWork& work, bool& hasAnswered) {
    hasAnswered = false;
    if(!Ask(work, MESSAGE_ROOT, &ReadTrackRoot)) return nullptr;
    const Tracks::Root& root = work.trackRoot;
    if(root.magic == 0 || root.revision <= Storage::GetTrackRevision()) {
        hasAnswered = true;
        OS::Report("Pulsar: tracks: the newest is %d, this is %d\n", root.magic == 0 ? 0 : root.revision, Storage::GetTrackRevision());
        return nullptr;
    }
    if(root.listSize < Tracks::listHeaderSize || root.listSize > Tracks::listSizeMax) return nullptr;
    const u32 bufferSize = nw4r::ut::RoundUp(root.listSize, 0x20);
    Tracks::List* list = static_cast<Tracks::List*>(RKNetSOAlloc(0, bufferSize));
    if(list == nullptr) return nullptr;
    Transfer transfer;
    SHA256Init(&transfer.sha);
    transfer.done = 0;
    if(GetFile(work, root.listHash, root.listSize, reinterpret_cast<u8*>(list), -1, transfer) == Client::DOWNLOAD_DONE && IsTrackList(work, *list, root.listSize)) {
        hasAnswered = true;
        return list;
    }
    RKNetSOFree(0, list, bufferSize);
    return nullptr;
}

static void FreeTrackList(const Work& work, Tracks::List* list) { RKNetSOFree(0, list, nw4r::ut::RoundUp(work.trackRoot.listSize, 0x20)); }

//Whether this pack can have it: its folder's tracks are new enough to put it on, and so is the code, or the beta that comes with it
static bool CanUseTracks(const Tracks::Root& root, u32 beta) {
    if(Storage::GetPackRevision() >= root.oldest && beta >= root.oldestBeta) return true;
    OS::Report("Pulsar: tracks: revision %d needs a pack with revision %d and beta %d\n", root.revision, root.oldest, root.oldestBeta);
    return false;
}

static Client::DownloadState StoreTracks(DownloadWork& work, const Tracks::List& list) {
    u32 count = 0;
    for(u32 i = 0; i < list.fileCount; ++i) count += IsTrackFileTaken(list.files[i]);
    const u32 size = Tracks::GetStateSize(count);
    Tracks::State* state = static_cast<Tracks::State*>(RKNetSOAlloc(0, size));
    if(state == nullptr) return Client::DOWNLOAD_NOSPACE;
    memset(state, 0, size);
    state->magic = Tracks::State::goodMagic;
    state->version = 1;
    state->fileCount = static_cast<u16>(count);
    state->revision = work.trackRoot.revision;
    state->base = Storage::GetPackRevision();
    state->fingerprint = work.trackRoot.fingerprint;
    state->oldestBeta = work.trackRoot.oldestBeta;
    memcpy(state->name, work.trackRoot.name, sizeof(state->name));
    for(u32 i = 0, made = 0; i < list.fileCount; ++i) {
        const Tracks::ListFile& file = list.files[i];
        if(!IsTrackFileTaken(file)) continue;
        Tracks::StoredFile& stored = state->files[made++];
        memcpy(stored.name, file.sha256, sizeof(stored.name));
        stored.flags = file.kind == 2 || file.size == 0 ? 1 : 0; //an empty file is a place without a track
        stored.size = file.size;
        memcpy(stored.path, file.path, sizeof(stored.path));
    }
    NET::SHA1Context sha1;
    NET::SHA1Init(&sha1);
    NET::SHA1Update(&sha1, reinterpret_cast<const u8*>(state) + Tracks::stateHashStart, size - Tracks::stateHashStart);
    NET::SHA1GetDigest(&sha1, state->sha1);

    Client::DownloadState ret = Client::DOWNLOAD_NOSPACE;
    if(Storage::NoteTracks(*state)) {
        ret = Client::DOWNLOAD_DONE;
        for(u32 i = 0; i < list.fileCount && ret == Client::DOWNLOAD_DONE; ++i) {
            const Tracks::ListFile& file = list.files[i];
            if(!IsTrackFileTaken(file) || file.kind == 2 || file.size == 0) continue;
            if(Storage::IsTrackFileInUse(file.sha256, file.size)) continue; //hashed when it came: again each time, that would be minutes on an SD card once there are hundreds of MB
            ListFile wanted; //as a beta's list has it
            memset(&wanted, 0, sizeof(ListFile));
            wanted.kind = 2;
            wanted.size = file.size;
            memcpy(wanted.sha256, file.sha256, sizeof(wanted.sha256));
            StoredFile stored;
            ret = StoreFile(work, wanted, stored);
        }
    }
    if(ret == Client::DOWNLOAD_DONE) {
        void* check = RKNetSOAlloc(0, size);
        if(check == nullptr || !Storage::UseTracks(*state, check)) ret = Client::DOWNLOAD_NOSPACE;
        else {
            downloadedRevision = state->revision;
            OS::Report("Pulsar: tracks: %s is ready for the next start\n", state->name);
        }
        if(check != nullptr) RKNetSOFree(0, check, size);
    }
    RKNetSOFree(0, state, size);
    return ret;
}

//The same data under another name before it, a song of two arenas for one: it is downloaded and stored once
static bool IsTrackFileTwice(const Tracks::List& list, u32 idx) {
    const Tracks::ListFile& file = list.files[idx];
    const u32 start = *reinterpret_cast<const u32*>(file.sha256);
    for(u32 i = 0; i < idx; ++i) {
        const Tracks::ListFile& other = list.files[i];
        if(*reinterpret_cast<const u32*>(other.sha256) == start && other.kind != 2 && IsTrackFileTaken(other) && memcmp(other.sha256, file.sha256, SHA256_DIGEST_SIZE) == 0) return true;
    }
    return false;
}

static u32 GetTracksNeeded(const Tracks::List& list, bool withoutStored) {
    u32 needed = 0;
    for(u32 i = 0; i < list.fileCount; ++i) {
        const Tracks::ListFile& file = list.files[i];
        if(!IsTrackFileTaken(file) || file.kind == 2 || IsTrackFileTwice(list, i)) continue;
        needed += file.size;
        if(!withoutStored) continue;
        char name[16];
        GetStoredName(name, file.sha256);
        needed -= GetStoredLength(name, file.size);
    }
    return needed;
}

static Client::DownloadState DownloadTracks(DownloadWork& work) {
    if(!Storage::MakeTracksFolder()) return Client::DOWNLOAD_NOSPACE;
    Storage::MakeFolder(); //the restart's note and the speed's are in the other one (Restart, NoteSpeed), which a beta's download makes
    bool hasAnswered;
    Tracks::List* list = GetTrackList(work, hasAnswered);
    if(list == nullptr) return isStopAsked ? Client::DOWNLOAD_STOPPED : Client::DOWNLOAD_NOANSWER;
    if(!CanUseTracks(work.trackRoot, downloadedNumber > ownNumber ? downloadedNumber : ownNumber)) { //the beta that starts next: a newer track update than the check's can need another
        FreeTrackList(work, list);
        CloseTcp(work);
        return Client::DOWNLOAD_NOANSWER;
    }
    Client::DownloadState ret = Client::DOWNLOAD_NOSPACE;
    ring = static_cast<u8*>(RKNetSOAlloc(0, ringParts * partSize));
    if(ring != nullptr) {
        if(!wantsBeta) {
            downloadDone = downloadMoved = movedTcp = movedUdp = 0; //the list doesn't count
            downloadStart = GetMs();
            downloadTotal = 0;
        }
        const u32 needed = GetTracksNeeded(*list, true);
        downloadTotal = (wantsBeta ? downloadDone : 0) + needed;
        if(HasFree(needed / 1024 + 1024)) ret = StoreTracks(work, *list);
        RKNetSOFree(0, ring, ringParts * partSize);
        ring = nullptr;
    }
    FreeTrackList(work, list);
    if(ret == Client::DOWNLOAD_DONE) NoteSpeed();
    CloseTcp(work);
    return ret;
}

//The newer beta, the newer tracks, or one after the other: the game only starts again once
static Client::DownloadState Download(DownloadWork& work) {
    Client::DownloadState ret = Client::DOWNLOAD_DONE;
    if(wantsBeta && downloadedNumber != newNumber) ret = DownloadBeta(work);
    if(ret != Client::DOWNLOAD_DONE || !wantsTracks) return ret;
    askedPack = Tracks::serverChannel;
    isTracksDownload = true;
    ret = DownloadTracks(work);
    askedPack = serverPack;
    isTracksDownload = false;
    return ret;
}

//The newest track update: what this pack still needs of it, and its notes, the newest first. beta: this one, or the one that the player can download with it. notes: where its
//notes go
enum TrackNotes {
    TRACKNOTES_FIRST, //the news is about the tracks alone
    TRACKNOTES_BEHIND, //behind those of the beta that is downloaded with them
    TRACKNOTES_NONE //the news is a beta that this pack can't download: the window only says that it is out. The tracks come when the player goes online (NeedsTracks)
};
static void CheckTracks(DownloadWork& work, u32 beta, TrackNotes notes) {
    askedPack = Tracks::serverChannel;
    isTracksDownload = true;
    bool hasAnswered;
    Tracks::List* list = GetTrackList(work, hasAnswered);
    if(hasAnswered) hasAnswer = true;
    if(list != nullptr) {
        const Tracks::Root& root = work.trackRoot;
        if(CanUseTracks(root, beta)) {
            newRevision = root.revision;
            tracksBeta = root.oldestBeta;
            memcpy(newTracksName, root.name, sizeof(newTracksName));
            newTracksName[Client::nameMax] = '\0';
            tracksSize = GetTracksNeeded(*list, false);
            tracksNeeded = GetTracksNeeded(*list, true);
            tracksSeconds = GuessSeconds(tracksNeeded, work.tcp >= 0);
            if(tracksNeeded == 0) tracksNeeded = 1; //all there already, from a download that was stopped at its end
            if(tracksSize == 0) tracksSize = 1;
            OS::Report("Pulsar: tracks: the newest is %d, this is %d: %d KB to download\n", root.revision, Storage::GetTrackRevision(), tracksNeeded / 1024);
            const u8* at = reinterpret_cast<const u8*>(&list->files[list->fileCount]);
            const u8* end = at + list->notesSize;
            bool isFirst = notes == TRACKNOTES_FIRST;
            while(notes != TRACKNOTES_NONE && at + sizeof(Tracks::Note) <= end) {
                const Tracks::Note& note = *reinterpret_cast<const Tracks::Note*>(at);
                const char* name = reinterpret_cast<const char*>(at + sizeof(Tracks::Note));
                at += sizeof(Tracks::Note) + ((note.nameLength + note.textLength + 3) & ~3);
                if(at > end || note.nameLength > Client::nameMax || note.textLength > Client::longTextMax || note.revision <= Storage::GetTrackRevision()) break;
                char* toName = news.name;
                char* toText = news.text;
                if(!isFirst) {
                    if(work.olderCount >= Client::maxOlder) break;
                    DownloadWork::Note& older = work.older[work.olderCount++];
                    toName = older.name;
                    toText = older.text;
                }
                isFirst = false;
                memcpy(toName, name, note.nameLength);
                toName[note.nameLength] = '\0';
                memcpy(toText, name + note.nameLength, note.textLength);
                toText[note.textLength] = '\0';
            }
        }
        FreeTrackList(work, list);
    }
    CloseTcp(work);
    askedPack = serverPack;
    isTracksDownload = false;
}

//What this pack still needs of the release and about how long that takes, from its list (TCP if it can, which says which way the download goes). isRight:
//the release can run on top of this pack; if not, the launcher's way is the only one, and the list says whether that goes
static void Measure(DownloadWork& work, bool isRight) {
    const u32 listSize = work.root.listSize;
    const u32 bufferSize = nw4r::ut::RoundUp(listSize, 0x20);
    List* list = static_cast<List*>(RKNetSOAlloc(0, bufferSize));
    if(list == nullptr) return;
    Transfer transfer;
    SHA256Init(&transfer.sha);
    transfer.done = 0;
    if(GetFile(work, work.root.listHash, listSize, reinterpret_cast<u8*>(list), -1, transfer) == Client::DOWNLOAD_DONE && IsList(*list, listSize, work.root.number)) {
        isInstall = CanInstallFrom(*list);
        if(isInstall || isRight) {
            news.isInstall = isInstall;
            if(isInstall) news.downloadSize = GetNeeded(*list, false);
            news.neededSize = GetNeeded(*list, true);
            news.seconds = GuessSeconds(news.neededSize, work.tcp >= 0);
            OS::Report("Pulsar: update: %d of %d KB to download, about %d s%s\n", news.neededSize / 1024, news.downloadSize / 1024, news.seconds, isInstall ? ", for the launcher to install" : "");
        }
    }
    CloseTcp(work);
    RKNetSOFree(0, list, bufferSize);
}

//Where the game can't download any (the native PC version, whose launcher brings them before it starts the game): only whether there are newer tracks, for the window that comes
//before the player goes online (UpdatePage::OpenBeforeOnline)
static void NoteTracksElsewhere(DownloadWork& work) {
    askedPack = Tracks::serverChannel;
    if(Ask(work, MESSAGE_ROOT, &ReadTrackRoot) && work.trackRoot.magic != 0 && work.trackRoot.revision > Storage::GetTrackRevision()) {
        newRevision = work.trackRoot.revision;
        tracksBeta = 0;
        snprintf(newTracksName, sizeof(newTracksName), "Track Update %d", newRevision);
        tracksSize = tracksNeeded = 0;
        OS::Report("Pulsar: tracks: the newest is %d, this is %d, and the game can't download it itself\n", newRevision, Storage::GetTrackRevision());
    }
    askedPack = serverPack;
}

static void AddTracksToNews() {
    strcpy(news.tracksName, newTracksName);
    news.downloadSize += tracksSize;
    news.neededSize += tracksNeeded;
    news.seconds += tracksSeconds;
}

static void Check(DownloadWork& work) {
    if(!Ask(work, MESSAGE_ASK, &ReadNews, 6000, 1, formatWanted)) return;
    hasAnswer = true;
    news.downloadSize = news.neededSize = news.seconds = news.betaNeeded = 0;
    news.isInstall = false;
    news.isTracksOnly = false;
    news.tracksName[0] = '\0';
    if(newNumber == 0) {
        if(!Storage::IsPossible()) {
            NoteTracksElsewhere(work);
            return;
        }
        CheckTracks(work, ownNumber, TRACKNOTES_FIRST);
        if(newRevision == 0) return;
        news.isTracksOnly = true;
        news.link[0] = '\0';
        AddTracksToNews();
        if(!isStopAsked) hasNews = true;
        else hasAnswer = false; //again when the player is back
        return;
    }
    if(Storage::IsPossible() && Ask(work, MESSAGE_ROOT, &ReadRoot) && IsReleaseOfNewest(work.root)) {
        const bool isRight = IsRightRelease(work.root);
        if(isRight) news.downloadSize = news.neededSize = work.root.bytes[GetRegionIndex()];
        if(isRight || Storage::CanInstall()) Measure(work, isRight); //(a beta that can't run on top of this pack: perhaps the launcher can install it)
    }
    //what changed in the betas in between, newest first, 20 questions at most (not every beta is announced). A server from before PAST doesn't answer
    //the first one: then a second (one question, no second try: a lost answer is a page less), and no more. In Dolphin that second is several
    //(its network waits in real time), a reason to have the server answer PAST
    for(u32 number = newNumber - 1, asked = 0; number > ownNumber && work.olderCount < Client::maxOlder - 3 && asked < 20 && !isStopAsked; --number, ++asked) { //(3: a track update's)
        askedNumber = number;
        if(!Ask(work, MESSAGE_PAST, &ReadPast, 1000, 2, number, formatWanted)) break;
    }
    if(work.olderCount != 0) OS::Report("Pulsar: update: what changed in %d betas before it\n", work.olderCount);
    news.betaNeeded = news.neededSize;
    if(!Storage::IsPossible() && !isStopAsked) NoteTracksElsewhere(work);
    else if(!isStopAsked) {
        const bool isDownloadable = news.downloadSize != 0;
        CheckTracks(work, isDownloadable ? newNumber : ownNumber, isDownloadable ? TRACKNOTES_BEHIND : TRACKNOTES_NONE);
        if(newRevision != 0 && isDownloadable) AddTracksToNews(); //(else the player gets it by itself, before going online: NeedsTracks)
    }
    if(!isStopAsked) hasNews = true;
    else hasAnswer = false; //again when the player is back
}

//---------------- the thread ----------------

//Wi-Fi takes a few seconds after the console has started. SOStartup would wait as well, but it can't be stopped when the player goes online
static bool WaitForConnection() {
    for(int i = 0; i < 600 && !isStopAsked; ++i) {
        const s32 status = NCDGetLinkStatus();
        if(status != 1 && status != -8) return status >= 0 && status != 2; //1: not connected yet, -8: busy, 2: there is no connection to wait for
        SleepMs(100);
    }
    return false;
}

static void CloseLibrary(bool isStarted) {
    for(int i = 0; isStarted && i < 100; ++i) { //it can be busy for a moment
        const s32 error = SOCleanup();
        if(error != -10 && error != -26) break;
        SleepMs(50);
    }
    if(SOFinish() == 0) return;
    //An error of IOS can leave the library "starting" for good: the game couldn't go online any more until the console restarts. The game's next try
    //starts from nothing instead
    SOWork* library = SOiGetSysWork();
    if(library->device >= 0) IOS::Close(library->device);
    library->device = -1;
    library->users = -2;
    SOFinish();
}

static void Talk(Work& work, const char* host, u16 port) {
    const SOHost* found = SOGetHostByName(host);
    if(found == nullptr || found->addressLength != 4 || found->addresses[0] == nullptr) return;
    work.server.length = sizeof(SOAddress);
    work.server.family = 2; //internet, as in SOSocket, whose other 2 is UDP
    work.server.port = port;
    work.server.ip = *found->addresses[0];
    work.socket = SOSocket(2, 2, 0);
    if(work.socket < 0) return;
    if(job == JOB_CHECK) Check(static_cast<DownloadWork&>(work));
    else downloadState = Download(static_cast<DownloadWork&>(work));
    CloseTcp(work);
    SOClose(work.socket);
}

static void* Run(void* arg) {
    Work& work = *static_cast<Work*>(arg);
    work.tcp = -1;
    static_cast<DownloadWork&>(work).olderCount = 0;
    if(job == JOB_CHECK) {
        Storage::LogStart(ownNumber);
        Storage::CleanUpTracks(isStopAsked);
    }
    const char* host;
    u16 port;
    if(DirectJoin::GetTraversalServer(host, port)) {
        const bool isSuspended = NWC24SuspendScheduler() >= 0;
        if(WaitForConnection()) {
            const SOConfig config = { RKNetSOAlloc, RKNetSOFree };
            if(SOInit(&config) == 0) { //else the game has it
                const bool isStarted = SOStartup() == 0;
                if(isStarted && !isStopAsked) Talk(work, host, port);
                CloseLibrary(isStarted);
            }
        }
        if(isSuspended) NWC24ResumeScheduler();
        if(job == JOB_CHECK && !hasAnswer) OS::Report("Pulsar: update: %s\n", isStopAsked ? "stopped, the game goes online" : "no answer");
    }
    if(job == JOB_DOWNLOAD) {
        if(downloadState == Client::DOWNLOAD_RUNNING) downloadState = Client::DOWNLOAD_NOANSWER;
        if(isStopAsked && downloadState != Client::DOWNLOAD_DONE) downloadState = Client::DOWNLOAD_STOPPED;
        OS::Report("Pulsar: update: the download ended with %d, %d of %d bytes (%d KB over TCP, %d KB over UDP, %d ms)\n", downloadState, downloadDone, downloadTotal,
            movedTcp / 1024, movedUdp / 1024, GetMs() - downloadStart);
    }
    isFinished = true;
    return nullptr;
}

static void NoteCheckEnd();

//The notes of the betas in between that an answered check brought, out of its work memory into a block of their size; without any, the block of the check
//before goes. Main thread only: the system heap is not safe on two threads
static void KeepOlder(const DownloadWork& check) {
    EGG::Heap* heap = RKSystem::mInstance.EGGSystem;
    olderCount = 0;
    if(olderBlock != nullptr) {
        EGG::Heap::free(olderBlock, heap);
        olderBlock = nullptr;
    }
    const u32 count = check.olderCount <= Client::maxOlder ? check.olderCount : 0;
    if(count == 0) return;
    u32 size = sizeof(u32) + count * sizeof(Client::OlderNote);
    for(u32 i = 0; i < count; ++i) size += strlen(check.older[i].name) + strlen(check.older[i].text) + 2;
    OlderBlock* block = static_cast<OlderBlock*>(EGG::Heap::alloc(size, 4, heap));
    if(block == nullptr) return; //then the newest beta's notes alone
    char* text = reinterpret_cast<char*>(&block->notes[count]);
    for(u32 i = 0; i < count; ++i) {
        block->notes[i].name = text;
        strcpy(text, check.older[i].name);
        text += strlen(text) + 1;
        block->notes[i].text = text;
        strcpy(text, check.older[i].text);
        text += strlen(text) + 1;
    }
    block->count = count;
    olderBlock = block;
    olderCount = count;
}

//Waits for the thread's end and gives its memory back. Both threads that do it can come at the same time: only one gets the block. The game's network
//thread (Stop) can't take a check's notes over: without any the answer stands, with some the check is asked again when the player is back, as one it stopped
static void Collect(bool isMainThread) {
    const int level = OS::DisableInterrupts();
    Work* ended = work;
    work = nullptr;
    OS::RestoreInterrupts(level);
    if(ended == nullptr) return;
    OSJoinThread(&ended->thread, nullptr);
    if(job == JOB_CHECK && hasAnswer) {
        const DownloadWork& check = *static_cast<const DownloadWork*>(ended);
        if(isMainThread) KeepOlder(check);
        else if(check.olderCount == 0) olderCount = 0;
        else hasAnswer = hasNews = false;
    }
    RKNetSOFree(0, ended, workSize);
    if(job == JOB_CHECK) NoteCheckEnd();
    if(job == JOB_CHECK) checkState = hasAnswer ? CHECK_OVER : isByHand ? stateBefore : isStopAsked ? CHECK_WAITING : CHECK_OVER;
    job = JOB_NONE;
}

static bool StartThread(Job newJob, u32 size) {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if(!ReadOwnVersion() || work != nullptr || job != JOB_NONE || controller == nullptr || controller->taskThread->isTaskExist()) return false; //the game's own network thread is at work
    Work* made = static_cast<Work*>(RKNetSOAlloc(0, size));
    if(made == nullptr) return false;
    isStopAsked = false;
    isFinished = false;
    if(!OSCreateThread(&made->thread, Run, made, made->stack + sizeof(made->stack), sizeof(made->stack), 24, 0)) { //the game's main thread is 16
        RKNetSOFree(0, made, size);
        return false;
    }
    job = newJob;
    workSize = size;
    work = made;
    OSResumeThread(&made->thread);
    return true;
}

bool Client::GetOwnName(wchar_t* name) {
    const bool isKnown = ReadOwnVersion();
    for(u32 i = 0; i <= nameMax; ++i) name[i] = static_cast<u8>(news.ownName[i]);
    return isKnown;
}

u32 Client::GetOwnNumber() { return ReadOwnVersion() ? ownNumber : 0; }

void Client::Update() {
    if(job != JOB_NONE && isFinished) Collect(true);
}

void Client::CheckOnce() {
    Update();
    if(checkState != CHECK_WAITING || job != JOB_NONE) return;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if(controller == nullptr || controller->taskThread->isTaskExist()) return;
    isByHand = false;
    checkState = StartThread(JOB_CHECK, sizeof(DownloadWork)) ? CHECK_RUNNING : CHECK_OVER;
}

bool Client::StartCheck() {
    Update();
    if(job == JOB_CHECK) return true;
    hasAnswer = false;
    hasNews = false;
    newNumber = 0;
    newRevision = 0;
    isTcpRefused = false; //perhaps the server has the port by now
    if(!StartThread(JOB_CHECK, sizeof(DownloadWork))) return false;
    stateBefore = checkState;
    isByHand = true;
    checkState = CHECK_RUNNING;
    return true;
}

Client::Answer Client::GetAnswer() { return !hasAnswer ? ANSWER_NONE : newNumber == 0 && newRevision == 0 ? ANSWER_NEWEST : ANSWER_NEWER; }

bool Client::IsDownloaded() {
    if(downloadState != DOWNLOAD_DONE || (newNumber == 0 && newRevision == 0)) return false;
    return (newNumber == 0 || downloadedNumber == newNumber) && (newRevision == 0 || downloadedRevision == newRevision);
}

static u32 lastCheckMs = 0; //when the last check ended, with an answer or without; 0: none yet
static void NoteCheckEnd() {
    lastCheckMs = GetMs();
    if(lastCheckMs == 0) lastCheckMs = 1;
}
bool Client::IsAnswerOld() { return lastCheckMs != 0 && GetMs() - lastCheckMs > 10 * 60 * 1000; }

bool Client::NeedsTracks() { return newRevision != 0 && newRevision != Storage::GetFailedRevision() && job == JOB_NONE; }

//The newest tracks need the newer beta's code: then both are downloaded, also when the player only wants to go online. (The check only takes such tracks if this pack can download
//that beta: CheckTracks)
static bool AreTracksForNewerBeta() { return newRevision != 0 && newNumber != 0 && tracksBeta > ownNumber; }

void Client::GetTracksNews(News& to) {
    memset(&to, 0, sizeof(News));
    strcpy(to.name, newTracksName);
    strcpy(to.tracksName, newTracksName);
    strcpy(to.ownName, news.ownName);
    to.isTracksOnly = true;
    const bool isWithBeta = AreTracksForNewerBeta();
    if(isWithBeta) to.isInstall = news.isInstall;
    if(downloadedRevision == newRevision && (!isWithBeta || downloadedNumber == newNumber)) return; //it is there already, and only has to be started
    to.downloadSize = isWithBeta ? news.downloadSize : tracksSize;
    to.neededSize = isWithBeta ? news.neededSize : tracksNeeded;
    to.seconds = isWithBeta ? news.seconds : tracksSeconds;
}

void Client::Stop() {
    if(work == nullptr) return;
    isStopAsked = true;
    Collect(false);
}

//RKNet::Controller::MainLoop's first call, on the game's network thread, which starts when the player goes online
static void StopBeforeNetwork(void* nwc24Mgr) {
    Client::Stop();
    RKNetSuspendScheduler(nwc24Mgr);
}
kmCall(0x80657520, StopBeforeNetwork);

const Client::News* Client::GetNews() {
    if(!hasNews || job != JOB_NONE) return nullptr; //not before the check's thread is gone: the download needs the library
    return &news;
}

void Client::SetNewsShown() { hasNews = false; }

u32 Client::GetOlderCount() { return olderBlock == nullptr ? 0 : olderCount; }

Client::OlderNote Client::GetOlder(u32 index) {
    if(olderBlock != nullptr && index < olderCount) return olderBlock->notes[index];
    const OlderNote none = { "", "" };
    return none;
}

bool Client::StartDownload(bool isTracksOnly) {
    downloadDone = downloadMoved = 0;
    spaceNeededKb = spaceFreeKb = 0;
    wantsBeta = isTracksOnly ? AreTracksForNewerBeta() : !news.isTracksOnly;
    wantsTracks = isTracksOnly || news.tracksName[0] != '\0';
    downloadTotal = isTracksOnly && !wantsBeta ? tracksNeeded : news.neededSize != 0 ? news.neededSize : news.downloadSize;
    downloadStart = GetMs();
    downloadState = DOWNLOAD_RUNNING;
    if(StartThread(JOB_DOWNLOAD, sizeof(DownloadWork))) return true;
    downloadState = DOWNLOAD_NOANSWER;
    return false;
}

void Client::StopDownload() { isStopAsked = true; }

Client::DownloadState Client::GetDownload(u32& done, u32& total) {
    done = downloadDone;
    total = downloadTotal;
    return downloadState;
}

u32 Client::GetSecondsLeft() {
    const u32 moved = downloadMoved;
    const u32 ms = GetMs() - downloadStart;
    if(downloadState != DOWNLOAD_RUNNING || moved < 256 * 1024 || ms < 1500) return 0;
    const u32 rate = moved / ms; //bytes a ms
    const u32 done = downloadDone, total = downloadTotal;
    if(rate == 0 || total <= done) return 0;
    return 1 + (total - done) / rate / 1000;
}

bool Client::GetSpace(u32& neededKb, u32& freeKb) {
    neededKb = spaceNeededKb;
    freeKb = spaceFreeKb;
    return neededKb != 0;
}

bool Client::IsBusy() { return job != JOB_NONE; }

}//namespace Update
}//namespace Pulsar
