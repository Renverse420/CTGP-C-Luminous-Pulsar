#include <MarioKartWii/UI/Page/Other/FriendRoom.hpp>
#include <MarioKartWii/UI/Page/Other/GlobeSearch.hpp>
#include <MarioKartWii/UI/Page/Other/YesNo.hpp>
#include <MarioKartWii/RKSYS/RKSYSMgr.hpp>
#include <Settings/UI/ExpWFCMainPage.hpp>
#include <UI/UI.hpp>
#include <PulsarSystem.hpp>
#include <Network/OnlineMode.hpp>
#include <DirectJoin/DirectJoinUI.hpp>
#include <DirectJoin/LastRoom.hpp>
#include <Network/WorldwideRooms.hpp>
#include <UI/RoomList/RoomList.hpp>

namespace Pulsar {
namespace UI {
//EXPANDED WFC, keeping WW button and just hiding it in case it is ever needed...

kmWrite32(0x8064b984, 0x60000000); //nop the InitControl call in the init func
kmWrite24(0x80899a36, 'PUL'); //8064ba38
kmWrite24(0x80899a5B, 'PUL'); //8064ba90

void ExpWFCMain::OnInit() {
    this->InitControlGroup(6); //5 controls usually + settings button
    WFCMainMenu::OnInit();
    this->AddControl(5, settingsButton, 0);

    this->settingsButton.Load(UI::buttonFolder, "Settings1P", "Settings", 1, 0, false);
    this->settingsButton.buttonId = 5;
    this->settingsButton.SetOnClickHandler(this->onSettingsClick, 0);
    this->settingsButton.SetOnSelectHandler(this->onButtonSelectHandler);

    this->topSettingsPage = SettingsPanel::id;

    // this->manipulatorManager.SetGlobalHandler(START_PRESS, this->onStartPress, false, false);
}

static const u32 noChoice = 0xFFFFFFFF;

//In Direct Join this menu is of no use (its worldwides start from Direct Join's own first question, DirectJoin/DirectWorldwide.cpp): the
//game only comes here with B on the mode page after it, or when a worldwide room has ended, and it goes back to that first question
void ExpWFCMain::OnActivate() {
    WFCMainMenu::OnActivate();
    Network::WorldwideRooms::Pick(nullptr);  // the way to a friend's worldwide room has the same search page
    this->backRoom = 0;
    this->backChoice = noChoice;
    this->isBackAsked = Network::IsDirectJoinPicked(); //it asks on its own screens
    const u32 next = DirectJoin::LastRoom::TakeGoBackNext(); //asked already, in the lobby of the room that went on without this console
    if(this->isBackAsked) DirectJoin::LeaveToFirstQuestion();
    else {
        DirectJoin::LastRoom::GoBack(0);
        this->backRoom = next;
    }
}

//Once the menu is there: "Go back to the room you were in?" (DirectJoin/LastRoom.hpp), the texts Direct Join's screens have
void ExpWFCMain::AfterControlUpdate() {
    WFCMainMenu::AfterControlUpdate();
    if(this->isBackAsked || this->currentState != STATE_ACTIVE || this->updateState || !ExpSection::IsTopLayer(*this)) return;
    this->isBackAsked = true;
    if(this->backRoom != 0) {
        this->GoBackToRoom();
        return;
    }
    this->backRoom = DirectJoin::LastRoom::Get(DirectJoin::LastRoom::MODE_RETRO_WFC);
    const Section* section = SectionMgr::sInstance->curSection;
    Pages::YesNoPopUp* box = section->Get<Pages::YesNoPopUp>();
    if(this->backRoom == 0 || box == nullptr || section->Get<Pages::FriendRoomWaiting>() == nullptr) return;
    static wchar_t question[] = L"Go back to the room\nyou were in?";
    static wchar_t yes[] = L"Yes";
    static wchar_t no[] = L"No";
    box->Reset();
    Text::Info info;
    info.strings[0] = question;
    box->SetMessageBoxMsg(BMG_TEXT, &info);
    info.strings[0] = yes;
    box->PrepareButton(0, BMG_TEXT, &info, 0, this->onBackChoice);
    info.strings[0] = no;
    box->PrepareButton(1, BMG_TEXT, &info, 0, this->onBackChoice);
    box->initialButtonIdx = 0;
    this->AddPageLayer(PAGE_VOTERANDOM_MESSAGE_BOX, 0);
}

void ExpWFCMain::OnBackChoice(u32 choice, PushButton& button) { this->backChoice = choice; }

//Back to the room as from the friend list, but by the room's number (LastRoom::GoBack), so no friend needs to be in it
void ExpWFCMain::GoBackToRoom() {
    Pages::FriendRoomWaiting* waiting = SectionMgr::sInstance->curSection->Get<Pages::FriendRoomWaiting>();
    if(waiting == nullptr) return;
    waiting->roleState = 1;
    waiting->friendIdx = 0;
    DirectJoin::LastRoom::GoBack(this->backRoom);
    this->nextPageId = PAGE_FRIEND_ROOM_WAITING;
    this->EndStateAnimated(0, 0.0f);
}

//the box has closed
void ExpWFCMain::OnResume() {
    WFCMainMenu::OnResume();
    const u32 choice = this->backChoice;
    this->backChoice = noChoice;
    if(choice == 1) DirectJoin::LastRoom::Forget();
    if(choice == 0) this->GoBackToRoom();
}

void ExpWFCMain::OnSettingsButtonClick(PushButton& pushButton, u32 r5) {
    ExpSection::GetSection()->GetPulPage<SettingsPanel>()->prevPageId = PAGE_WFC_MAIN;
    this->nextPageId = static_cast<PageId>(this->topSettingsPage);
    this->EndStateAnimated(0, pushButton.GetAnimationFrameSize());
}

void ExpWFCMain::ExtOnButtonSelect(PushButton& button, u32 hudSlotId) {
    if(button.buttonId == 5) {
        u32 bmgId = BMG_SETTINGS_BOTTOM + 1;
        if(this->topSettingsPage == PAGE_VS_TEAMS_VIEW) bmgId += 1;
        else if(this->topSettingsPage == PAGE_BATTLE_MODE_SELECT) bmgId += 2;
        this->bottomText.SetMessage(bmgId, 0);
    }
    else this->OnButtonSelect(button, hudSlotId);
}

//ExpWFCModeSel
kmWrite32(0x8064c284, 0x38800001); //distance func

void ExpWFCModeSel::OnInit() {
    WFCModeSelect::OnInit();
    // this->manipulatorManager.SetGlobalHandler(START_PRESS, this->onStartPress, false, false);
}

void ExpWFCModeSel::InitButton(ExpWFCModeSel& self) {
    self.InitControlGroup(6);

    self.region = 0x29A;  // Store region in the page class instead
    self.AddControl(5, self.ottButton, 0);
    self.ottButton.Load(UI::buttonFolder, "PULOTTButton", "PULOTTButton", 1, 0, 0);
    self.ottButton.buttonId = ottButtonId;
    self.ottButton.SetOnClickHandler(self.onModeButtonClickHandler, 0);
    self.ottButton.SetOnSelectHandler(self.onButtonSelectHandler);
    
    Text::Info info;
    RKSYS::Mgr* rksysMgr = RKSYS::Mgr::sInstance;
    u32 vr = 0;
    if(rksysMgr->curLicenseId >= 0) {
        RKSYS::LicenseMgr& license = rksysMgr->licenses[rksysMgr->curLicenseId];
        vr = license.vr.points;
    }
    info.intToPass[0] = vr;
    self.ottButton.SetTextBoxMessage("go", BMG_RATING, &info);
}
kmCall(0x8064c294, ExpWFCModeSel::InitButton);

void ExpWFCModeSel::ClearModeContexts() {
    const u32 modeContexts[] = {
        PULSAR_MODE_OTT,
    };
    
    const u32 numContexts = sizeof(modeContexts) / sizeof(modeContexts[0]);
    for(u32 i = 0; i < numContexts; ++i) {
        u32 context = modeContexts[i];
        System::sInstance->context &= ~(1 << context);
    }
}

void ExpWFCModeSel::OnModeButtonClick(PushButton& modeButton, u32 hudSlotId) {
    const u32 id = modeButton.buttonId;
    ClearModeContexts();
    
    if (id == ottButtonId) {
        System::sInstance->netMgr.region = 0x29B;
        System::sInstance->context |= (1 << PULSAR_MODE_OTT);
    }
    else {
        System::sInstance->netMgr.region = 0x29A;
    }

    this->lastClickedButton = id;
    WFCModeSelect::OnModeButtonClick(modeButton, hudSlotId);
    const Network::WorldwideRooms::Kind kind = GetRoomKind(id);
    Network::WorldwideRooms::SetMode(kind);
    Network::WorldwideRooms::Pick(nullptr);
    if(this->nextPage == PAGE_GLOBE_SEARCH && RoomList::IsWorthIt(kind)) {
        RoomList::SetPurpose(RoomList::PURPOSE_WORLDWIDE);
        this->nextPage = static_cast<PageId>(RoomList::id);
    }
}

Network::WorldwideRooms::Kind ExpWFCModeSel::GetRoomKind(u32 buttonId) {
    return buttonId == ottButtonId ? Network::WorldwideRooms::KIND_OTT : buttonId == 2 ? Network::WorldwideRooms::KIND_BATTLE : Network::WorldwideRooms::KIND_VS;
}

//"23 players in 4 rooms": in place of what the game says about the mode, as soon as it is known
void ExpWFCModeSel::AfterControlUpdate() {
    WFCModeSelect::AfterControlUpdate();
    Network::WorldwideRooms::Watch();
    const u32 answer = Network::WorldwideRooms::GetAnswer();
    if(this->currentState != STATE_ACTIVE || answer == 0 || answer == this->shownAnswer || this->selectedMode == 0) return;
    this->shownAnswer = answer;
    const Network::WorldwideRooms::Kind kind = GetRoomKind(this->selectedMode);
    const u32 players = Network::WorldwideRooms::GetPlayers(kind), rooms = Network::WorldwideRooms::GetRoomCount(kind);
    wchar_t text[64];
    if(players == 0) swprintf(text, 64, L"Nobody is playing this right now.");
    else if(rooms == 0) swprintf(text, 64, players == 1 ? L"1 player is waiting for others." : L"%d players are waiting for others.", players);
    else swprintf(text, 64, rooms == 1 ? L"%d players in 1 room" : L"%d players in %d rooms", players, rooms);
    Text::Info info;
    info.strings[0] = text;
    this->bottomText.SetMessage(BMG_TEXT, &info);
}

void ExpWFCModeSel::OnActivatePatch() {
    register ExpWFCModeSel* page;
    asm(mr page, r29;);
    register Pages::GlobeSearch* search;
    asm(mr search, r30;);
    const bool isHidden = search->searchType == 1 ? false : true; //make the button visible if continental was clicked
    page->ottButton.isHidden = isHidden;
    page->ottButton.manipulator.inaccessible = isHidden;

    page->nextPage = PAGE_NONE;
    PushButton* button = &page->vsButton;

    u32 bmgId = UI::BMG_RACE_WITH11P;

    if(System::sInstance->IsContext(PULSAR_MODE_OTT)) {
        page->lastClickedButton = ottButtonId;
        button = &page->ottButton;
        bmgId = UI::BMG_OTT_WW_BOTTOM;
    }
    else if(page->lastClickedButton == 2) {
        button = &page->battleButton;
        bmgId = UI::BMG_BATTLE_WITH6P;
    }

    page->bottomText.SetMessage(bmgId);
    page->shownAnswer = 0;
    page->selectedMode = button->buttonId;
    button->SelectInitial(0);
}
kmCall(0x8064c5f0, ExpWFCModeSel::OnActivatePatch);

void ExpWFCModeSel::OnModeButtonSelect(PushButton& modeButton, u32 hudSlotId) {
    this->selectedMode = modeButton.buttonId; //the Back button has another handler
    this->shownAnswer = 0;
    if(modeButton.buttonId == ottButtonId) {
        this->bottomText.SetMessage(BMG_OTT_WW_BOTTOM);
    } 
    else WFCModeSelect::OnModeButtonSelect(modeButton, hudSlotId);
}
} // namespace UI
} // namespace Pulsar