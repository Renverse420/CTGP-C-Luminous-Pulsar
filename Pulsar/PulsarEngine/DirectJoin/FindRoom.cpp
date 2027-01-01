#include <DirectJoin/FindRoom.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <DirectJoin/DirectJoinUI.hpp>
#include <DirectJoin/LastRoom.hpp>
#include <Network/HostSwitch.hpp>
#include <Settings/Settings.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Page/Other/Message.hpp>
#include <MarioKartWii/UI/Page/Other/SELECTStageMgr.hpp>
#include <MarioKartWii/UI/Page/Other/VR.hpp>
#include <MarioKartWii/UI/Page/Other/YesNo.hpp>
#include <MarioKartWii/UI/Text/Text.hpp>
#include <core/rvl/DWC/DWCMatch.hpp>
#include <core/rvl/OS/OS.hpp>
#include <include/c_string.h>
#include <include/c_wchar.h>
#include <UI/UI.hpp>
#include <UI/EventTable/EventTable.hpp>

// See FindRoom.hpp

extern "C" const void* DWCi_GetGT2Connection(u8 aid);  // 800d2900 this console's own connection to that one: its address comes first in it

namespace Pulsar {
namespace DirectJoin {
namespace FindRoom {

static u32 NowMs() {
    const u32 now = static_cast<u32>(OS::TicksToMilliseconds(OS::GetTime()));
    return now != 0 ? now : 1;
}
static bool IsPast(u32 now, u32 at) { return at == 0 || static_cast<s32>(now - at) >= 0; }  // (0 is no time: on some days it is in the clock's future)
static bool IsOver(u32 now, u32 since, u32 ms) { return static_cast<s32>(now - since) > static_cast<s32>(ms); }  // (the other thread can have written a later time than now)

bool IsListed() { return Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HOST, SETTINGHOST_RADIO_LISTED) == HOSTLISTED_YES; }

// ---------------------------------------------------------------------------------------------------------------------------------
// A player who looks for a room
static const u32 LIST_MS = 4000;
static const u32 WATCHED_MS = 1500;  // so long after the last WatchList
static const u32 ASK_MS = 2000;
static const u32 SERVER_MS = 12000;  // no word from the room server for so long

static Network::WorldwideRooms::Room s_picked;
static bool s_isAsking = false;
static u32 s_serial = 0;  // which question an answer is for
static u32 s_nextMs = 0;
static u32 s_askedMs = 0;
static u32 s_watchedMs = 0;
static vu32 s_heardMs = 0;
static vu32 s_answer = ANSWER_NONE;
static vu32 s_isWatching = 0;
static vu32 s_number = 0;
static bool s_hasAsked = false;  // a room has been picked, and this console isn't in it yet
static volatile bool s_isGuestOnTrial = false;  // it came in to watch, and the host hasn't had their say yet: that comes by the end of the second vote at the latest

void WatchList() { s_watchedMs = NowMs(); }

void Pick(const Network::WorldwideRooms::Room& room) {
    const u32 now = NowMs();
    s_isAsking = false;
    s_picked = room;
    ++s_serial;
    s_answer = ANSWER_NONE;
    s_number = 0;
    s_heardMs = 0;
    s_askedMs = now;
    s_nextMs = now;
    s_hasAsked = true;
    s_isAsking = true;
}

void Cancel() {
    s_isAsking = false;
    s_answer = ANSWER_NONE;
    s_nextMs = 0;
}

void TakeBack() {
    if (!s_hasAsked) return;
    s_hasAsked = false;
    for (u32 i = 0; i < 2; ++i) Mgr::sInstance.SendAsk(s_picked.id, s_serial, true);  // (one can get lost; then the server has the host ask about them for a while)
}

Answer GetAnswer() { return static_cast<Answer>(s_answer); }
bool IsWatching() { return s_isWatching != 0; }
u32 GetRoomNumber() { return s_number; }
const wchar_t* GetHostName() { return s_picked.name; }

void Tick() {
    Mgr& mgr = Mgr::sInstance;
    if (!mgr.discoveryDone || mgr.traversalIp == 0) return;  // (the task thread is still using the sockets' buffers)
    const u32 now = NowMs();
    if (!s_isAsking) {
        if (now - s_watchedMs > WATCHED_MS || !IsPast(now, s_nextMs)) return;
        s_nextMs = now + LIST_MS;
        mgr.AskList(LivePacket::LIST_FRIENDS);
        return;
    }
    if (s_answer > ANSWER_WAIT) return;
    const u32 heardMs = s_heardMs;
    if (IsOver(now, heardMs != 0 ? heardMs : s_askedMs, SERVER_MS)) {
        s_answer = ANSWER_NO_SERVER;
        return;
    }
    if (!IsPast(now, s_nextMs)) return;
    s_nextMs = now + ASK_MS;  // as long as it waits: one who doesn't ask any more is forgotten
    mgr.SendAsk(s_picked.id, s_serial);
}

void OnAnswer(const LivePacket& packet) {
    if (packet.type == LivePacket::COME && packet.serial == s_serial) s_isGuestOnTrial = false;  // in there already: the host has let them stay
    if (!s_isAsking || s_answer > ANSWER_WAIT || packet.serial != s_serial) return;  // (about the room that was picked before, too)
    s_heardMs = NowMs();
    if (packet.type == LivePacket::WAIT) {
        s_answer = ANSWER_WAIT;
    } else if (packet.type == LivePacket::COME) {
        if (packet.room == 0) return;
        s_number = packet.room;
        s_isWatching = (packet.flags & LivePacket::COME_WATCHES) != 0;
        s_answer = ANSWER_COME;
    } else {
        switch (packet.flags) {
            case LivePacket::NO_DENIED: s_answer = ANSWER_DENIED; break;
            case LivePacket::NO_SILENT: s_answer = ANSWER_SILENT; break;
            case LivePacket::NO_FULL: s_answer = ANSWER_FULL; break;
            case LivePacket::NO_LATER: s_answer = ANSWER_LATER; break;
            default: s_answer = ANSWER_GONE; break;
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------------------
// The room's host
static const u32 GONE_MS = 9000;  // who waits for the answer asks every 2 seconds
static const u32 COMING_MS = 90000;  // who comes in to watch has to be there by then (the server says it again as long as nobody has answered)
static const u32 AGAIN_MS = 20000;  // whoever isn't let in is shown out again if they are still there, or back. Later they come with the room's code, so somebody asked them in
static const u32 LOBBY_MS = 1500;
static const float LAST_SECONDS = 3.0f;  // of a vote: no answer by then is a no
static const float FIRST_SECONDS = 8.0f;  // no new question that late: it waits for the next vote

struct Asker {
    enum State { FREE, NEW, ALLOWED, DENIED };
    vu32 state;
    u32 serial;  // the room server's number for them
    u32 pid;  // as they say
    u32 ip;  // where the server sees them: only of those who watch
    vu32 heardMs;
    u32 answeredMs;
    volatile bool isWatching;  // in the room already, or on the way: it wasn't in its lobby
    bool wasShown;  // the question was on the screen
    u8 players;
    u32 vr;
    wchar_t names[2][11];
};
static Asker s_askers[8];
static vu32 s_shown = 0;  // whom the question on the screen is about: the serial, 0: none of ours is up

// The room's place, for the server: between the lobby and the first vote nothing else of the game says that the races have begun
static vu32 s_lobbyMs = 0;  // when this console saw the lobby last, 0: not yet in this room
static vu32 s_freeMs = 0;  // and when a question could show up there last
static bool s_isStarting = false;

void ForgetAskers() {
    for (u32 i = 0; i < 8; ++i) s_askers[i].state = Asker::FREE;
    s_shown = 0;
    s_lobbyMs = 0;
    s_freeMs = 0;
    s_isStarting = false;
}

void OnLobbyShown() { s_isStarting = false; }
void OnLobbyStart() { s_isStarting = true; }
void OnTakenOver() {
    if (s_lobbyMs == 0) s_lobbyMs = NowMs() - 2 * LOBBY_MS;  // it came in between the races, and hasn't seen the lobby
}
bool IsInLobby() {
    const u32 seenMs = s_lobbyMs;
    return seenMs == 0 || !IsOver(NowMs(), seenMs, LOBBY_MS);
}

bool IsHostBusy() {
    const u32 freeMs = s_freeMs;
    return s_lobbyMs != 0 && (freeMs == 0 || IsOver(NowMs(), freeMs, LOBBY_MS));
}

static Asker* FindAsker(u32 serial) {
    for (u32 i = 0; i < 8; ++i) {
        if (s_askers[i].state != Asker::FREE && s_askers[i].serial == serial) return &s_askers[i];
    }
    return nullptr;
}

static s32 FindPid(u32 pid) {  // that player's console, -1: not in the room
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (mc == nullptr || controller == nullptr) return -1;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    for (s32 i = 0; i < mc->nodeCount && i < 32; ++i) {
        const u32 aid = mc->nodes[i].aid;
        if (mc->nodes[i].pid == pid && aid < 12 && aid != sub.localAid && (sub.availableAids >> aid & 1) != 0) return aid;
    }
    return -1;
}

// The console of the one who asked, -1: they aren't in the room. Whoever only asks can't be: they haven't got the room's number yet
static s32 GetAid(const Asker& asker) {
    if (!asker.isWatching) return -1;
    const s32 aid = FindPid(asker.pid);
    if (aid < 0) return -1;
    const u32* connection = static_cast<const u32*>(DWCi_GetGT2Connection(static_cast<u8>(aid)));
    if (connection == nullptr) return -1;
    if (connection[0] == asker.ip) return aid;
    const u32 ownIp = Mgr::sInstance.discoveredIp;  // from our own home: the connection has an address of the home
    return (ownIp == 0 || asker.ip == ownIp) && !IsPublicAddress(connection[0]) ? aid : -1;
}

static void BeginWatching(Asker& asker, u32 ip) {
    asker.ip = ip;
    asker.isWatching = true;
}

// For one more: a free place, else one whose question is answered, else one who is still on the way in (the server says it again)
static Asker* FindPlace() {
    Asker* answered = nullptr;
    Asker* coming = nullptr;
    for (u32 i = 0; i < 8; ++i) {
        Asker& asker = s_askers[i];
        if (asker.state == Asker::FREE) return &asker;
        if (asker.serial == s_shown) continue;
        if (asker.state != Asker::NEW) {
            if (answered == nullptr || static_cast<s32>(asker.answeredMs - answered->answeredMs) < 0) answered = &asker;
        } else if (asker.isWatching && GetAid(asker) < 0) {
            if (coming == nullptr || static_cast<s32>(asker.serial - coming->serial) < 0) coming = &asker;
        }
    }
    return answered != nullptr ? answered : coming;
}

void OnAsked(const LivePacket& packet, const LiveInfo& info) {
    if (packet.serial == 0) return;
    const u32 now = NowMs();
    const bool isWatching = (packet.flags & LivePacket::ASKED_WATCHES) != 0;
    Asker* asker = FindAsker(packet.serial);
    if ((packet.flags & LivePacket::ASKED_BACK) != 0) {  // (a question on the screen closes: IsQuestionUp)
        if (asker != nullptr && asker->state == Asker::NEW) asker->state = Asker::FREE;
        return;
    }
    if (asker != nullptr) {
        asker->heardMs = now;
        const u32 state = asker->state;
        if (state == Asker::ALLOWED || state == Asker::DENIED) Mgr::sInstance.SendAnswer(packet.serial, state == Asker::ALLOWED);  // it got lost
        else if (isWatching && !asker->isWatching) BeginWatching(*asker, packet.lanIp);  // the races have begun meanwhile
        return;
    }
    for (u32 i = 0; i < 8 && isWatching; ++i) {  // the same player again, with a new number: they went out, and come back in
        const Asker& other = s_askers[i];
        if (other.state != Asker::FREE && other.isWatching && other.pid == packet.ip && other.ip == packet.lanIp && other.serial != s_shown) asker = &s_askers[i];
    }
    if (asker == nullptr) asker = FindPlace();
    if (asker == nullptr) return;
    asker->state = Asker::FREE;  // (the menu's thread leaves it alone meanwhile)
    asker->serial = packet.serial;
    asker->pid = packet.ip;
    asker->heardMs = now;
    asker->isWatching = false;
    asker->wasShown = false;
    asker->players = info.players == 2 ? 2 : 1;
    asker->vr = info.vr;
    for (u32 n = 0; n < 2; ++n) {
        memcpy(asker->names[n], info.names[n], 10 * sizeof(wchar_t));
        asker->names[n][10] = 0;
    }
    if (isWatching) BeginWatching(*asker, packet.lanIp);
    OS::Report("Find a Room: somebody asks to come in (%d)%s\n", packet.serial, isWatching ? ", and watches" : "");
    asker->state = Asker::NEW;
}

static void AnswerAsker(Asker& asker, bool isYes) {
    OS::Report("Find a Room: %d %s\n", asker.serial, isYes ? "may come in" : "may not");
    asker.answeredMs = NowMs();
    asker.state = isYes ? Asker::ALLOWED : Asker::DENIED;
    Mgr::sInstance.SendAnswer(asker.serial, isYes);
    const s32 aid = isYes ? -1 : GetAid(asker);
    if (aid >= 0) Network::HostSwitch::Kick(static_cast<u32>(aid));
}

// The question's two buttons (DirectJoinUI.cpp's Controller)
void OnHostClick(u32 choice) {
    Asker* asker = FindAsker(s_shown);
    s_shown = 0;
    if (asker != nullptr && asker->state == Asker::NEW) AnswerAsker(*asker, choice == 0);
}

bool IsHostAsked() { return s_shown != 0; }

static Pages::YesNoPopUp* GetBox() { return SectionMgr::sInstance->curSection->Get<Pages::YesNoPopUp>(); }

static bool IsHostOfRoom() {
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (!Mgr::IsHost() || Mgr::sInstance.stage != STAGE_IN_ROOM || controller == nullptr) return false;
    const RKNet::ControllerSub& sub = controller->subs[controller->currentSub];
    return sub.hostAid == sub.localAid || (sub.hostAid >= 12 && controller->roomType == RKNet::ROOMTYPE_FROOM_HOST && sub.localAid < 12);  // (nobody is the host while it is alone in there)
}

// Who is asked about next. Forgets whoever isn't waiting any more, and shows out again whoever wasn't let in
static Asker* GetNext(bool isVote) {
    const u32 now = NowMs();
    Asker* next = nullptr;
    for (u32 i = 0; i < 8; ++i) {
        Asker& asker = s_askers[i];
        if (asker.state == Asker::FREE || asker.serial == s_shown) continue;
        const s32 aid = GetAid(asker);
        if (aid >= 0 && asker.state == Asker::DENIED && !IsOver(now, asker.answeredMs, AGAIN_MS)) Network::HostSwitch::Kick(static_cast<u32>(aid));
        if (aid < 0 && IsOver(now, asker.heardMs, asker.isWatching ? COMING_MS : GONE_MS)) {
            asker.state = Asker::FREE;
            continue;
        }
        if (asker.state != Asker::NEW || (asker.isWatching ? aid < 0 : isVote)) continue;
        if (next == nullptr || static_cast<s32>(asker.serial - next->serial) < 0) next = &asker;
    }
    return next;
}

static wchar_t s_question[128];
static wchar_t s_allow[] = L"Allow";
static wchar_t s_deny[] = L"Deny";

static void Ask(Page& under, Asker& asker) {
    Pages::YesNoPopUp* box = GetBox();
    if (box == nullptr) return;
    const wchar_t* const first = asker.names[0][0] != 0 ? asker.names[0] : L"Somebody";
    wchar_t who[32];
    if (asker.players == 2 && asker.names[1][0] != 0) swprintf(who, 32, L"%ls and %ls", first, asker.names[1]);
    else swprintf(who, 32, asker.players == 2 ? L"%ls and a guest" : L"%ls", first);
    swprintf(s_question, 128, asker.isWatching ? L"%ls came in to watch.\nLet them play? (%d VR)" : asker.players == 2 ? L"%ls\nwant to join. (%d VR)" : L"%ls\nwants to join. (%d VR)", who, asker.vr);
    box->Reset();
    Text::Info question;
    question.strings[0] = s_question;
    box->SetMessageBoxMsg(UI::BMG_TEXT, &question);
    SetAskerButtons(*box, s_allow, s_deny);
    s_shown = asker.serial;
    asker.wasShown = true;
    under.AddPageLayer(Pages::YesNoPopUp::id, 0);
}

// The question on the screen: false if it is over. Its player has given up, or the time is up: then it closes by itself
static bool IsQuestionUp(bool isOver) {
    if (s_shown == 0) return false;
    Pages::YesNoPopUp* box = GetBox();
    const Asker* asker = FindAsker(s_shown);
    if (box == nullptr) {
        s_shown = 0;
        return false;
    }
    const bool isGone = asker == nullptr || asker->state != Asker::NEW || (asker->isWatching ? GetAid(*asker) < 0 : IsOver(NowMs(), asker->heardMs, GONE_MS));
    if ((isGone || isOver) && box->currentState == STATE_ACTIVE) {
        s_shown = 0;
        box->EndStateAnimated(1, 0.0f);
    }
    return true;
}

void UpdateLobby(Page& room, bool isFree) {
    // once the room goes on to the races, or is closed, that waits for its own page to be on top: no question then
    const bool isClosing = s_isStarting || room.currentState != STATE_ACTIVE || room.updateState || UI::EventTablePage::IsRoomClosing();
    const bool canAsk = !isClosing && isFree && SectionMgr::sInstance->curSection->GetTopLayerPage() == &room;
    if (!isClosing) s_lobbyMs = NowMs();
    if (canAsk || (!isClosing && s_shown != 0)) s_freeMs = NowMs();
    if (!IsHostOfRoom()) return;
    if (IsQuestionUp(isClosing) || !canAsk) return;
    Asker* next = GetNext(false);
    if (next != nullptr) Ask(room, *next);
}

// A player who came in to watch and isn't let in: the host's kick closes the connection, and the game's words for that are about a connection that was lost
static bool s_isShownOut = false;
static wchar_t s_shownOut[128];
static u32 s_votes = 0;

static void SetShownOutText(Pages::Click& box) {
    s_isShownOut = false;
    swprintf(s_shownOut, 128, L"%ls didn't let you in.\n\nYou can ask this room again\nin 10 minutes.", s_picked.name[0] != 0 ? s_picked.name : L"The host");
    Text::Info info;
    info.strings[0] = s_shownOut;
    box.SetMessageWindowText(UI::BMG_TEXT, &info);
}

static void TellWhoIsShownOut() {
    if (Network::HostSwitch::IsKicked()) {
        LastRoom::Forget();
        if (s_isGuestOnTrial) s_isShownOut = true;
        s_isGuestOnTrial = false;
    }
    if (!s_isShownOut) return;
    const Section* section = SectionMgr::sInstance->curSection;
    Pages::MessageBox* box = section->Get<Pages::MessageBox>();  // the vote's
    Pages::MessageBoxTransparent* lobbyBox = section->Get<Pages::MessageBoxTransparent>();
    if (box != nullptr && (box->currentState == STATE_ENTERING || box->currentState == STATE_ACTIVE)) SetShownOutText(*box);
    else if (lobbyBox != nullptr && (lobbyBox->currentState == STATE_ENTERING || lobbyBox->currentState == STATE_ACTIVE)) SetShownOutText(*lobbyBox);
}

void OnRoomEntered(bool isWatching) {
    s_hasAsked = false;
    s_isGuestOnTrial = isWatching;
    s_isShownOut = false;
    s_votes = 0;
}

void OnVoteBegin() {
    s_isShownOut = false;
    if (++s_votes > 2) s_isGuestOnTrial = false;
}

void UpdateGuestLobby() { TellWhoIsShownOut(); }

void UpdateVote(Pages::SELECTStageMgr& stage) {
    TellWhoIsShownOut();
    if (!IsHostOfRoom()) return;
    Section* section = SectionMgr::sInstance->curSection;
    const float left = stage.status >= Pages::SELECTStageMgr::STATUS_VR_PAGE ? stage.countdown.countdown : 60.0f;
    const bool isOver = left <= LAST_SECONDS;
    if (isOver) {  // nobody was there to answer. (Who came in too late for this vote's question is asked about at the next one)
        for (u32 i = 0; i < 8; ++i) {
            Asker& asker = s_askers[i];
            if (asker.state == Asker::NEW && asker.wasShown && GetAid(asker) >= 0) AnswerAsker(asker, false);
        }
    }
    if (IsQuestionUp(isOver) || left < FIRST_SECONDS) return;
    Page* list = section->pages[PAGE_VR];  // the list of the players, the vote's first page
    if (list == nullptr || list->currentState != STATE_ACTIVE || list->updateState || section->GetTopLayerPage() != list) return;
    Asker* next = GetNext(true);
    if (next != nullptr) Ask(*list, *next);
}

}  // namespace FindRoom
}  // namespace DirectJoin
}  // namespace Pulsar
