#include <core/rvl/OS/OS.hpp>
#include <core/rvl/OS/OSthread.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/rvl/ipc/ipc.hpp>
#include <core/egg/Thread.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <Network/RSA.hpp>
#include <Network/SHA256.hpp>
#include <Network/UpdateKey.hpp>
#include <Network/UpdateCheck.hpp>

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
namespace Network {

//The messages and the signed announcement: djserver.py's notes. Big-endian, as the console
enum NewsType {
    NEWS_ASK = 1,
    NEWS_NEWS = 2,
    NEWS_NONE = 3
};
struct NewsHeader {
    u32 magic; //'PULU'
    u8 version; //1
    u8 type;
    u16 length; //of what follows
    u32 nonce; //the question's, which its answer repeats
    u32 zero;
};
size_assert(NewsHeader, 0x10);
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
static const u32 messageSize = 1024; //a question is always this long: no answer is longer than it

//Everything the check needs while it runs, from the network heap. The first three go to IOS: 0x20-aligned
struct Work {
    u8 question[messageSize];
    u8 answer[messageSize];
    u8 file[0x40];
    u8 stack[0x3000];
    u32 signature[RSANUMWORDS];
    OS::Thread thread;
};

enum CheckState {
    CHECK_WAITING, //for the main menu
    CHECK_RUNNING,
    CHECK_OVER
};
static CheckState state = CHECK_WAITING;
static Work* volatile work = nullptr; //there is one while the thread is there
static volatile bool isStopAsked = false;
static volatile bool isFinished = false; //the thread has closed everything and is about to end
static volatile bool hasAnswer = false; //any, also that nothing is announced
static volatile bool hasNews = false;

//Binaries/Version.txt's, then the announcement's if it is a newer beta
static u32 ownNumber = 0;
static char ownName[UpdateCheck::nameMax + 1];
static char newName[UpdateCheck::nameMax + 1];
static char newText[UpdateCheck::textMax + 1];

static void SleepMs(u32 ms) { OSSleepTicks(static_cast<s64>(OS::GetTimerClock() / 1000) * ms); }

static bool ReadOwnVersion(Work& work) {
    if(ownNumber != 0) return true;
    const s32 entry = DVD::ConvertPathToEntryNum("/Binaries/Version.txt");
    DVD::FileInfo info;
    if(entry < 0 || !DVD::FastOpen(entry, &info)) return false;
    const u32 size = info.length < sizeof(work.file) ? info.length : sizeof(work.file);
    const s32 read = size == 0 ? -1 : DVD::ReadPrio(&info, work.file, (size + 31) & ~31, 0, 2);
    DVD::Close(&info);
    if(read < 0) return false;

    u32 at = 0, number = 0, length = 0;
    for(; at < size && work.file[at] >= '0' && work.file[at] <= '9' && number < 100000; ++at) number = number * 10 + work.file[at] - '0';
    while(at < size && (work.file[at] == '\r' || work.file[at] == '\n')) ++at;
    for(; at < size && work.file[at] >= ' ' && work.file[at] < 0x7F && length < UpdateCheck::nameMax; ++at) ownName[length++] = work.file[at];
    ownName[length] = '\0';
    if(length == 0) return false;
    ownNumber = number;
    return number != 0;
}

//Whether an announcement is the pack's maker's; then whether it is news is up to its number
static bool ReadAnnouncement(Work& work, const u8* data, u32 size) {
    const Announcement& said = *reinterpret_cast<const Announcement*>(data);
    if(size < announcementHeaderSize + RSANUMBYTES || said.magic != 'LUPD' || said.format != 1 || said.zero != 0
        || said.nameLength == 0 || said.nameLength > UpdateCheck::nameMax || said.textLength > UpdateCheck::textMax) return false;
    const u32 signedSize = announcementHeaderSize + said.nameLength + said.textLength;
    if(size != signedSize + RSANUMBYTES) return false;

    SHA256Context sha;
    SHA256Init(&sha);
    SHA256Update(&sha, data, signedSize);
    const u8* digest = SHA256Final(&sha);
    memcpy(work.signature, data + signedSize, RSANUMBYTES); //RSAVerify calculates in place, with whole words
    if(!RSAVerify(&updateKey, reinterpret_cast<u8*>(work.signature), digest)) {
        OS::Report("Pulsar: update check: an announcement that isn't signed by the pack's maker\n");
        return false;
    }

    if(said.number > ownNumber) {
        memcpy(newName, said.said, said.nameLength);
        newName[said.nameLength] = '\0';
        memcpy(newText, said.said + said.nameLength, said.textLength);
        newText[said.textLength] = '\0';
        hasNews = true;
    }
    OS::Report("Pulsar: update check: the newest is %d, this is %d\n", said.number, ownNumber);
    return true;
}

static bool ReadAnswer(Work& work, u32 size, u32 nonce) {
    const NewsHeader& header = *reinterpret_cast<const NewsHeader*>(work.answer);
    if(size < sizeof(NewsHeader) || header.magic != 'PULU' || header.version != 1 || header.nonce != nonce || size != sizeof(NewsHeader) + header.length) return false;
    if(header.type == NEWS_NONE) {
        OS::Report("Pulsar: update check: nothing is announced\n");
        return true;
    }
    return header.type == NEWS_NEWS && ReadAnnouncement(work, work.answer + sizeof(NewsHeader), header.length);
}

static void AskServer(Work& work, const char* host, u16 port) {
    const SOHost* found = SOGetHostByName(host);
    if(found == nullptr || found->addressLength != 4 || found->addresses[0] == nullptr) return;
    SOAddress server = { sizeof(SOAddress), 2, port, *found->addresses[0] }; //2: internet, as in SOSocket, whose other 2 is UDP
    const s32 socket = SOSocket(2, 2, 0);
    if(socket < 0) return;

    memset(work.question, 0, messageSize);
    NewsHeader& question = *reinterpret_cast<NewsHeader*>(work.question);
    question.magic = 'PULU';
    question.version = 1;
    question.type = NEWS_ASK;
    question.nonce = OS::GetTick();
    const u32 second = OS::GetTimerClock();
    const s64 start = OS::GetTime();
    u32 waited = 0, nextQuestion = 0;
    while(waited < 6 * second && !hasAnswer && !isStopAsked) { //asks again every 1.5 seconds
        if(waited >= nextQuestion) {
            SOSendTo(socket, work.question, messageSize, 0, &server);
            nextQuestion += second + second / 2;
        }
        SOPollEntry entry = { socket, 1, 0 }; //1: something to read
        const s32 ready = SOPoll(&entry, 1, static_cast<s64>(second / 10));
        SOAddress from = { sizeof(SOAddress), 2, 0, 0 };
        const s32 size = ready > 0 ? SORecvFrom(socket, work.answer, messageSize, 0, &from) : ready;
        if(size > 0 && from.ip == server.ip && from.port == port && ReadAnswer(work, size, question.nonce)) hasAnswer = true;
        else if(size < 0) SleepMs(100); //an error comes back at once
        waited = static_cast<u32>(OS::GetTime() - start);
    }
    SOClose(socket);
}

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

static void* Run(void* arg) {
    Work& work = *static_cast<Work*>(arg);
    const char* host;
    u16 port;
    if(ReadOwnVersion(work) && DirectJoin::GetTraversalServer(host, port)) {
        const bool isSuspended = NWC24SuspendScheduler() >= 0;
        if(WaitForConnection()) {
            const SOConfig config = { RKNetSOAlloc, RKNetSOFree };
            if(SOInit(&config) == 0) { //else the game has it
                const bool isStarted = SOStartup() == 0;
                if(isStarted && !isStopAsked) AskServer(work, host, port);
                CloseLibrary(isStarted);
            }
        }
        if(isSuspended) NWC24ResumeScheduler();
        if(!hasAnswer) OS::Report("Pulsar: update check: %s\n", isStopAsked ? "stopped, the game goes online" : "no answer");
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
    RKNetSOFree(0, ended, sizeof(Work));
    state = isStopAsked && !hasAnswer ? CHECK_WAITING : CHECK_OVER;
}

void UpdateCheck::Update() {
    if(state == CHECK_RUNNING && isFinished) Collect();
    if(state != CHECK_WAITING) return;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if(controller == nullptr || controller->taskThread->isTaskExist()) return; //the game's own network thread is still at work

    state = CHECK_OVER; //unless the thread starts
    Work* made = static_cast<Work*>(RKNetSOAlloc(0, sizeof(Work)));
    if(made == nullptr) return;
    isStopAsked = false;
    isFinished = false;
    if(!OSCreateThread(&made->thread, Run, made, made->stack + sizeof(made->stack), sizeof(made->stack), 24, 0)) { //the game's main thread is 16
        RKNetSOFree(0, made, sizeof(Work));
        return;
    }
    state = CHECK_RUNNING;
    work = made;
    OSResumeThread(&made->thread);
}

void UpdateCheck::Stop() {
    if(work == nullptr) return;
    isStopAsked = true;
    Collect();
}

//RKNet::Controller::MainLoop's first call, on the game's network thread, which starts when the player goes online
static void StopBeforeNetwork(void* nwc24Mgr) {
    UpdateCheck::Stop();
    RKNetSuspendScheduler(nwc24Mgr);
}
kmCall(0x80657520, StopBeforeNetwork);

bool UpdateCheck::HasNews() { return hasNews; }

static void Widen(wchar_t* to, const char* from) {
    do *to++ = static_cast<u8>(*from); while(*from++ != '\0');
}

void UpdateCheck::TakeNews(wchar_t* name, wchar_t* own, wchar_t* text) {
    hasNews = false;
    Widen(name, newName);
    Widen(own, ownName);
    Widen(text, newText);
}

}//namespace Network
}//namespace Pulsar
