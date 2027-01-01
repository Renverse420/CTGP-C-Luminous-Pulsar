#include <DirectJoin/LastRoom.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <Network/ServerList.hpp>
#include <PulsarSystem.hpp>
#include <SlotExpansion/CustomLayout.hpp>
#include <Tracks/TrackUpdate.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/Input/InputManager.hpp>
#include <MarioKartWii/UI/Page/Other/FriendRoom.hpp>
#include <MarioKartWii/UI/Page/Other/Message.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Text/Text.hpp>
#include <UI/UI.hpp>
#include <core/rvl/DWC/DWCMatch.hpp>
#include <core/rvl/OS/OS.hpp>
#include <include/c_stdio.h>
#include <include/c_string.h>

// See LastRoom.hpp

namespace Pulsar {
namespace DirectJoin {
namespace LastRoom {

static const u32 MAGIC = 0x50554C4C;  // 'PULL'
static const u32 VERSION = 1;
static const u32 LONGEST_MINUTES = 15;
static const u32 SAVE_MINUTES = 5;  // the same room again: the file is at most this old

struct File {
    u32 magic;
    u32 version;
    u32 mode;
    u32 room;
    u32 roomKey;  // the build's and its tracks': another one can't get in anyway
    u32 minute;  // when this console was there, by its own clock
    u32 ownPid;  // a license that never was on Retro WFC gets a made-up one each time the game starts: the room knows its player's points by this one
    u32 check;
};
size_assert(File, 0x20);

static File s_last;
static File s_toWrite;
static u8 s_space[2 * sizeof(File)];  // the file's as IOS needs it, 0x20 aligned: the task thread's
static u32 s_savedRoom = 0;  // what the file has
static u32 s_savedMinute = 0;
static bool s_isRequested = false;
static volatile bool s_isLoaded = false;
static vu32 s_leftRoom = 0;  // the player has left this one: the network thread is in it a moment longer, and may not note it again
static vu32 s_isCutOff = 0;  // alone in the room, and not because the others left it
static vu32 s_goingBack = 0;
static vu32 s_joining = 0;  // Retro WFC: the way back that is under way, 0: none
static vu32 s_isFound = 0;
static vu32 s_othersRoom = 0;
static vu32 s_goBackNext = 0;
static bool s_isAsking = false;  // Retro WFC's list
static u32 s_cutOffMs = 0;
static u32 s_nextAskMs = 0;
static const u32 ASK_MS = 5000;
static const u32 ASK_AGAIN_MS = 15000;  // once it is found: is it still there?
static const u32 ASK_LONGEST_MS = 180000;  // since this console was cut off
static u32 s_lossConsoles = 0;  // in the room before this console began to lose them one after the other without a goodbye, 0: it hasn't
static u32 s_lossMs = 0;
static const u32 LOSS_MS = 15000;
static const u32 STALE_MS = 70000;  // Retro WFC keeps a console that is gone in its list for a minute
enum Wait { WAIT_NONE, WAIT_CLOSED, WAIT_FULL };
static vu32 s_wait = WAIT_NONE;  // why the room on whose way this console is doesn't let it in right now
static u32 s_waitSinceMs = 0;
static vu32 s_isSearching = 0;  // it looks for the room, or waits for it: the player can stop it
static u32 s_refusals = 0;
static const u32 WAIT_ASK_MS = 3000;
static const u32 WAIT_LONGEST_MS = 240000;
static const u8 GROUP_SEARCHES = 13;  // DWC gives up at its 16th, one every 8 seconds
static u32 s_cancelledRoom = 0;  // the player went there and left again before getting in: not asked again before the next time online

static u32 GetMinute() { return static_cast<u32>(OS::TicksToSeconds(OS::GetTime()) / 60); }

static u32 GetCheck(const File& file) {
    u32 sum = 0x9E3779B9;
    const u32* words = reinterpret_cast<const u32*>(&file);
    for (u32 i = 0; i < 7; ++i) sum = (sum << 5 | sum >> 27) ^ words[i] * 0x01000193;
    return sum;
}

// ---------------------------------------------------------------------------------------------------------------------------------
// The file, on the task thread. Its IO is the custom layout's, whose own tasks run on that thread as well
static File* GetSpace() { return reinterpret_cast<File*>(nw4r::ut::RoundUp(reinterpret_cast<u32>(s_space), 0x20)); }

static void GetPath(char* path) { snprintf(path, IOS::ipcMaxPath, "%s/LastRoom.pul", System::sInstance->GetModFolder()); }

static void LoadTask(void*) {
    char path[IOS::ipcMaxPath];
    GetPath(path);
    IO* io = CustomLayout::GetTaskIO();
    if (io != nullptr && io->OpenFile(path, FILE_MODE_READ)) {
        File* file = GetSpace();
        const s32 size = io->Read(sizeof(File), file);
        io->Close();
        if (size == sizeof(File) && file->magic == MAGIC && file->version == VERSION && file->check == GetCheck(*file)) {
            s_savedRoom = file->room;
            s_savedMinute = file->minute;
            if (s_last.mode == MODE_NOWHERE) s_last = *file;  // (a room noted meanwhile is the newer one)
        }
    }
    s_isLoaded = true;
}

static void SaveTask(void*) {
    char path[IOS::ipcMaxPath];
    GetPath(path);
    IO* io = CustomLayout::GetTaskIO();
    if (io == nullptr || (!io->OpenFile(path, FILE_MODE_WRITE) && !io->CreateAndOpen(path, FILE_MODE_WRITE))) return;
    File* file = GetSpace();
    *file = s_toWrite;
    io->Overwrite(sizeof(File), file);
    io->Close();
}

static void Write() {
    s_toWrite = s_last;
    s_toWrite.magic = MAGIC;
    s_toWrite.version = VERSION;
    s_toWrite.check = GetCheck(s_toWrite);
    if (!System::sInstance->taskThread->Request(&SaveTask, nullptr, 0)) return;
    s_savedRoom = s_toWrite.room;
    s_savedMinute = s_toWrite.minute;
}

// Each section's load: the online menus' first one reads the file, long before the question
static void OnSectionLoad() {
    const SectionId id = SectionMgr::sInstance->curSection->sectionId;
    const bool isOnlineMenu = id == SECTION_P1_WIFI || id == SECTION_P2_WIFI;
    if (isOnlineMenu) s_cancelledRoom = 0;
    if (!s_isRequested) {
        if (!isOnlineMenu) return;
        s_isRequested = System::sInstance->taskThread->Request(&LoadTask, nullptr, 0);
        return;
    }
    if (s_isLoaded) Save();
}
static SectionLoadHook onSectionLoad(OnSectionLoad);

// ---------------------------------------------------------------------------------------------------------------------------------
static u32 NowMs() { return static_cast<u32>(OS::TicksToMilliseconds(OS::GetTime())); }

void Note(u32 room, u32 ownPid) {
    if (room == 0 || room == s_leftRoom) return;
    s_isCutOff = 0;
    s_othersRoom = 0;
    s_joining = 0;
    s_wait = WAIT_NONE;
    s_last.mode = Mgr::IsActive() ? MODE_DIRECT : MODE_RETRO_WFC;
    s_last.room = room;
    s_last.roomKey = Tracks::GetRoomKey();
    s_last.minute = GetMinute();
    s_last.ownPid = ownPid;
}

void OnConsoleLost(u32 left, bool isGoodbye) {
    const u32 now = NowMs();
    if (isGoodbye) {
        s_lossConsoles = 0;  // the connection is fine
    } else {
        if (s_lossConsoles == 0 || now - s_lossMs > LOSS_MS) s_lossConsoles = left + 1;
        s_lossMs = now;
    }
    if (left > 1) return;
    s_cutOffMs = now;
    s_nextAskMs = now + 1000;
    s_isCutOff = isGoodbye ? 0 : 1;
}

static void EndAsking() {
    if (s_isAsking) Network::ServerList::End();
    s_isAsking = false;
}

void OnOutOfRoom() {
    s_leftRoom = 0;
    s_isCutOff = 0;
    s_othersRoom = 0;
    s_lossConsoles = 0;
    EndAsking();
}

void OnNoRoom() {
    s_wait = WAIT_NONE;
    s_isSearching = 0;
    EndAsking();
}

// Who was cut off is found out from the list: another console hosts this room of the same number. Two players who lost each other are both alone in it: then the
// one with the smaller profile id stays, and the other one is asked.
// Was it the other one's connection, or is its game gone? Then the list still has it for a minute, with the room as it was: everybody in it, this console too. So
// the other one counts once it says that it has lost this one
void LookForOthers(u32 room, u32 ownPid) {
    if (s_isCutOff == 0 || room == 0 || Mgr::IsActive()) {
        EndAsking();
        return;
    }
    const u32 now = NowMs();
    if (s_isAsking) {
        const Network::ServerList::State state = Network::ServerList::Think();
        if (state == Network::ServerList::STATE_ASKING) return;
        u32 others = 0;
        for (u32 i = 0; i < Network::ServerList::GetCount(); ++i) {
            const Network::ServerList::Console& console = Network::ServerList::Get(i);
            if (console.pid == ownPid || console.room != room || !console.isHost || (console.others == 0 && console.pid > ownPid)) continue;
            if (console.others + 2u > s_lossConsoles && now - s_cutOffMs < STALE_MS) continue;
            others = console.others + 1;
        }
        if (state == Network::ServerList::STATE_ANSWERED) {
            if ((others != 0) != (s_othersRoom != 0)) OS::Report("Last room: %d others in it without this console\n", others);
            s_othersRoom = others != 0 ? room : 0;
        }
        EndAsking();
        s_nextAskMs = now + (s_othersRoom != 0 ? ASK_AGAIN_MS : ASK_MS);
        return;
    }
    if ((s_othersRoom == 0 && now - s_cutOffMs > ASK_LONGEST_MS) || static_cast<s32>(now - s_nextAskMs) < 0) return;
    s_nextAskMs = now + ASK_MS;
    char filter[96];
    snprintf(filter, sizeof(filter), "dwc_groupid = %u and dwc_hoststate = 2 and dwc_pid != %u", room, ownPid);
    s_isAsking = Network::ServerList::Ask(filter);
}

u32 GetOthersRoom() { return s_othersRoom; }

void Stay() {
    s_isCutOff = 0;  // leaving the room is on purpose now
    s_othersRoom = 0;
}

void GoBackNext(u32 room) { s_goBackNext = room; }
bool IsGoingBackNext() { return s_goBackNext != 0; }
u32 TakeGoBackNext() {
    const u32 room = s_goBackNext;
    s_goBackNext = 0;
    return room;
}

void Save() {
    if (!s_isLoaded || s_last.mode == MODE_NOWHERE || s_last.room == 0) return;
    if (s_last.room == s_savedRoom && s_last.minute - s_savedMinute < SAVE_MINUTES) return;
    Write();
}

void Forget() {
    memset(&s_last, 0, sizeof(s_last));
    if (s_savedRoom != 0) Write();
}

void Leave() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (controller == nullptr || (controller->roomType != RKNet::ROOMTYPE_FROOM_HOST && controller->roomType != RKNet::ROOMTYPE_FROOM_NONHOST)) return;
    const u32 consoles = controller->subs[controller->currentSub].connectionCount;
    if (consoles == 0 || s_isCutOff != 0) return;  // it never got in, or the others may be playing on without it
    s_leftRoom = Mgr::sInstance.GetRoomNumber();
    Forget();
}

static bool IsRecent() { return GetMinute() - s_last.minute <= LONGEST_MINUTES; }  // a clock that was set back in between: a big number

u32 Get(Mode mode) {
    if (!s_isLoaded || s_last.mode != static_cast<u32>(mode) || s_last.room == 0 || s_last.room == s_cancelledRoom || s_last.roomKey != Tracks::GetRoomKey()) return 0;
    return IsRecent() ? s_last.room : 0;
}

u32 GetOwnPid() { return s_isLoaded && s_last.mode == MODE_DIRECT && IsRecent() ? s_last.ownPid : 0; }

void GoBack(u32 room) {
    s_goingBack = room;
    s_joining = 0;
}

u32 TakeGoingBack() {
    const u32 room = s_goingBack;
    s_joining = room;
    s_goingBack = 0;
    s_isFound = 0;
    s_wait = WAIT_NONE;
    s_refusals = 0;
    s_waitSinceMs = NowMs();
    s_nextAskMs = s_waitSinceMs;
    return room;
}

bool IsJoining() { return s_joining != 0 && !Mgr::IsActive(); }
bool MayWait() { return NowMs() - s_waitSinceMs < WAIT_LONGEST_MS; }

// Its host counts players, 12 at most, and the list its consoles: with two at one of them it can be full and look open
void OnRefused() {
    if (++s_refusals >= 2 && s_wait == WAIT_NONE) s_wait = WAIT_FULL;
}
bool IsGoingBack() { return (s_goingBack != 0 || s_joining != 0) && !Mgr::IsActive(); }

void OnJoining(DWC::MatchControl& mc) {
    if (mc.newNodeInfo.pid != 0) s_isFound = 1;
    s_isSearching = IsJoining() && mc.state == DWC::DWC_MATCH_STATE_CL_SEARCH_GROUPID_HOST ? 1 : 0;
    if (!IsJoining()) return;
    if (s_isSearching == 0) {  // found, and on it
        EndAsking();
        return;
    }
    const u32 now = NowMs();
    const u32 ownPid = static_cast<u32>(mc.profileID);
    if (!s_isAsking) {
        if (static_cast<s32>(now - s_nextAskMs) < 0) return;
        s_nextAskMs = now + WAIT_ASK_MS;
        char filter[96];
        snprintf(filter, sizeof(filter), "dwc_groupid = %u and dwc_hoststate = 2 and dwc_pid != %u", s_joining, ownPid);
        s_isAsking = Network::ServerList::Ask(filter);
        return;
    }
    if (Network::ServerList::Think() == Network::ServerList::STATE_ASKING) return;
    for (u32 i = 0; i < Network::ServerList::GetCount(); ++i) {
        const Network::ServerList::Console& console = Network::ServerList::Get(i);
        if (console.pid == ownPid || console.room != s_joining || !console.isHost) continue;
        s_isFound = 1;
        const Wait wait = console.isClosed ? WAIT_CLOSED : console.others >= 11 ? WAIT_FULL : WAIT_NONE;
        if (wait == WAIT_NONE) {
            mc.sbUpdateTime = 0;  // DWC looks at once, not at the end of its 8 seconds
        } else {
            if (s_wait == WAIT_NONE) OS::Report("Last room: it is %s, waiting for it\n", wait == WAIT_CLOSED ? "closed for now" : "full");
            s_wait = wait;
            if (MayWait()) mc.searchGroupIdRetryHostCount = GROUP_SEARCHES;
        }
        break;
    }
    EndAsking();
    s_nextAskMs = now + WAIT_ASK_MS;
}

void ShowSearching(Pages::FriendRoomWaiting& page) {
    static wchar_t text[] = L"Looking for your room...";  // as Direct Connection's
    Text::Info info;
    info.strings[0] = text;
    page.messageWindow.SetMessage(UI::BMG_TEXT, &info);
}

static bool s_isWayBack = false;  // the waiting page is up for this

void UpdateWaitingPage(Pages::FriendRoomWaiting& page) {
    static u32 shown = WAIT_NONE;
    if (page.currentState != STATE_ACTIVE) s_isWayBack = false;
    else if (IsGoingBack()) s_isWayBack = true;
    if (page.phase != 1 || page.currentState != STATE_ACTIVE || !IsJoining()) {
        shown = WAIT_NONE;
        return;
    }
    const u32 wait = s_wait;
    if (wait != WAIT_NONE && wait != shown) {
        shown = wait;
        // two lines: this page's window makes more of them flat
        static wchar_t closed[] = L"They're voting. You'll get in\nwhen the race starts. B: Cancel";
        static wchar_t full[] = L"The room is full. You'll get in\nwhen somebody leaves. B: Cancel";
        Text::Info info;
        info.strings[0] = wait == WAIT_CLOSED ? closed : full;
        page.messageWindow.SetMessage(UI::BMG_TEXT, &info);
    }
    if (s_isSearching == 0) return;
    bool isBackPressed = false;
    const Input::Manager* input = Input::Manager::sInstance;
    for (u32 i = 0; i < 4 && input != nullptr; ++i) {
        const Input::RealControllerHolder& holder = input->realControllerHolders[i];
        if ((holder.uiinputStates[0].buttonActions & 2) != 0 && (holder.uiinputStates[1].buttonActions & 2) == 0) isBackPressed = true;
    }
    if (!isBackPressed) return;
    // as when a room is left (Pages::FriendRoomWaiting::OnResume)
    s_cancelledRoom = s_joining;
    s_joining = 0;
    s_wait = WAIT_NONE;
    page.PlaySound(SOUND_ID_BACK_PRESS, -1);
    page.messageWindow.Hide();
    page.nextPageId = PAGE_WFC_MAIN;
    page.phase = 10;
    RKNet::Controller::sInstance->ResetRH1andROOM();
}

// The game's words for a join that failed are about a friend ("You couldn't meet up with this friend"). In Pages::FriendRoomWaiting::AfterControlUpdate, r3 is the
// message box and r12 its class's table
static u32 GetJoinFailedText(const Text::Info** info) {
    *info = nullptr;
    if (!s_isWayBack) return 4022;
    s_joining = 0;
    static wchar_t gone[] = L"That room is gone.\n\nNobody is in it any more.";
    static wchar_t unreachable[] = L"The room couldn't be reached.\n\nYou can try again.";
    static Text::Info s_info;
    s_info.strings[0] = s_isFound != 0 ? unreachable : gone;
    if (s_isFound == 0) Forget();
    *info = &s_info;
    return UI::BMG_TEXT;
}
static asmFunc LoadJoinFailedText() {  // li r4, 4022
    ASM(
        nofralloc;
        stwu r1, -0x20(r1);
        mflr r0;
        stw r0, 0x24(r1);
        stw r3, 0x8(r1);
        stw r12, 0xC(r1);
        addi r3, r1, 0x10;
        bl GetJoinFailedText;
        mr r4, r3;
        lwz r5, 0x10(r1);
        lwz r3, 0x8(r1);
        lwz r12, 0xC(r1);
        lwz r0, 0x24(r1);
        mtlr r0;
        addi r1, r1, 0x20;
        blr;
    )
}
kmCall(0x805dd8fc, LoadJoinFailedText);
kmWrite32(0x805dd900, 0x60000000);  // li r5, 0

}  // namespace LastRoom
}  // namespace DirectJoin
}  // namespace Pulsar
