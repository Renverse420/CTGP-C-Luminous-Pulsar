#include <core/rvl/OS/OS.hpp>
#include <core/rvl/OS/OSthread.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/rvl/ipc/ipc.hpp>
#include <core/rvl/NET/NETDigest.hpp>
#include <core/egg/Thread.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <Network/RSA.hpp>
#include <Network/SHA256.hpp>
#include <Update/CodeVersion.hpp>
#include <Update/UpdateKey.hpp>
#include <Update/UpdateStorage.hpp>
#include <Update/UpdateClient.hpp>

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
    u32 wanted;
    u32 got;
};
s32 SOInit(const SOConfig* config); //801ebec0
s32 SOFinish(); //801ec088
s32 SOStartup(); //801ec184 waits for the connection, a minute at most
s32 SOCleanup(); //801ec5b8
SOWork* SOiGetSysWork(); //801ec768
s32 SOSocket(s32 family, s32 type, s32 protocol); //801ecff4
s32 SOClose(s32 socket); //801ed0e4
s32 SORecvFrom(s32 socket, void* buffer, s32 size, s32 flags, SOAddress* from); //801ed454
s32 SOSendTo(s32 socket, const void* data, s32 size, s32 flags, const SOAddress* to); //801ed4a0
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

struct Announcement {
    u32 magic; //'LUPD'
    u16 format; //1
    u16 zero;
    u32 number;
    u32 serial;
    u16 nameLength;
    u16 textLength;
    char said[1]; //the name, the text, then the signature of everything before it
};
static const u32 announcementHeaderSize = 0x14;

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
    u16 zero;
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
    u32 zero;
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

static const u32 messageSize = 1024; //an ASK's or a ROOT's: always this long, so that no answer is longer than its question
static const u32 partSize = 1024;
static const u32 answerSizeMax = 1088; //a part with its header, up to the next 0x20
static const u32 ringParts = 64; //parts that can be on their way or wait for the ones before them
static const u32 writeParts = 32; //written to the storage at once

//Everything a thread needs, from the network heap. What goes to IOS comes first: 0x20-aligned
struct Work {
    u8 question[messageSize];
    u8 answer[answerSizeMax];
    u8 get[0x40];
    u8 stack[0x4000];
    u32 signature[RSANUMWORDS];
    OS::Thread thread;

    s32 socket;
    SOAddress server;
    u8 pass[8];
    Root root;
};
struct DownloadWork : Work {
    struct Asked {
        u32 time; //0: not yet
        bool isTwice; //then its answer says nothing about how long answers take
        bool isHere;
    };
    Asked asked[ringParts];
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

static u32 ownNumber = 0;
static u32 newNumber = 0;
static volatile u32 downloadedNumber = 0;
static Client::News news;
static Client::Note older[Client::maxOlder]; //the betas between this one and the newest, newest first
static u32 olderCount = 0;
static u32 askedNumber = 0; //the beta PAST asks about

static volatile Client::DownloadState downloadState = Client::DOWNLOAD_NONE;
static volatile u32 downloadDone = 0;
static volatile u32 downloadTotal = 0;

static void SleepMs(u32 ms) { OSSleepTicks(static_cast<s64>(OS::GetTimerClock() / 1000) * ms); }
static u32 GetMs() { return static_cast<u32>(OS::TicksToMilliseconds(OS::GetTime())); }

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
    const s32 entry = DVD::ConvertPathToEntryNum("/Binaries/Version.txt");
    DVD::FileInfo info;
    if(entry < 0 || !DVD::FastOpen(entry, &info)) return false;
    alignas(0x20) u8 file[0x40];
    const u32 size = info.length < sizeof(file) ? info.length : sizeof(file);
    const s32 read = size == 0 ? -1 : DVD::ReadPrio(&info, file, (size + 31) & ~31, 0, 2);
    DVD::Close(&info);
    if(read < 0) return false;

    u32 at = 0, number = 0, length = 0;
    for(; at < size && file[at] >= '0' && file[at] <= '9' && number < 100000; ++at) number = number * 10 + file[at] - '0';
    while(at < size && (file[at] == '\r' || file[at] == '\n')) ++at;
    for(; at < size && file[at] >= ' ' && file[at] < 0x7F && length < Client::nameMax; ++at) news.ownName[length++] = file[at];
    news.ownName[length] = '\0';
    if(length == 0) return false;
    ownNumber = number;
    return number != 0;
}

static bool IsSigned(Work& work, const u8* data, u32 size) { //the signature follows the data
    SHA256Context sha;
    SHA256Init(&sha);
    SHA256Update(&sha, data, size);
    const u8* digest = SHA256Final(&sha);
    memcpy(work.signature, data + size, RSANUMBYTES); //RSAVerify calculates in place, with whole words
    if(RSAVerify(&updateKey, reinterpret_cast<u8*>(work.signature), digest)) return true;
    OS::Report("Pulsar: update: something that isn't signed by the pack's maker\n");
    return false;
}

//---------------- questions and answers ----------------

//The next message from the server within this time, in work.answer: its length, or 0
static u32 Receive(Work& work, u32 ms) {
    SOPollEntry entry = { work.socket, 1, 0 }; //1: something to read
    const s32 ready = SOPoll(&entry, 1, static_cast<s64>(OS::GetTimerClock() / 1000) * ms);
    SOAddress from = { sizeof(SOAddress), 2, 0, 0 };
    const s32 size = ready > 0 ? SORecvFrom(work.socket, work.answer, answerSizeMax, 0, &from) : ready;
    if(size < 0) SleepMs(ms < 100 ? ms : 100); //an error comes back at once
    const Header& header = *reinterpret_cast<const Header*>(work.answer);
    if(size < static_cast<s32>(sizeof(Header)) || from.ip != work.server.ip || from.port != work.server.port || header.magic != 'PULU' || header.version != 1
        || size != sizeof(Header) + header.length) return 0;
    return size;
}

//Asks again every 1.5 seconds, for waitMs, until it gets an answer that this understands. A value goes after the header (PAST's beta number)
static bool Ask(Work& work, MessageType type, bool (*understand)(Work& work, const Header& answer), u32 waitMs = 6000, u32 value = 0) {
    memset(work.question, 0, messageSize);
    Header& question = *reinterpret_cast<Header*>(work.question);
    question.magic = 'PULU';
    question.version = 1;
    question.type = type;
    question.nonce = OS::GetTick();
    if(value != 0) {
        *reinterpret_cast<u32*>(work.question + sizeof(Header)) = value;
        question.length = sizeof(u32);
    }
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

static bool ReadNews(Work& work, const Header& answer) {
    if(answer.type == MESSAGE_NONE) {
        OS::Report("Pulsar: update: nothing is announced\n");
        return true;
    }
    if(answer.type != MESSAGE_NEWS) return false;
    const u8* data = work.answer + sizeof(Header);
    const Announcement& said = *reinterpret_cast<const Announcement*>(data);
    if(answer.length < announcementHeaderSize + RSANUMBYTES || said.magic != 'LUPD' || said.format != 1 || said.zero != 0
        || said.nameLength == 0 || said.nameLength > Client::nameMax || said.textLength > Client::textMax) return false;
    const u32 signedSize = announcementHeaderSize + said.nameLength + said.textLength;
    if(answer.length != signedSize + RSANUMBYTES || !IsSigned(work, data, signedSize)) return false;
    if(said.number > ownNumber) {
        memcpy(news.name, said.said, said.nameLength);
        news.name[said.nameLength] = '\0';
        memcpy(news.text, said.said + said.nameLength, said.textLength);
        news.text[said.textLength] = '\0';
        newNumber = said.number;
    }
    OS::Report("Pulsar: update: the newest is %d, this is %d\n", said.number, ownNumber);
    return true;
}

//An earlier beta's announcement (PAST), signed as the news: NONE, the server no longer has it (or it was never announced)
static bool ReadPast(Work& work, const Header& answer) {
    if(answer.type == MESSAGE_NONE) return true;
    if(answer.type != MESSAGE_NEWS) return false;
    const u8* data = work.answer + sizeof(Header);
    const Announcement& said = *reinterpret_cast<const Announcement*>(data);
    if(answer.length < announcementHeaderSize + RSANUMBYTES || said.magic != 'LUPD' || said.format != 1 || said.zero != 0 || said.number != askedNumber
        || said.nameLength == 0 || said.nameLength > Client::nameMax || said.textLength > Client::textMax) return false;
    const u32 signedSize = announcementHeaderSize + said.nameLength + said.textLength;
    if(answer.length != signedSize + RSANUMBYTES || !IsSigned(work, data, signedSize)) return false;
    if(olderCount < Client::maxOlder) {
        Client::Note& note = older[olderCount++];
        memcpy(note.name, said.said, said.nameLength);
        note.name[said.nameLength] = '\0';
        memcpy(note.text, said.said + said.nameLength, said.textLength);
        note.text[said.textLength] = '\0';
    }
    return true;
}

static u32 GetRegionIndex() {
    switch(*reinterpret_cast<const char*>(0x80000003)) {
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

//Whether the release makes the announced beta out of this pack
static bool IsRightRelease(const Root& root) {
    return root.magic == 'LUPR' && root.number == newNumber && root.oldest <= Storage::GetPackVersion() && root.number > Storage::GetPackVersion()
        && root.bytes[GetRegionIndex()] != 0 && root.listSize > listHeaderSize && root.listSize <= listSizeMax;
}

static void Check(Work& work) {
    olderCount = 0;
    if(!Ask(work, MESSAGE_ASK, &ReadNews)) return;
    hasAnswer = true;
    if(newNumber == 0) return;
    news.downloadSize = 0;
    if(Storage::IsPossible() && Ask(work, MESSAGE_ROOT, &ReadRoot) && IsRightRelease(work.root)) news.downloadSize = work.root.bytes[GetRegionIndex()];
    //what changed in the betas in between, newest first, 20 questions at most (not every beta is announced). A server from before PAST doesn't answer
    //the first one: then a second (one question, no second try: a lost answer is a page less), and no more. In Dolphin that second is several
    //(its network waits in real time), a reason to have the server answer PAST
    for(u32 number = newNumber - 1, asked = 0; number > ownNumber && olderCount < Client::maxOlder && asked < 20 && !isStopAsked; --number, ++asked) {
        askedNumber = number;
        if(!Ask(work, MESSAGE_PAST, &ReadPast, 1000, number)) break;
    }
    if(olderCount != 0) OS::Report("Pulsar: update: what changed in %d betas before it\n", olderCount);
    if(!isStopAsked) hasNews = true;
    else hasAnswer = false; //again when the player is back
}

//---------------- the download ----------------

static u8* ring = nullptr; //ringParts parts, 0x20-aligned

static u32 Min(u32 a, u32 b) { return a < b ? a : b; }

//A file of the release, its parts in any order: into the buffer, or through the ring to fd. Its SHA-256 is right at the end, or it failed
static Client::DownloadState DownloadFile(DownloadWork& work, const u8* sha256, u32 size, u8* buffer, s32 fd) {
    const u32 count = (size + partSize - 1) / partSize;
    const u32 doneBefore = downloadDone;
    GetQuestion& question = *reinterpret_cast<GetQuestion*>(work.get);
    memset(&question, 0, sizeof(GetQuestion));
    question.header.magic = 'PULU';
    question.header.version = 1;
    question.header.type = MESSAGE_GET;
    question.header.nonce = OS::GetTick();
    memcpy(question.file, sha256, sizeof(question.file));
    memset(work.asked, 0, sizeof(work.asked));

    SHA256Context sha;
    SHA256Init(&sha);
    u32 first = 0; //the first part that isn't written yet, always a multiple of writeParts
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
                    u8 listHash[SHA256_DIGEST_SIZE];
                    memcpy(listHash, work.root.listHash, sizeof(listHash));
                    if(!Ask(work, MESSAGE_ROOT, &ReadRoot) || memcmp(listHash, work.root.listHash, sizeof(listHash)) != 0) return isStopAsked ? Client::DOWNLOAD_STOPPED : Client::DOWNLOAD_NOANSWER;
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
            SHA256Update(&sha, from, length);
            if(buffer == nullptr && IOS::Write(fd, from, length) != static_cast<s32>(length)) return Client::DOWNLOAD_NOSPACE;
            memset(&work.asked[first % ringParts], 0, parts * sizeof(DownloadWork::Asked));
            first += parts;
        }
    }
    if(memcmp(SHA256Final(&sha), sha256, SHA256_DIGEST_SIZE) == 0) return Client::DOWNLOAD_DONE;
    downloadDone = doneBefore;
    OS::Report("Pulsar: update: a file came damaged\n");
    return Client::DOWNLOAD_NOANSWER;
}

//Whether the storage already has this file, whole: from a download that was stopped, or because the update in use has the same
static bool IsStored(const char* name, const u8* sha256, u32 size) {
    const s32 fd = Storage::Open(name, false);
    if(fd < 0) return false;
    SHA256Context sha;
    SHA256Init(&sha);
    u32 left = size;
    while(left != 0 && !isStopAsked) {
        const u32 length = Min(left, writeParts * partSize);
        if(IOS::Read(fd, ring, length) != static_cast<s32>(length)) break;
        SHA256Update(&sha, ring, length);
        left -= length;
    }
    IOS::Close(fd);
    return left == 0 && memcmp(SHA256Final(&sha), sha256, SHA256_DIGEST_SIZE) == 0;
}

static void GetStoredName(char* name, const u8* sha256) { snprintf(name, 16, "%02x%02x%02x%02x%02x%02x", sha256[0], sha256[1], sha256[2], sha256[3], sha256[4], sha256[5]); }

static Client::DownloadState StoreFile(DownloadWork& work, const ListFile& file, StoredFile& stored) {
    GetStoredName(stored.stored, file.sha256);
    stored.size = file.size;
    if(file.kind == 1) memcpy(stored.path, file.sha1, sizeof(file.sha1));
    else {
        memcpy(stored.path, file.path, sizeof(file.path));
        stored.path[sizeof(file.path) - 1] = '\0';
    }
    if(IsStored(stored.stored, file.sha256, file.size)) {
        downloadDone += file.size;
        return Client::DOWNLOAD_DONE;
    }
    if(isStopAsked) return Client::DOWNLOAD_STOPPED;
    Storage::Note(stored.stored);
    const s32 fd = Storage::Create(stored.stored);
    if(fd < 0) return Client::DOWNLOAD_NOSPACE;
    Client::DownloadState ret = DownloadFile(work, file.sha256, file.size, nullptr, fd);
    if(IOS::Close(fd) < 0 && ret == Client::DOWNLOAD_DONE) ret = Client::DOWNLOAD_NOSPACE;
    if(ret == Client::DOWNLOAD_DONE && !IsStored(stored.stored, file.sha256, file.size)) ret = isStopAsked ? Client::DOWNLOAD_STOPPED : Client::DOWNLOAD_NOSPACE; //what is there now is what counts
    return ret;
}

static Client::DownloadState StoreFiles(DownloadWork& work, const List& list, State& state) {
    memset(&state, 0, sizeof(State));
    state.magic = State::goodMagic;
    state.version = 1;
    state.number = work.root.number;
    state.base = Storage::GetPackVersion();
    memcpy(state.name, work.root.name, sizeof(state.name));
    state.region = *reinterpret_cast<const char*>(0x80000003);
    for(u32 i = 0; i < list.count; ++i) {
        const ListFile& file = list.files[i];
        if(file.region != 0 && file.region != state.region) continue;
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

static Client::DownloadState Download(DownloadWork& work) {
    if(!Ask(work, MESSAGE_ROOT, &ReadRoot) || !IsRightRelease(work.root)) return Client::DOWNLOAD_NOANSWER;
    downloadTotal = work.root.bytes[GetRegionIndex()];
    if(!Storage::MakeFolder()) return Client::DOWNLOAD_NOSPACE;
    const u32 listSize = work.root.listSize;
    const u32 bufferSize = ringParts * partSize + nw4r::ut::RoundUp(listSize, 0x20) + sizeof(State);
    ring = static_cast<u8*>(RKNetSOAlloc(0, bufferSize));
    if(ring == nullptr) return Client::DOWNLOAD_NOSPACE;
    List* list = reinterpret_cast<List*>(ring + ringParts * partSize);
    State* state = reinterpret_cast<State*>(ring + bufferSize - sizeof(State));
    Client::DownloadState ret = DownloadFile(work, work.root.listHash, listSize, reinterpret_cast<u8*>(list), -1);
    downloadDone = 0; //the list doesn't count
    if(ret == Client::DOWNLOAD_DONE) {
        if(list->magic != 'LUPL' || list->format != 1 || list->number != work.root.number || listSize != listHeaderSize + list->count * sizeof(ListFile)) ret = Client::DOWNLOAD_NOANSWER;
        else ret = StoreFiles(work, *list, *state);
    }
    RKNetSOFree(0, ring, bufferSize);
    ring = nullptr;
    return ret;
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
    if(job == JOB_CHECK) Check(work);
    else downloadState = Download(static_cast<DownloadWork&>(work));
    SOClose(work.socket);
}

static void* Run(void* arg) {
    Work& work = *static_cast<Work*>(arg);
    if(job == JOB_CHECK) Storage::LogStart(ownNumber);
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
        OS::Report("Pulsar: update: the download ended with %d, %d of %d bytes\n", downloadState, downloadDone, downloadTotal);
    }
    isFinished = true;
    return nullptr;
}

//Waits for the thread's end and gives its memory back. Both threads that do it can come at the same time: only one gets the block
static void Collect() {
    const int level = OS::DisableInterrupts();
    Work* ended = work;
    work = nullptr;
    OS::RestoreInterrupts(level);
    if(ended == nullptr) return;
    OSJoinThread(&ended->thread, nullptr);
    RKNetSOFree(0, ended, workSize);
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
    if(job != JOB_NONE && isFinished) Collect();
}

void Client::CheckOnce() {
    Update();
    if(checkState != CHECK_WAITING || job != JOB_NONE) return;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if(controller == nullptr || controller->taskThread->isTaskExist()) return;
    isByHand = false;
    checkState = StartThread(JOB_CHECK, sizeof(Work)) ? CHECK_RUNNING : CHECK_OVER;
}

bool Client::StartCheck() {
    Update();
    if(job == JOB_CHECK) return true;
    hasAnswer = false;
    hasNews = false;
    newNumber = 0;
    if(!StartThread(JOB_CHECK, sizeof(Work))) return false;
    stateBefore = checkState;
    isByHand = true;
    checkState = CHECK_RUNNING;
    return true;
}

Client::Answer Client::GetAnswer() { return !hasAnswer ? ANSWER_NONE : newNumber == 0 ? ANSWER_NEWEST : ANSWER_NEWER; }

bool Client::IsDownloaded() { return downloadState == DOWNLOAD_DONE && newNumber != 0 && downloadedNumber == newNumber; }

void Client::Stop() {
    if(work == nullptr) return;
    isStopAsked = true;
    Collect();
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

u32 Client::GetOlderCount() { return olderCount; }

const Client::Note& Client::GetOlder(u32 index) { return older[index < Client::maxOlder ? index : 0]; }

bool Client::StartDownload() {
    downloadDone = 0;
    downloadTotal = news.downloadSize;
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

bool Client::IsBusy() { return job != JOB_NONE; }

}//namespace Update
}//namespace Pulsar
