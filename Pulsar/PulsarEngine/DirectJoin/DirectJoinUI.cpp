/*
 *   Modified by Optllizer
 *   Based on code by patchzy
 *   Based on original work by Alex Chadwick
 * 
 * Copyright (C) 2026, patchzy
 * Copyright (C) 2026, Optllizer
 * Copyright (C) 2014, Alex Chadwick
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
 
#include <DirectJoin/DirectJoinUI.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <DirectJoin/JoinCode.hpp>
#include <DirectJoin/DiscordJoin.hpp>
#include <DirectJoin/LastRoom.hpp>
#include <DirectJoin/FindRoom.hpp>
#include <Network/OnlineMode.hpp>
#include <UI/RoomList/RoomList.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Page/Other/YesNo.hpp>
#include <MarioKartWii/UI/Page/Other/Message.hpp>
#include <MarioKartWii/UI/Page/Other/ActionLess.hpp>
#include <MarioKartWii/UI/Page/Other/RegisterFriend.hpp>
#include <MarioKartWii/UI/Page/Other/WFCConnect.hpp>
#include <MarioKartWii/UI/Page/Other/FriendRoom.hpp>
#include <MarioKartWii/UI/Page/Other/GlobeSearch.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <Settings/UI/ExpWFCMainPage.hpp>
#include <PulsarSystem.hpp>
#include <MarioKartWii/UI/Text/Text.hpp>
#include <UI/UI.hpp>
#include <include/c_wchar.h>

namespace Pulsar {
namespace DirectJoin {

// Lazily placement-new'd on first use so Page::Page() runs when the game is up, not at
// boot-time static init (which crashes). Aligned storage, never freed.
static u64 s_controllerBuf[(sizeof(Controller) + 7) / 8];
static Controller* s_controller = nullptr;

Controller& Controller::Get() {
    if (s_controller == nullptr) s_controller = new (s_controllerBuf) Controller();
    return *s_controller;
}

Controller::Controller() {
    onRoleHandler.subject = this;
    onRoleHandler.ptmf = &Controller::OnRoleClick;
    onCodeOkHandler.subject = this;
    onCodeOkHandler.ptmf = &Controller::OnCodeOk;
    onKindHandler.subject = this;
    onKindHandler.ptmf = &Controller::OnKindClick;
    onBackHandler.subject = this;
    onBackHandler.ptmf = &Controller::OnBackClick;
    onLobbyBackHandler.subject = this;
    onLobbyBackHandler.ptmf = &Controller::OnLobbyBackClick;
    onAskerHandler.subject = this;
    onAskerHandler.ptmf = &Controller::OnAskerClick;
}

static UIStep s_step = UISTEP_NONE;
static u32 s_prepFrames = 0;
static bool s_pendingEntry = false;  // open the role popup on the next poll
static bool s_shouldEnterRoom = false;  // WFCConnect::GetNextPage should return the friend room
static PageId s_enterTarget = PAGE_FRIEND_ROOM_WAITING;  // or the game's search page, for a worldwide race
static UIStep s_backTrackedStep = UISTEP_NONE;  // the question s_roleBackReleased is about
static bool s_messageToFirst = false;  // the error box on screen goes back to the first question, not to the role's: a worldwide search's, or the last room's
static u32 s_backRoom = 0;  // the room of "Go back to the room you were in?"
static bool s_isGoingBack = false;  // the search under way is for it
static bool s_isFinding = false;  // it is for a room of the list
static bool s_messageToFind = false;  // the error box on screen goes back to the list
static bool s_isFindMessage = false;  // it is one of Find a Room's: B closes it like A
static bool s_isLeaving = false;  // TakeLeaveRequest
static u32 s_shownAnswer = 0;  // which of FindRoom's answers the waiting box shows
// One question right after another uses the same popup page: the next one is only set up once the first has left the layer stack (set up
// from the first one's own click, the popup would never close). 1: the role's question, 2: the worldwide / friend room one
static u32 s_deferredAsk = 0;
static u32 s_enterWatchdog = 0;  // frames spent in UISTEP_ENTERING
static PageId s_pendingLayer = PAGE_NONE;  // pushed once the section's layer stack is settled
static Page* s_pendingLayerFrom = nullptr;
static u32 s_pendingLayerFrames = 0;
static u32 s_hostWaitBmg = 0;  // guest: the text shown since the host answered (waiting for its room, or for one of its races), 0 if none yet
static u32 s_hostWaitFrames = 0;  // frames the host's answers have asked for another text than the one shown
static Pages::MessageBox* s_statusBox = nullptr;
static bool s_sawStatusActive = false;  // status box reached ACTIVE at least once
static Pages::RegisterFriend* s_numpad = nullptr;
static bool s_numpadHandlerSwapped = false;
static wchar_t s_text[256];
static wchar_t s_text2[256];
static Pages::AutoEnding* s_actionLessBox = nullptr;
// Not in the pack this comes from. Set when a Direct Join room is left (DirectJoinEntry.cpp's ReturnToRoleChoice): the next connect screen
// then opens "Create a Room / Join a Room" at once, without the two notices. ResetDirectJoinUIState leaves it alone, as the new session's
// login gate resets the UI before the entry reads it
static bool s_roleChoiceReturn = false;
// B on the role popup leaves Direct Join, but only once B has been up since the popup came: B still held from the number pad (where it
// erases digits, and closes the pad when it is empty) doesn't
static bool s_roleBackReleased = false;
static u32 s_goBackNext = 0;  // GoBackNext's room, kept over the reset as s_roleChoiceReturn, which comes with it

void ArmRoleChoiceReturn() { s_roleChoiceReturn = true; }
bool IsRoleChoiceReturnArmed() { return s_roleChoiceReturn; }
void DisarmRoleChoiceReturn() {
    s_roleChoiceReturn = false;
    s_goBackNext = 0;
}
void GoBackNext(u32 room) { s_goBackNext = room; }

void ResetDirectJoinUIState() {
    OS::Report("DJ-DBG: [ResetDirectJoinUIState] Clearing UI flags.\n");
    s_isFindMessage = false;
    s_step = UISTEP_NONE;
    s_prepFrames = 0;
    s_pendingEntry = false;
    s_shouldEnterRoom = false; // This flag determines if we get sent back to the room
    s_statusBox = nullptr;
    s_sawStatusActive = false;
    s_actionLessBox = nullptr;
    s_numpad = nullptr;
    s_numpadHandlerSwapped = false;
    s_enterWatchdog = 0;
    s_pendingLayer = PAGE_NONE;
    s_pendingLayerFrom = nullptr;
    s_pendingLayerFrames = 0;
    s_hostWaitBmg = 0;
    s_hostWaitFrames = 0;
    s_roleBackReleased = false;
    s_backTrackedStep = UISTEP_NONE;
    s_messageToFirst = false;
    s_isGoingBack = false;
    s_isFinding = false;
    s_messageToFind = false;
    s_isLeaving = false;
    s_deferredAsk = 0;
}
void RequestDirectJoinEntry() {
    ResetDirectJoinUIState();
    Mgr::sInstance.Reset();
    s_pendingEntry = true;
}

static const wchar_t* GetNatString() {
    Mgr& mgr = Mgr::sInstance;
    if (mgr.publicIp == 0) return L"OFFLINE";
    if (mgr.portMapped) return L"OPEN";
    if (mgr.cgnatSuspected) return L"STRICT";
    return L"MODERATE";
}

// Not in the pack this comes from: whether the room server has the room, when there is one (GetTraversalServer)
static const wchar_t* GetRoomServerString() {
    const char* host = nullptr;
    u16 port = 0;
    if (!GetTraversalServer(host, port)) return nullptr;
    const Mgr& mgr = Mgr::sInstance;
    if (mgr.traversalTaken) return L"code in use";
    if (mgr.traversalRegistered) return L"connected";
    if (mgr.traversalIp == 0) return L"not found";
    return L"no answer";
}

bool ShouldEnterFriendRoom() { return s_shouldEnterRoom; }
PageId GetEnterTargetPage() { return s_enterTarget; }

static Section* CurSection() {
    if (SectionMgr::sInstance == nullptr) return nullptr;
    return SectionMgr::sInstance->curSection;
}

static Pages::WFCConnect* CurWFC() {
    Section* section = CurSection();
    if (section == nullptr) return nullptr;
    return section->Get<Pages::WFCConnect>();
}

// The game's layer stack is 10 pages from Section+0x354, the top at [layerCount - 1]. Section.hpp
// declares pages[0xD2] and activePages[11] from 0x350, but the game has 0xD3 page slots, so its
// layer i is activePages[i + 1] in that header (as ExpCupSelect::IsTopLayer and ExpSection's own
// push already use it). The pack this comes from has the same header and read activePages[i]:
// the slot below every layer, so the check below never saw the TOP layer - the one closing.
// Popups were then pushed on top of closing ones, which stayed in the stack (the same page
// pushed again over itself even stays there deactivated for good), until all 10 slots were
// full: the game's pop of a full stack then sets layerCount to -1 (see the RemovePageLayers
// patch below), and the next pop crashed (the friend room entry on the guest).
static const u32 maxLayers = 10;
static Page* LayerAt(const Section* section, u32 i) {
    return section->activePages[i + 1];
}

// Section::UpdateLayers only ever pops the TOP layer: a page that ends while another layer
// sits above it is stuck in activePages in STATE_EXITED forever, is never deactivated, and
// blocks every pop/OnResume below it. Our popups all open from another popup's click
// handler (which ends that popup), so pushing straight away from the handler would stack a
// layer on top of an exiting page - the request is queued instead and issued once nothing
// in the stack is mid-exit. Entering/activating layers are fine: those still pop in order.
static bool LayersSettled(const Section* section) {
    if (section->layerCount == 0 || section->layerCount > maxLayers) return false;
    for (u32 i = 0; i < section->layerCount; ++i) {
        const Page* page = LayerAt(section, i);
        if (page == nullptr) continue; // Skip null pointers instead of deadlocking
        const PageState state = page->currentState;
        if (state == STATE_EXITING || state == STATE_EXITED || page->updateState) return false;  // (updateState: its end has been asked for, after its button's animation)
    }
    return true;
}

// Not in the pack this comes from. A popup is only pushed if it isn't in the stack already (the
// same page twice would leave one of them there deactivated for good) and if it doesn't fill the
// 10th and last slot (a full stack can't be popped safely). Until then the request stays queued.
static bool CanPushLayer(const Section* section, PageId id) {
    if (section->layerCount + 1 >= maxLayers) return false;
    const bool isList = static_cast<u32>(id) == UI::RoomList::id;  // (the pack's own pages aren't in the game's table)
    const Page* page = isList ? static_cast<const Page*>(UI::ExpSection::GetSection()->GetPulPage<UI::RoomList>()) : section->pages[id];
    for (u32 i = 0; i < section->layerCount; ++i) {
        if (LayerAt(section, i) == page) return false;
    }
    return true;
}

// Section::RemovePageLayers (which only EnterFriendRoom uses: the game never calls it) clears
// the slot ABOVE the top layer before lowering layerCount: activePages[layerCount], 0x354 +
// layerCount * 4. With all 10 layers in use that is layerCount itself (0x37c), so a pop from a
// full stack set it to 0 and then -1. Clear the removed slot (0x350 + layerCount * 4) instead.
kmWrite32(0x80623354, 0x93e30350);  // stw r31, 0x350(r3), was stw r31, 0x354(r3)

// `from` is the page the layer is pushed from (Page::AddPageLayer also reinits that page's
// input manager, which the section-level push does not do); it falls back to the connect
// page if it went away while the request was queued.
static void RequestLayer(PageId id, Page* from) {
    s_pendingLayer = id;
    s_pendingLayerFrom = from;
    s_pendingLayerFrames = 0;
}

static UI::RoomList::Purpose s_listPurpose = UI::RoomList::PURPOSE_ROLE;  // what the list page is for when it comes up next: until then it may still be closing as the last one

static void IssuePendingLayer(Section* section) {
    const PageId id = s_pendingLayer;
    if (static_cast<u32>(id) == UI::RoomList::id) UI::RoomList::SetPurpose(s_listPurpose);
    Page* from = s_pendingLayerFrom;
    s_pendingLayer = PAGE_NONE;
    s_pendingLayerFrom = nullptr;
    if (from == nullptr || from->currentState != STATE_ACTIVE) from = CurWFC();
    if (from != nullptr) {
        from->AddPageLayer(id, 0);
    } else {
        section->AddPageLayerAnimated(id, 0);
    }
}

static void ShowActionLess(u32 bmgId, const Text::Info* info = nullptr) {
    Section* section = CurSection();
    if (section == nullptr) return;
    
    // Grab the standard AutoEnding page instead
    Pages::AutoEnding* box = section->Get<Pages::AutoEnding>();
    if (box == nullptr) return;
    
    box->SetMessageWindowText(bmgId, info);
    s_actionLessBox = box;
    
    // Request the AutoEnding ID
    RequestLayer(Pages::AutoEnding::id, section->GetTopLayerPage());
}

static void ShowActionLess(wchar_t* text) {
    Text::Info info;
    info.strings[0] = text;
    ShowActionLess(UI::BMG_TEXT, &info);
}

// Prepare the shared MessageBox with a one-string message and queue it; it stays
// addressable via s_statusBox for in-place refreshes (host code / guest search progress).
static void ShowMessage(u32 bmgId, const Text::Info* info = nullptr) {
    Section* section = CurSection();
    if (section == nullptr) return;
    Pages::MessageBox* box = section->Get<Pages::MessageBox>();
    if (box == nullptr) return;
    box->Reset();
    box->SetMessageWindowText(bmgId, info);
    box->nextPageId = PAGE_NONE;
    s_statusBox = box;
    s_sawStatusActive = false;
    RequestLayer(Pages::MessageBox::id, section->GetTopLayerPage());
}

static void ShowMessage(wchar_t* text) {
    Text::Info info;
    info.strings[0] = text;
    ShowMessage(UI::BMG_TEXT, &info);
}

static bool StatusBoxActive() {
    return s_statusBox != nullptr && s_statusBox->currentState == STATE_ACTIVE;
}

// The status MessageBox was shown and the user has since dismissed it (pressing A ends the
// page, so it leaves STATE_ACTIVE). Entering the room while it is still animating out is
// fine now that EnterFriendRoom collapses the layer stack itself.
static bool StatusBoxDismissed() {
    if (!s_sawStatusActive) return false;
    if (s_statusBox == nullptr) return true;
    return s_statusBox->currentState != STATE_ACTIVE;
}

static void RefreshStatusBox(u32 bmgId, const Text::Info* info = nullptr) {
    if (s_statusBox == nullptr) return;
    s_statusBox->SetMessageWindowText(bmgId, info);
}

static void RefreshStatusBox(wchar_t* text) {
    if (s_statusBox == nullptr) return;
    Text::Info info;
    info.strings[0] = text;
    s_statusBox->SetMessageWindowText(UI::BMG_TEXT, &info);
}

static void OpenList(UI::RoomList::Purpose purpose) {
    s_listPurpose = purpose;
    RequestLayer(static_cast<PageId>(UI::RoomList::id), CurWFC());
}

static bool HasListPage() {
    const char* host = nullptr;
    u16 port = 0;
    return CurSection() != nullptr && UI::RoomList::IsAvailable() && GetTraversalServer(host, port);
}

static void AskRole() {
    Section* section = CurSection();
    if (section == nullptr) return;
    if (HasListPage()) {
        OpenList(UI::RoomList::PURPOSE_ROLE);
        return;
    }
    Pages::YesNoPopUp* box = section->Get<Pages::YesNoPopUp>();
    if (box == nullptr) return;
    
    box->Reset();
    box->SetMessageBoxMsg(UI::BMG_DJ_ASK_ROLE, nullptr);

    box->PrepareButton(0, UI::BMG_DJ_HOST, nullptr, 0, Controller::Get().onRoleHandler);
    box->PrepareButton(1, UI::BMG_DJ_JOIN, nullptr, 0, Controller::Get().onRoleHandler);
    box->initialButtonIdx = 0;
    RequestLayer(Pages::YesNoPopUp::id, CurWFC());
}

// Not in the pack this comes from: the question before the role's, when worldwide rooms are offered (DirectWorldwide.cpp). Its texts
// are in the code, as the room code's message
static wchar_t s_kindQuestion[] = L"Play worldwide, or\nopen a friend room?";
static wchar_t s_kindWorldwide[] = L"Worldwide";
static wchar_t s_kindFriendRoom[] = L"Friend Room";
static wchar_t s_worldwidePrep[] = L"Connecting to the room server...";
static wchar_t s_worldwideNoServer[] = L"The room server didn't answer.\n\nWorldwide races need it to find\nother players. Try again later.";
static wchar_t s_findGone[] = L"That room is gone.";
static wchar_t s_findFull[] = L"That room is full.\n\nTry again when somebody leaves.";
static wchar_t s_findLater[] = L"You've looked into many rooms.\n\nTry again in a few minutes.";
static wchar_t s_findNoServer[] = L"The room server didn't answer.\n\nTry again later, or join\nwith a friend's room code.";
static wchar_t s_worldwideNotFound[] = L"The room server wasn't found.\n\nCheck this console's internet\nconnection, then try again.";

static void AskKind() {
    Section* section = CurSection();
    if (section == nullptr) return;
    Pages::YesNoPopUp* box = section->Get<Pages::YesNoPopUp>();
    if (box == nullptr) return;

    box->Reset();
    Text::Info question;
    question.strings[0] = s_kindQuestion;
    box->SetMessageBoxMsg(UI::BMG_TEXT, &question);
    Text::Info worldwide;
    worldwide.strings[0] = s_kindWorldwide;
    box->PrepareButton(0, UI::BMG_TEXT, &worldwide, 0, Controller::Get().onKindHandler);
    Text::Info friendRoom;
    friendRoom.strings[0] = s_kindFriendRoom;
    box->PrepareButton(1, UI::BMG_TEXT, &friendRoom, 0, Controller::Get().onKindHandler);
    box->initialButtonIdx = 0;
    RequestLayer(Pages::YesNoPopUp::id, CurWFC());
}

// Not in the pack this comes from: a friend room this console dropped out of (LastRoom.hpp)
static wchar_t s_backQuestion[] = L"Go back to the room\nyou were in?";
static wchar_t s_backYes[] = L"Yes";
static wchar_t s_backNo[] = L"No";
static wchar_t s_backLooking[] = L"Looking for your room...";
static wchar_t s_backGone[] = L"That room is gone.\n\nNobody is in it any more.";
static wchar_t s_backUnreachable[] = L"The room couldn't be reached.\n\nYou can try again.";

static void SetBackQuestion(Pages::YesNoPopUp& box, const PtmfHolder_2A<Controller, void, u32, PushButton&>& handler) {
    box.Reset();
    Text::Info question;
    question.strings[0] = s_backQuestion;
    box.SetMessageBoxMsg(UI::BMG_TEXT, &question);
    Text::Info yes;
    yes.strings[0] = s_backYes;
    box.PrepareButton(0, UI::BMG_TEXT, &yes, 0, handler);
    Text::Info no;
    no.strings[0] = s_backNo;
    box.PrepareButton(1, UI::BMG_TEXT, &no, 0, handler);
    box.initialButtonIdx = 0;
}

static void StartSearch() {
    s_step = UISTEP_GUEST_SEARCH;
    s_prepFrames = 0; // Reset frame counter for the 60-second timeout
    s_hostWaitBmg = 0;  // this search's box starts with "looking": whatever the host says first is shown
    s_hostWaitFrames = 0;
}

static void GoBack(u32 room) {
    Mgr::sInstance.StartJoin();
    Mgr::sInstance.SetJoinRoom(room);
    StartSearch();
    s_isGoingBack = true;
    ShowActionLess(s_backLooking);
}

// Direct Join's own first question: worldwide or friend room when worldwide rooms are offered, else the role's
static void SetFirstStep() { s_step = worldwideOffered ? UISTEP_ASK_KIND : UISTEP_ASK_ROLE; }

// The first question of Direct Join's menus: that one, or before it whether to go back to a room this console dropped out of. The room server knows where
// that is by now
static void AskFirst() {
    const char* host = nullptr;
    u16 port = 0;
    const bool hasServer = GetTraversalServer(host, port);
    const u32 next = s_goBackNext;
    s_goBackNext = 0;
    if (next != 0 && hasServer) {
        GoBack(next);
        return;
    }
    s_backRoom = hasServer ? LastRoom::Get(LastRoom::MODE_DIRECT) : 0;
    Section* section = CurSection();
    Pages::YesNoPopUp* box = nullptr;
    if (section != nullptr) box = section->Get<Pages::YesNoPopUp>();
    if (s_backRoom != 0 && box != nullptr) {
        s_step = UISTEP_ASK_BACK;
        SetBackQuestion(*box, Controller::Get().onBackHandler);
        RequestLayer(Pages::YesNoPopUp::id, CurWFC());
        return;
    }
    SetFirstStep();
    if (worldwideOffered) AskKind();
    else AskRole();
}

// ---- Find a Room
static void StartFind() {
    Mgr::sInstance.StartJoin();  // the game's socket, which the list is asked for through, as well as what comes after
    Network::WorldwideRooms::Forget();
    s_isFinding = false;
    s_step = UISTEP_FIND_PREP;
    s_prepFrames = 0;
    ShowActionLess(s_worldwidePrep);
}

static void CloseWaitingBox() {
    if (s_actionLessBox != nullptr) s_actionLessBox->EndStateAnimated(0, 0.0f);
}

static void ShowFindError(wchar_t* text, bool isBackToList) {
    CloseWaitingBox();
    FindRoom::Cancel();
    s_isFinding = false;
    s_messageToFind = isBackToList;
    s_isFindMessage = true;
    ShowMessage(text);
    s_step = UISTEP_MESSAGE;
}

void OnRolePicked(u32 role) {
    Mgr& mgr = Mgr::sInstance;
    if (role == UI::RoomList::ROLE_HOST) {
        mgr.StartHost();
        s_step = UISTEP_HOST_PREP;
        s_prepFrames = 0;
        ShowActionLess(UI::BMG_DJ_HOST_PREP);
    } else if (role == UI::RoomList::ROLE_CODE) {
        mgr.StartJoin();
        s_step = UISTEP_GUEST_ENTER_CODE;
        RequestLayer(PAGE_REGISTER_FRIEND, CurWFC());
    } else {
        StartFind();
    }
}

static const wchar_t* GetHostText(const wchar_t* unknown = L"The host") {  // for "%ls..."
    const wchar_t* name = FindRoom::GetHostName();
    return name[0] != 0 ? name : unknown;
}

void OnFriendRoomPicked(const Network::WorldwideRooms::Room& room) {
    FindRoom::Pick(room);
    s_step = UISTEP_FIND_ASK;
    s_shownAnswer = FindRoom::ANSWER_NONE;
    swprintf(s_text, 256, L"Asking %ls...", GetHostText(L"the host"));
    ShowActionLess(s_text);
}

void OnListBack(bool isRole) {
    if (!isRole) {  // from the list to the three choices
        Mgr::sInstance.Reset();
        s_step = UISTEP_ASK_ROLE;
        s_deferredAsk = 1;
    } else if (worldwideOffered) {
        s_step = UISTEP_ASK_KIND;
        s_deferredAsk = 2;
    } else {
        s_isLeaving = true;
    }
}

bool TakeLeaveRequest() {
    const bool isLeaving = s_isLeaving;
    s_isLeaving = false;
    return isLeaving;
}

bool CancelFind() {
    if (s_step == UISTEP_MESSAGE && s_isFindMessage) {
        if (StatusBoxActive() && !s_statusBox->updateState && CurSection()->GetTopLayerPage() == s_statusBox) s_statusBox->EndStateAnimated(1, 0.0f);
        return true;
    }
    const bool isSearch = s_step == UISTEP_GUEST_SEARCH && s_isFinding;
    if (s_step != UISTEP_FIND_PREP && s_step != UISTEP_FIND_ASK && !isSearch) return false;
    if (s_actionLessBox == nullptr || s_actionLessBox->currentState != STATE_ACTIVE) return true;  // (still coming up: B does nothing yet)
    CloseWaitingBox();
    FindRoom::TakeBack();
    FindRoom::Cancel();
    if (s_step == UISTEP_FIND_ASK) {  // the list again: its socket is still there
        s_step = UISTEP_FIND_LIST;
        OpenList(UI::RoomList::PURPOSE_FRIENDS);
        return true;
    }
    Mgr::sInstance.Reset();
    s_isFinding = false;
    s_step = UISTEP_ASK_ROLE;
    s_deferredAsk = 1;
    return true;
}

void SetAskerButtons(Pages::YesNoPopUp& box, wchar_t* yes, wchar_t* no) {
    Text::Info first;
    first.strings[0] = yes;
    box.PrepareButton(0, UI::BMG_TEXT, &first, 0, Controller::Get().onAskerHandler);
    Text::Info second;
    second.strings[0] = no;
    box.PrepareButton(1, UI::BMG_TEXT, &second, 0, Controller::Get().onAskerHandler);
    box.initialButtonIdx = 0;
}

void Controller::OnAskerClick(u32 choice, PushButton& button) { FindRoom::OnHostClick(choice); }

void Controller::OnBackClick(u32 choice, PushButton& button) {
    if (choice == 0) {
        GoBack(s_backRoom);
    } else {
        LastRoom::Forget();
        SetFirstStep();
        s_deferredAsk = worldwideOffered ? 2 : 1;  // once this popup is gone
    }
}

// Looks for the room of a code: typed, or from an invite on Discord
static void SearchRoom(u64 code, u32 ip, u32 variant) {
    Mgr::sInstance.joinCode = code;  // what the guest looks up on the room server (DirectTransport.cpp)
    Mgr::sInstance.SetJoinTarget(ip, variant);
    StartSearch();
}

// The connection of a room's console was gone for a while, and the others went on without it: it sits alone in its lobby then, as its own host. The room server
// tells it so (LiveRoom.cpp), or Retro WFC's list (LastRoom.cpp). Asked once each time that happens
static bool s_isLobbyBackPicked = false;
static u32 s_lobbyBackRoom = 0;  // Retro WFC: the one it was asked about
void Controller::OnLobbyBackClick(u32 choice, PushButton& button) {
    if (choice != 0) LastRoom::Stay();
    else if (Mgr::IsActive()) s_isLobbyBackPicked = true;
    else LastRoom::GoBackNext(s_lobbyBackRoom);  // Retro WFC: the lobby leaves the room by itself, see below
}

void UpdateLobbyQuestion(Page& room) {
    static bool isAsked = false;
    const Mgr& mgr = Mgr::sInstance;
    Section* section = CurSection();
    const bool isThere = Mgr::IsActive() ? Mgr::IsHost() && mgr.liveIsOthers : LastRoom::GetOthersRoom() != 0;
    if (!isThere || section == nullptr) {
        isAsked = false;
        s_isLobbyBackPicked = false;
        return;
    }
    if (room.currentState != STATE_ACTIVE || section->GetTopLayerPage() != &room) return;
    if (s_isLobbyBackPicked) {
        s_isLobbyBackPicked = false;
        LeaveToGoBack(mgr.GetRoomNumber());
        return;
    }
    const RKNet::Controller* controller = RKNet::Controller::sInstance;
    if (isAsked || controller->subs[controller->currentSub].connectionCount > 1) return;
    Pages::YesNoPopUp* box = section->Get<Pages::YesNoPopUp>();
    if (box == nullptr) return;
    isAsked = true;
    s_lobbyBackRoom = LastRoom::GetOthersRoom();
    SetBackQuestion(*box, Controller::Get().onLobbyBackHandler);
    // Retro WFC: for the lobby this is its Back button's question ("Close the room?"), whose first answer leaves the room (Pages::FriendRoom::OnResume). Then the
    // online main menu goes on (DirectJoinEntry.cpp's FriendRoomWaitingGetNextPage, Settings/UI/ExpWFCMainPage.cpp)
    if (!Mgr::IsActive()) static_cast<Pages::FriendRoom&>(room).displayedPage = 4;
    room.AddPageLayer(Pages::YesNoPopUp::id, 0);
}

// After the notices: with an invite that was accepted on Discord (DiscordJoin.hpp) straight on to its room, else the first question
static void Begin() {
    u64 code;
    u32 ip = 0;
    u32 variant = 0;
    if (!TakeInviteCode(code) || DecodeJoinCode(code, ip, variant) != CODE_OK) {
        AskFirst();
        return;
    }
    Mgr::sInstance.StartJoin();
    SearchRoom(code, ip, variant);
    ShowActionLess(UI::BMG_DJ_LOOKING);
}

void Controller::OnKindClick(u32 choice, PushButton& button) {
    // as OnRoleClick: the popup ends itself on this click, and what comes next is queued until it is gone
    if (choice == 0) {  // Worldwide
        Mgr::sInstance.StartWorldwide();
        s_step = UISTEP_WW_PREP;
        s_prepFrames = 0;
        ShowActionLess(s_worldwidePrep);
    } else {  // Friend Room: the role's question, once this popup is gone (s_deferredAsk)
        s_step = UISTEP_ASK_ROLE;
        s_deferredAsk = 1;
    }
}

bool IsRoleChoiceUnderKind() {
    return worldwideOffered && s_step == UISTEP_ASK_ROLE;
}

// B on the role's question when the worldwide one came before it: back to that one (the connect screen's hook calls this, having seen B
// pressed anew on the settled popup)
void RoleChoiceBack() {
    Section* section = CurSection();
    if (section == nullptr || !IsRoleChoiceUnderKind()) return;
    Pages::YesNoPopUp* box = section->Get<Pages::YesNoPopUp>();
    if (box == nullptr || box->currentState != STATE_ACTIVE || section->GetTopLayerPage() != box || s_pendingLayer != PAGE_NONE || s_deferredAsk != 0) return;
    box->EndStateAnimated(1, 0.0f);
    s_step = UISTEP_ASK_KIND;
    s_deferredAsk = 2;  // asked once the role's popup is gone
}

void Controller::OnRoleClick(u32 choice, PushButton& button) {
    Mgr& mgr = Mgr::sInstance;
    // The YesNo popup ends itself on this click; both branches queue their page so it is
    // pushed only after that popup has actually been popped.
    if (choice == 0) {  // Host
        mgr.StartHost();
        s_step = UISTEP_HOST_PREP;
        s_prepFrames = 0;
        ShowActionLess(UI::BMG_DJ_HOST_PREP); // Updated
    } else {  // Join
        mgr.StartJoin();
        s_step = UISTEP_GUEST_ENTER_CODE;
        RequestLayer(PAGE_REGISTER_FRIEND, CurWFC());
    }
}

// Numpad OK: decode the 12-digit room code (a mistyped code is caught immediately).
void Controller::OnCodeOk(PushButton& button, u32 hudSlotId) {
    if (s_numpad == nullptr) return;
    const u64 sum = s_numpad->numericBox.ComputeSum();
    u32 ip = 0;
    u32 variant = 0;
    const CodeError err = DecodeJoinCode(sum, ip, variant);
    
    if (err != CODE_OK) {
        ShowMessage(UI::BMG_DJ_INVALID_CODE);
        s_step = UISTEP_MESSAGE; // Route to the terminal message state
        
        // Close the numpad safely
        s_numpad->EndStateAnimated(1, 0.0f);
        s_numpad = nullptr;
        s_numpadHandlerSwapped = false;
        return;
    }
    
    SearchRoom(sum, ip, variant);

    // Close the numpad
    s_numpad->EndStateAnimated(1, 0.0f);
    s_numpad = nullptr;
    s_numpadHandlerSwapped = false;
    
    // Use the standard BMG lookup just like the rest of the flow
    ShowActionLess(UI::BMG_DJ_LOOKING);
}

// Once the numpad is up, redirect its OK button to our handler (a plain subject+ptmf swap,
// the mechanism every page uses) so we never patch a game function entry.
static void EnsureNumpadHandler() {
    if (s_step != UISTEP_GUEST_ENTER_CODE || s_numpadHandlerSwapped) return;
    Section* section = CurSection();
    if (section == nullptr) return;
    Pages::RegisterFriend* numpad = section->Get<Pages::RegisterFriend>();
    if (numpad == nullptr || numpad->currentState != STATE_ACTIVE) return;
    s_numpad = numpad;
    numpad->okButton.SetOnClickHandler(Controller::Get().onCodeOkHandler, 0);
    s_numpadHandlerSwapped = true;
}

bool IsProtectedStep() {
    // True if we are on the Host/Join selection OR typing the 12-digit code (or on the worldwide / friend room question)
    return s_step == UISTEP_ASK_ROLE || s_step == UISTEP_GUEST_ENTER_CODE || s_step == UISTEP_ASK_KIND || s_step == UISTEP_ASK_BACK || s_step == UISTEP_FIND_LIST;
}

void TrackRoleBack(bool backHeld) {
    if (s_step != UISTEP_ASK_ROLE && s_step != UISTEP_ASK_KIND && s_step != UISTEP_ASK_BACK) {
        s_roleBackReleased = false;
        s_backTrackedStep = UISTEP_NONE;
        return;
    }
    if (s_step != s_backTrackedStep) {  // another question than last frame: B must be let go on this one first
        s_backTrackedStep = s_step;
        s_roleBackReleased = false;
    }
    if (!backHeld) s_roleBackReleased = true;
}

// Not in the pack this comes from: there, B did nothing on the role popup, which was fine with the room's leave going to the game's
// Retro WFC menus (B from there goes to the main menu). Now that leaving a room comes back to this popup, B on it is the way out of
// Direct Join: the connect screen's own disconnect, as B on the notices. Only on the popup itself, settled and on top
bool CanLeaveFromRoleChoice() {
    // with worldwide rooms offered: the first question is the way out, and on the role's B goes back to it (IsRoleChoiceUnderKind:
    // this still says whether B may act there, the connect screen's hook then calls RoleChoiceBack)
    if ((s_step != UISTEP_ASK_ROLE && s_step != UISTEP_ASK_KIND && s_step != UISTEP_ASK_BACK) || !s_roleBackReleased || s_pendingLayer != PAGE_NONE || s_deferredAsk != 0) return false;
    Section* section = CurSection();
    if (section == nullptr) return false;
    Pages::YesNoPopUp* box = section->Get<Pages::YesNoPopUp>();
    return box != nullptr && box->currentState == STATE_ACTIVE && section->GetTopLayerPage() == box;
}

bool IsUIActive() {
    // True if any DirectJoin UI step is running, or if a connection is active
    return s_step != UISTEP_NONE || s_pendingEntry || Mgr::IsActive();
}

// Not in the pack this comes from. The game's waiting boxes (Pages::AutoEnding: the connect screen's own "Connecting to Retro WFC...",
// page 0x50; "Setting up your room...") stay open under Direct Join's notices, questions and number pad (2026-12-11):
//  - their spinner (message_window BusySymbol at (250, -150)) sat where a message box shows its A button (OKKey at (240, -155));
//  - the number pad is see-through between its keys, and the connect screen's text showed behind it.
// While Direct Join's screens are up, a waiting box only shows when it is the top layer, and the connect screen's text not at all once
// those screens have started (it isn't connecting to Retro WFC; this way it can't flash between two screens either). Everything hidden
// here is shown again once Direct Join's screens are gone, and before the room (which may use the same boxes) takes over
static const PageId waitingPageIds[3] = { PAGE_AUTO_ENDING, PAGE_AUTO_ENDING2, PAGE_LARGE_INFO_BOX_WITH_SPINNER };  // all Pages::AutoEnding
static bool s_waitBoxHidden = false;

// The list page has a title of its own, over the one of the connect screen's box
static bool IsListUp() {
    const Page* list = UI::ExpSection::GetSection()->GetPulPage<UI::RoomList>();
    return list != nullptr && list->currentState >= STATE_ACTIVATING && list->currentState <= STATE_EXITING;
}

static void SetWaitBoxes(Section* section, bool hideCovered, bool hideConnectText) {
    const Page* top = section->GetTopLayerPage();
    const bool hideTitle = hideCovered && IsListUp();
    bool anyHidden = hideTitle;
    for (u32 i = 0; i < 3; ++i) {
        const PageId id = waitingPageIds[i];
        Pages::AutoEnding* waiting = static_cast<Pages::AutoEnding*>(section->pages[id]);
        if (waiting == nullptr) continue;
        const bool isOpen = waiting->currentState == STATE_ACTIVE;  // a box out of the layer stack keeps its controls as the game left them
        const bool covered = hideCovered && isOpen && static_cast<const Page*>(waiting) != top;
        const bool hideText = covered || (hideConnectText && isOpen && id == PAGE_AUTO_ENDING2);
        waiting->titleText.isHidden = hideTitle;
        waiting->busySymbol.isHidden = covered;
        if (waiting->messageWindow != nullptr) waiting->messageWindow->isHidden = hideText;
        if (covered || hideText) anyHidden = true;
    }
    s_waitBoxHidden = anyHidden;
}

static void UpdateWaitBoxes(Section* section) {
    if (IsUIActive()) SetWaitBoxes(section, true, s_step != UISTEP_NONE);
    else if (s_waitBoxHidden) SetWaitBoxes(section, false, false);
}

// The connect screen's title stays behind all of Direct Join's boxes: "Retro WFC (1P)" or "(2P)", which isn't what it connects to
static void SetConnectTitle(Pages::AutoEnding& waiting, u32 bmgId, const Text::Info* info) {
    if (bmgId != 0 && Network::IsDirectJoinPicked()) bmgId = UI::BMG_ONLINE_MODE_DIRECTJOIN;
    waiting.titleText.SetMessage(bmgId, info);
}
kmCall(0x80647c94, SetConnectTitle);  // Pages::WFCConnect::SetText

// Drive WFCConnect into the game's own friend room: set the network state the friend-room
// pages expect, arm the role fields on FriendRoomWaiting, then hand the page swap to the
// section itself.
static void EnterFriendRoom() {
    Section* section = CurSection();
    if (section == nullptr) return;
    RKNet::Controller* controller = RKNet::Controller::sInstance;
    Pages::WFCConnect* wfc = section->Get<Pages::WFCConnect>();
    Pages::FriendRoomWaiting* waiting = section->Get<Pages::FriendRoomWaiting>();
    
    // --- SPOT 1: The Null Pointer Check ---
    if (controller == nullptr || wfc == nullptr || waiting == nullptr) {
        OS::Report("DJ: cannot enter friend room (controller=%d wfc=%d waiting=%d)\n", controller != nullptr,
                   wfc != nullptr, waiting != nullptr);
                   
        // Close the ActionLess box if it's open, then show the error box
        if (s_actionLessBox != nullptr) s_actionLessBox->EndStateAnimated(0, 0.0f);
        ShowMessage(UI::BMG_DJ_COULDNT_OPEN); // Replaces RefreshStatusBox
        
        s_step = UISTEP_MESSAGE;
        return;
    }

    const u32 startLayers = section->layerCount;
    for (u32 guard = 0; guard < 10; ++guard) {
        if (section->GetTopLayerPage() == static_cast<Page*>(wfc)) break;
        if (section->layerCount == 0) break;
        section->RemovePageLayers(section->layerCount - 1);
    }
    
    // --- SPOT 2: The Layer Stack Check ---
    if (section->GetTopLayerPage() != static_cast<Page*>(wfc)) {
        Page* top = section->GetTopLayerPage();
        OS::Report("DJ: connect page never reached the top (layers %d -> %d, top id=0x%x)\n", startLayers,
                   section->layerCount, top != nullptr ? top->pageId : -1);
                   
        // Close the ActionLess box if it's open, then show the error box
        if (s_actionLessBox != nullptr) s_actionLessBox->EndStateAnimated(0, 0.0f);
        ShowMessage(UI::BMG_DJ_COULDNT_OPEN); // Replaces RefreshStatusBox
        
        s_step = UISTEP_MESSAGE;
        return;
    }
    
    s_statusBox = nullptr;
    s_sawStatusActive = false;
    s_pendingLayer = PAGE_NONE;
    s_pendingLayerFrom = nullptr;
    SetWaitBoxes(section, false, false);  // the room may show these boxes

    controller->connectionState = RKNet::CONNECTIONSTATE_IDLE;
    waiting->roleState = Mgr::IsHost() ? 0 : 1;
    waiting->friendIdx = 0;

    FindRoom::OnRoomEntered(!Mgr::IsHost() && s_isFinding && FindRoom::IsWatching());
    Mgr::sInstance.enteredRoom = true;
    s_enterTarget = PAGE_FRIEND_ROOM_WAITING;
    s_shouldEnterRoom = true;
    s_step = UISTEP_ENTERING;
    s_enterWatchdog = 0;
    wfc->status = Pages::WFCConnect::STATUS_SUCCESS;
    wfc->EndStateAnimated(0, 0.0f);
    OS::Report("DJ: entering friend room as %s (layers %d -> %d, connState=%d wfcState=%d)\n",
               Mgr::IsHost() ? "host" : "guest", startLayers, section->layerCount, controller->connectionState,
               wfc->currentState);
}

// Not in the pack this comes from. Worldwide: the connect screen ends into the game's own page for the mode (Pages::WFCModeSelect, which
// this pack extends: VS, Battle and Online TT, Settings/UI/ExpWFCMainPage.cpp), set up as the game's online main menu sets it up on the
// way there (the kind of room). The pack's public rooms are the game's "regional" ones with the pack's own region (Network/Region.cpp).
// The mode page's click picks the mode and the region as on Retro WFC and goes on to the game's search (Pages::GlobeSearch), which starts
// the search itself (RKNet::Controller::StartSearchRegion or ...BTRegional): DirectWorldwide.cpp answers it, in the pool of that mode.
// B on the search comes back to the mode page; B there goes to the game's online main menu, which brings back Direct Join's first question
static void EnterWorldwide() {
    Section* section = CurSection();
    if (section == nullptr) return;
    RKNet::Controller* controller = RKNet::Controller::sInstance;
    Pages::WFCConnect* wfc = section->Get<Pages::WFCConnect>();
    Pages::GlobeSearch* search = section->Get<Pages::GlobeSearch>();
    bool ok = controller != nullptr && wfc != nullptr && search != nullptr && System::sInstance != nullptr;
    if (ok) {
        for (u32 guard = 0; guard < 10; ++guard) {
            if (section->GetTopLayerPage() == static_cast<Page*>(wfc) || section->layerCount == 0) break;
            section->RemovePageLayers(section->layerCount - 1);
        }
        ok = section->GetTopLayerPage() == static_cast<Page*>(wfc);
    }
    if (!ok) {
        OS::Report("DJ: cannot start the worldwide search (controller=%d wfc=%d search=%d)\n", controller != nullptr, wfc != nullptr,
                   search != nullptr);
        if (s_actionLessBox != nullptr) s_actionLessBox->EndStateAnimated(0, 0.0f);
        ShowMessage(UI::BMG_DJ_COULDNT_OPEN);
        s_messageToFirst = true;
        s_step = UISTEP_MESSAGE;
        return;
    }
    s_statusBox = nullptr;
    s_sawStatusActive = false;
    s_pendingLayer = PAGE_NONE;
    s_pendingLayerFrom = nullptr;
    SetWaitBoxes(section, false, false);

    search->searchType = 1;  // "regional": the pack's own public rooms (and what shows the mode page's Online TT button)
    controller->connectionState = RKNet::CONNECTIONSTATE_IDLE;

    Mgr::sInstance.enteredRoom = true;
    s_enterTarget = PAGE_WFC_MODE_SELECT;
    s_shouldEnterRoom = true;
    s_step = UISTEP_ENTERING;
    s_enterWatchdog = 0;
    wfc->status = Pages::WFCConnect::STATUS_SUCCESS;
    wfc->EndStateAnimated(0, 0.0f);
    OS::Report("DJ: worldwide: to the mode page (connState=%d)\n", controller->connectionState);
}

static void PollUI() {
    Section* section = CurSection();
    if (section == nullptr) return;
    Pages::WFCConnect* wfc = section->Get<Pages::WFCConnect>();
    if (StatusBoxActive()) s_sawStatusActive = true;
    UpdateWaitBoxes(section);

    if (s_deferredAsk != 0) {  // the next question, once the popup of the one before it has left the layer stack
        const Page* box = section->Get<Pages::YesNoPopUp>();
        bool inStack = false;
        for (u32 i = 0; i < section->layerCount && i < maxLayers; ++i) {
            if (LayerAt(section, i) == box) inStack = true;
        }
        if (!inStack) {
            const u32 ask = s_deferredAsk;
            s_deferredAsk = 0;
            if (ask == 1) AskRole();
            else AskKind();
        }
    }

    if (s_pendingLayer != PAGE_NONE) {
        ++s_pendingLayerFrames;
        const bool forced = s_pendingLayerFrames > 2 * 60;
        if (forced || LayersSettled(section)) {
            if (forced && s_pendingLayerFrames == 2 * 60 + 1) {
                OS::Report("DJ: layer 0x%x still queued after %d frames, forcing; stack:\n", s_pendingLayer,
                           s_pendingLayerFrames);
                for (u32 i = 0; i < section->layerCount && i < maxLayers; ++i) {
                    const Page* page = LayerAt(section, i);
                    OS::Report("DJ:   [%d] id=0x%x state=%d\n", i, page != nullptr ? page->pageId : -1,
                               page != nullptr ? page->currentState : -1);
                }
            }
            if (CanPushLayer(section, s_pendingLayer)) {
                IssuePendingLayer(section);
            } else if (s_pendingLayerFrames % 120 == 1) {
                OS::Report("DJ: layer 0x%x held (layers %d, or already in the stack)\n", s_pendingLayer,
                           section->layerCount);
            }
        }
    }

    if (s_pendingEntry) {
        if (wfc != nullptr && wfc->currentState == STATE_ACTIVE) {
            s_pendingEntry = false;
            if (s_roleChoiceReturn) {  // back from a room: the notices were seen when going online
                s_roleChoiceReturn = false;
                AskFirst();
            } else {
                s_step = UISTEP_DISCLAIMER_1;
                ShowMessage(UI::BMG_DJ_DISCLAIMER_1);
            }
        }
        return;
    }

    Mgr& mgr = Mgr::sInstance;

    switch (s_step) {
        // When Box 1 is dismissed, automatically open Box 2
        case UISTEP_DISCLAIMER_1: {
            if (StatusBoxDismissed()) {
                s_step = UISTEP_DISCLAIMER_2;
                ShowMessage(UI::BMG_DJ_DISCLAIMER_2);
            }
            break;
        }
        // When Box 2 is dismissed, move to the Host/Join role selection
        case UISTEP_DISCLAIMER_2: {
            if (StatusBoxDismissed()) Begin();
            break;
        }
        case UISTEP_WW_PREP: {
            ++s_prepFrames;
            if (mgr.stage == STAGE_WW_READY) {
                if (s_actionLessBox != nullptr) s_actionLessBox->EndStateAnimated(0, 0.0f);
                EnterWorldwide();
            } else if (mgr.stage == STAGE_FAILED || s_prepFrames > 40 * 60) {
                if (s_actionLessBox != nullptr) s_actionLessBox->EndStateAnimated(0, 0.0f);
                if (mgr.stage == STAGE_FAILED && mgr.failReason == FAIL_SERVER_NOT_FOUND) ShowMessage(s_worldwideNotFound);
                else if (mgr.stage == STAGE_FAILED && mgr.failReason != FAIL_NO_SERVER) ShowMessage(UI::BMG_DJ_HOST_FAILED);
                else ShowMessage(s_worldwideNoServer);
                s_messageToFirst = true;
                s_step = UISTEP_MESSAGE;
            }
            break;
        }
        case UISTEP_FIND_PREP: {
            ++s_prepFrames;
            if (mgr.stage == STAGE_FAILED) ShowFindError(s_findNoServer, false);
            else if (mgr.stage == STAGE_HELLO && mgr.discoveryDone && mgr.traversalIp != 0) {
                CloseWaitingBox();
                OpenList(UI::RoomList::PURPOSE_FRIENDS);
                s_step = UISTEP_FIND_LIST;
            } else if (s_prepFrames > 20 * 60 || (mgr.stage == STAGE_HELLO && mgr.discoveryDone)) ShowFindError(s_worldwideNotFound, false);
            break;
        }
        case UISTEP_FIND_ASK: {
            const u32 answer = FindRoom::GetAnswer();
            if (answer == s_shownAnswer) break;
            s_shownAnswer = answer;
            switch (answer) {
                case FindRoom::ANSWER_WAIT:
                    swprintf(s_text, 256, L"%ls has been asked.\n\nWaiting for the answer...", GetHostText());
                    break;
                case FindRoom::ANSWER_COME:
                    swprintf(s_text, 256, FindRoom::IsWatching() ? L"%ls's room is racing.\n\nYou watch first..." : L"%ls lets you in!\n\nJoining the room...", GetHostText());
                    mgr.SetJoinRoom(FindRoom::GetRoomNumber());
                    FindRoom::Cancel();
                    StartSearch();
                    s_isFinding = true;
                    break;
                case FindRoom::ANSWER_DENIED:
                    swprintf(s_text2, 256, L"%ls didn't let you in.\n\nYou can ask this room again\nin 10 minutes.", GetHostText());
                    ShowFindError(s_text2, true);
                    return;
                case FindRoom::ANSWER_SILENT:
                    swprintf(s_text2, 256, L"%ls didn't answer.\n\nYou can ask this room again\nin 10 minutes.", GetHostText());
                    ShowFindError(s_text2, true);
                    return;
                case FindRoom::ANSWER_FULL:
                    ShowFindError(s_findFull, true);
                    return;
                case FindRoom::ANSWER_LATER:
                    ShowFindError(s_findLater, true);
                    return;
                case FindRoom::ANSWER_NO_SERVER:
                    ShowFindError(s_findNoServer, true);
                    return;
                default:
                    ShowFindError(s_findGone, true);
                    return;
            }
            if (s_actionLessBox != nullptr) {
                Text::Info info;
                info.strings[0] = s_text;
                s_actionLessBox->SetMessageWindowText(UI::BMG_TEXT, &info);
            }
            break;
        }
        case UISTEP_HOST_PREP: {
            if (mgr.stage == STAGE_HOST_READY) {
                if (s_actionLessBox != nullptr) {
                    s_actionLessBox->EndStateAnimated(0, 0.0f);
                }
                wchar_t code[16];
                FormatJoinCode(mgr.joinCode, code, 16);
                
                // Format the initial waiting text
                swprintf(s_text, 256, L"Share this room code:\n%ls\n\nFinishing up room setup...", code);
                // the ready text is made when it shows (UISTEP_HOST_CODE), with the room server's answer by then

                ShowActionLess(s_text); // Show waiting text with no 'A' button
                s_step = UISTEP_HOST_CODE;
                s_prepFrames = 0; // Begin the 3-second delay timer
            } else if (mgr.stage == STAGE_FAILED) {
                if (s_actionLessBox != nullptr) {
                    s_actionLessBox->EndStateAnimated(0, 0.0f);
                }
                ShowMessage(UI::BMG_DJ_HOST_FAILED);
                s_step = UISTEP_MESSAGE;
            }
            break;
        }
        case UISTEP_HOST_CODE: {
            ++s_prepFrames;
            
            // At 3 seconds (180 frames), switch to the standard MessageBox
            if (s_prepFrames == 180) {
                if (s_actionLessBox != nullptr) {
                    s_actionLessBox->EndStateAnimated(0, 0.0f);
                }
                wchar_t code[16];
                FormatJoinCode(mgr.joinCode, code, 16);
                const wchar_t* server = GetRoomServerString();
                if (server != nullptr) {
                    swprintf(s_text2, 256, L"Share this room code:\n%ls\n\nRoom setup complete.\nNAT Type: %ls\nRoom server: %ls\n\nPress A to open your friend room.",
                             code, GetNatString(), server);
                } else {
                    swprintf(s_text2, 256, L"Share this room code:\n%ls\n\nRoom setup complete.\n\nNAT Type: %ls\n\nPress A to open your friend room.",
                             code, GetNatString());
                }
                ShowMessage(s_text2); // Use the second buffer with the 'A' button text
            } else if (s_prepFrames > 180) {
                // Wait for the user to dismiss the newly opened MessageBox
                if (StatusBoxDismissed()) EnterFriendRoom();
            }
            break;
        }
        case UISTEP_GUEST_ENTER_CODE: {
            // If the numpad is no longer active, the user pressed 'B' to back out
            if (s_numpad != nullptr && s_numpad->currentState != STATE_ACTIVE) {
                s_numpad = nullptr;
                s_numpadHandlerSwapped = false;
                
                // Return to the Host/Join prompt instead of softlocking on a blank screen
                s_step = UISTEP_ASK_ROLE;
                AskRole();
            }
            break;
        }
        case UISTEP_GUEST_SEARCH: {
            ++s_prepFrames;
            // Not in the pack this comes from: late join (LateJoin.hpp). A room whose races have started is waited for (a race to get
            // into, or the races' end) for as long as Mgr::Update allows, not this screen's own minute
            const u16 hostFlags = mgr.hostSeen ? mgr.hostFlags : 0;
            const bool isHostRacing = (hostFlags & CONTROL_FLAG_IN_GP) != 0;

            if (mgr.stage == STAGE_GUEST_READY && mgr.GuestEndpointSettled()) {
                if (s_actionLessBox != nullptr) {
                    s_actionLessBox->EndStateAnimated(0, 0.0f);
                }
                EnterFriendRoom();
            } else if (mgr.stage == STAGE_FAILED || (s_prepFrames > 3600 && !isHostRacing)) {
                if (s_actionLessBox != nullptr) {
                    s_actionLessBox->EndStateAnimated(0, 0.0f);
                }
                
                s_messageToFirst = s_isGoingBack;
                s_messageToFind = s_isFinding;
                s_isFindMessage = s_isFinding;
                if (s_isFinding) FindRoom::TakeBack();
                if (s_isFinding && (mgr.stage != STAGE_FAILED || mgr.failReason == FAIL_ROOM_GONE || mgr.failReason == FAIL_HOST_UNREACHABLE)) {
                    ShowMessage(mgr.stage == STAGE_FAILED && mgr.failReason == FAIL_ROOM_GONE ? s_findGone : s_backUnreachable);
                } else if (mgr.stage == STAGE_FAILED && mgr.failReason == FAIL_ROOM_GONE) {
                    LastRoom::Forget();
                    ShowMessage(s_backGone);
                } else if (s_isGoingBack && (mgr.stage != STAGE_FAILED || mgr.failReason == FAIL_HOST_UNREACHABLE)) {
                    ShowMessage(s_backUnreachable);
                } else if (mgr.stage != STAGE_FAILED) {
                    ShowMessage(UI::BMG_DJ_HOST_UNREACHABLE); // Or a specific timeout BMG if you add one
                } else if (mgr.failReason == FAIL_OTHER_TRACKS) {
                    ShowMessage(UI::BMG_DJ_OTHER_TRACKS);
                } else if (mgr.failReason == FAIL_HOST_ROOM_CLOSED) {
                    ShowMessage(UI::BMG_DJ_HOST_CLOSED);
                } else {
                    ShowMessage(UI::BMG_DJ_HOST_UNREACHABLE);
                }
                s_isGoingBack = false;
                s_isFinding = false;
                s_step = UISTEP_MESSAGE;
            } else if (mgr.hostSeen) {
                u32 bmgId = UI::BMG_DJ_WAITING_HOST;  // the host hasn't opened its room yet
                if ((hostFlags & CONTROL_FLAG_NO_LATE_JOIN) != 0) bmgId = UI::BMG_DJ_ROOM_BUSY;
                else if (isHostRacing) bmgId = UI::BMG_DJ_ROOM_RACING;
                // (another text only once the host has said so for a second and a half: a room on its way back to its lobby says
                // "racing" for a moment, between its last race and its lobby's opening)
                if (bmgId == s_hostWaitBmg) s_hostWaitFrames = 0;
                else if (s_hostWaitBmg == 0 || ++s_hostWaitFrames >= 90) {
                    s_hostWaitBmg = bmgId;
                    s_hostWaitFrames = 0;
                    if (s_actionLessBox != nullptr) {
                        s_actionLessBox->SetMessageWindowText(bmgId, nullptr);
                    }
                }
            }
            break;
        }
        case UISTEP_ENTERING: {
            if (wfc == nullptr || wfc->currentState != STATE_ACTIVE) {
                s_step = UISTEP_NONE;
                break;
            }

            ++s_enterWatchdog;
            if (s_enterWatchdog == 120) {
                OS::Report("DJ: entry watchdog (wfc=%d layers=%d), retrying page end\n", wfc->currentState,
                           section->layerCount);  // the other pack logs this one to the SD card (its SDLog), which this pack doesn't have
                wfc->EndStateAnimated(0, 0.0f);
            }
            break;
        }
        case UISTEP_MESSAGE: {
            // Wait for the user to press 'A' to dismiss the timeout/error box
            if (StatusBoxDismissed()) {
                
                // 1. Fully kill the hanging background connection tasks and sockets
                Mgr::sInstance.Reset();
                s_isFindMessage = false;
                
                // 2. Safely return to the Host/Join prompt. 
                // The user can try again, or safely press 'B' to fully disconnect from WFC.
                // (a worldwide search's failure: back to the question it was picked on)
                if (s_messageToFind) {
                    s_messageToFind = false;
                    StartFind();
                } else if (s_messageToFirst) {
                    s_messageToFirst = false;
                    AskFirst();
                } else {
                    s_step = UISTEP_ASK_ROLE;
                    AskRole();
                }
            }
            break;
        }
        default:
            break;
    }

    EnsureNumpadHandler();
}

void DirectJoinUIPoll() { PollUI(); }

}  // namespace DirectJoin
}  // namespace Pulsar