#include <core/rvl/OS/OS.hpp>
#include <core/System/SystemManager.hpp>
#include <core/nw4r/lyt/Pane.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <PulsarSystem.hpp>
#include <Update/UpdateClient.hpp>
#include <Update/UpdateStorage.hpp>
#include <Update/Restart.hpp>
#include <Update/UpdatePage.hpp>

namespace Pulsar {
namespace Update {

using namespace UI;

bool UpdatePage::isNoStartTold = false;
bool UpdatePage::isCheckWanted = false;
bool UpdatePage::isMyStuffWanted = false;
bool UpdatePage::isMyStuffTold = false;
bool UpdatePage::isMyStuffAnswered = false;

static const float windowScale = 0.88f; //of the game's large window, a little higher than usual: the buttons need the place between it and the bottom bar
static const float windowY = 18.0f;
static const float buttonScale = 0.52f; //of the game's popup button, which takes the whole width
static const float buttonY = -118.0f;
static const float buttonX = 128.0f; //from the middle, when there are two: next to each other, also the chosen one, which is a little larger
static const float pageButtonScale = 0.85f; //the arrows at the window's sides that turn the news' pages: inside a 4:3 screen, also the chosen one, which is larger
static const float pageButtonX = 250.0f;
static const float pageButtonY = 18.0f; //half way up the window: up from a button under it goes to the arrow on its side, left and right go from arrow to arrow
static const u32 restartSeconds = 5;

static void Widen(wchar_t* to, const char* from) {
    do *to++ = static_cast<u8>(*from); while(*from++ != '\0');
}

static void WidenSize(wchar_t* to, u32 bytes) { //"687 KB", "1.4 MB"
    char text[16];
    const u32 kilobytes = (bytes + 1023) / 1024;
    if(kilobytes < 1000) snprintf(text, sizeof(text), "%d KB", kilobytes);
    else snprintf(text, sizeof(text), "%d.%d MB", kilobytes / 1024, kilobytes % 1024 * 10 / 1024);
    Widen(to, text);
}

static bool IsConsole() { return Storage::GetHandoff()->device == DEVICE_RIIVOLUTION; }

static bool HasFailedStart() {
    const Handoff* handoff = Storage::GetHandoff();
    return handoff != nullptr && handoff->state != nullptr && (handoff->status == STATUS_NOSTART || handoff->status == STATUS_DAMAGED);
}

//Not while a button's click or another page is already taking the menu away: then it comes when the main menu is back
void UpdatePage::OnMainMenuUpdate(Page& mainMenu) {
    Storage::SetMainMenuReached();
    Client::CheckOnce();
    const bool hasToTell = Client::GetNews() != nullptr || (HasFailedStart() && !isNoStartTold);
    if(!hasToTell || mainMenu.currentState != STATE_ACTIVE || mainMenu.updateState || mainMenu.curStateDuration < 30 || !ExpSection::IsTopLayer(mainMenu)) return;
    if(ExpSection::GetSection()->GetPulPage<UpdatePage>() != nullptr) mainMenu.AddPageLayer(static_cast<PageId>(UpdatePage::id), 0);
}

bool UpdatePage::CanOpenMyStuffRestart() {
    return !isMyStuffTold && ExpSection::GetSection()->GetPulPage<UpdatePage>() != nullptr;
}

void UpdatePage::OpenMyStuffRestart(Page& page) {
    if(!CanOpenMyStuffRestart()) return;
    isMyStuffTold = true;
    isMyStuffWanted = true;
    page.AddPageLayer(static_cast<PageId>(UpdatePage::id), 0);
}

bool UpdatePage::TakeMyStuffAnswer() {
    const bool wasAnswered = isMyStuffAnswered;
    isMyStuffAnswered = false;
    return wasAnswered;
}

void UpdatePage::OpenCheck(Page& page) {
    if(ExpSection::GetSection()->GetPulPage<UpdatePage>() == nullptr) return;
    isCheckWanted = true;
    page.AddPageLayer(static_cast<PageId>(UpdatePage::id), 0);
}

UpdatePage::UpdatePage() : view(VIEW_NEWS), notePage(0), shownDone(0), viewFrames(0), isClosing(false), isCheck(false), isMyStuff(false), isRestartWanted(false), isLeaving(false) {
    this->onButtonClickHandler.subject = this;
    this->onButtonClickHandler.ptmf = &UpdatePage::OnButtonClick;
    this->onBackPressHandler.subject = this;
    this->onBackPressHandler.ptmf = &UpdatePage::OnBackPress;
}

void UpdatePage::OnInit() {
    EGG::Heap* heap = System::sInstance->heap->BecomeCurrentHeap(); //(gives the current heap: the section's)
    heap->BecomeCurrentHeap();
    if(heap->getHeapKind() == EGG::HEAP_TYPE_EXP) Restart::SetHeap(static_cast<EGG::ExpHeap*>(heap));

    this->manipulatorManager.Init(1, false);
    this->SetManipulatorManager(this->manipulatorManager);
    this->manipulatorManager.SetDistanceFunc(2);
    this->manipulatorManager.SetGlobalHandler(BACK_PRESS, this->onBackPressHandler, false, false);
    this->SetTransitionSound(0, 0);

    this->InitControlGroup(7);
    for(int i = 0; i < 2; ++i) { //twice as dark as behind the game's own windows: the buttons are see-through, and the menu has text where they are
        this->AddControl(i, this->backdrops[i], 0);
        this->backdrops[i].Load("message_window", "BlackBack", "BlackBack");
        this->backdrops[i].drawPriority = -1000.0f; //behind the others: a page's controls are drawn in the order of this
    }
    this->AddControl(2, this->window, 0);
    {
        TextBoxChars chars(250); //the news is longer than the usual 147 characters
        ControlLoader loader(&this->window);
        loader.Load("message_window", "MessageWindow", "MessageWindowPopup", nullptr);
    }
    this->window.drawPriority = -500.0f;
    PositionAndScale& place = this->window.positionAndscale[0];
    place.position.y += windowY;
    place.scale.x = windowScale;
    place.scale.z = windowScale;
    this->window.CalcPositions();
    for(int i = 0; i < 2; ++i) {
        TextBoxChars chars(32);
        this->AddControl(3 + i, this->buttons[i], 0);
        this->buttons[i].Load("message_window", "YesNoButton", "Option0Popup", 1, 0, false); //SetButtons places it
        this->buttons[i].buttonId = i;
        this->buttons[i].SetOnClickHandler(this->onButtonClickHandler, 0);
    }
    for(int i = 0; i < 2; ++i) {
        PushButton& button = this->pageButtons[i];
        this->AddControl(5 + i, button, 0);
        button.Load(UI::buttonFolder, "TeamArrow", "Arrow0", 1, 0, false); //the team select's arrow, all of it in UIAssets.szs: any menu has it
        if(i == 0) { //turned round for the left one (mirrored, it isn't drawn: its back would face the screen)
            nw4r::lyt::Pane* root = button.layout.GetPaneByName("RootPane");
            if(root != nullptr) root->rotate.z = 180.0f;
        }
        button.buttonId = 2 + i;
        button.SetOnClickHandler(this->onButtonClickHandler, 0);
    }
}

void UpdatePage::OnDispose() { Restart::End(); }

void UpdatePage::OnActivate() {
    this->isClosing = false;
    this->isCheck = isCheckWanted;
    isCheckWanted = false;
    this->isMyStuff = isMyStuffWanted;
    isMyStuffWanted = false;
    this->manipulatorManager.Activate(1, 1, false);
    if(this->isMyStuff) this->ShowReady();
    else if(HasFailedStart() && !isNoStartTold) this->Show(VIEW_NOSTART);
    else if(this->isCheck) this->StartCheck();
    else this->Show(VIEW_NEWS);
}

void UpdatePage::StartCheck() { this->Show(Client::StartCheck() ? VIEW_CHECKING : VIEW_NOCHECK); }

void UpdatePage::BeforeEntranceAnimations() { this->PlaySound(static_cast<SoundIDs>(30), -1); } //the game's message windows' sound

void UpdatePage::SetText(u32 bmgId, const Text::Info& info) { this->window.SetMessage(bmgId, &info); }

void UpdatePage::SetButtons(u32 firstBmg, u32 secondBmg, const Text::Info* info) {
    const bool areTwo = secondBmg != 0;
    const float spread = SystemManager::sInstance->isWideScreen == 1 ? 832.0f / 608.0f : 1.0f; //16:9 spreads the places, the buttons keep their size
    for(int i = 0; i < 2; ++i) {
        PushButton& button = this->buttons[i];
        const bool isShown = i == 0 ? firstBmg != 0 : areTwo;
        button.isHidden = !isShown;
        button.manipulator.inaccessible = !isShown;
        button.SetPlayerBitfield(isShown ? 1 : 0); //the pointer only skips a button no player may use
        if(!isShown) continue;
        button.SetMessage(i == 0 ? firstBmg : secondBmg, info);
        PositionAndScale& place = button.positionAndscale[0];
        place.position.x = !areTwo ? 0.0f : (i == 0 ? -buttonX : buttonX) / spread;
        place.position.y = buttonY;
        place.scale.x = buttonScale;
        place.scale.z = buttonScale;
        button.CalcPositions();
    }
    if(firstBmg == 0) return;
    if(this->currentState == STATE_ACTIVE) this->buttons[0].Select(0);
    else this->buttons[0].SelectInitial(0);
}

static Client::News shown; //what the window was opened with: GetNews only has it until it is marked as shown
static Client::Note shownOlder[Client::maxOlder]; //and what changed in the betas before it that the player missed
static u32 shownOlderCount = 0;

//The page buttons' places: at the window's sides, half way up
void UpdatePage::SetPageButtons(bool isShown) {
    const float spread = SystemManager::sInstance->isWideScreen == 1 ? 832.0f / 608.0f : 1.0f;
    for(int i = 0; i < 2; ++i) {
        PushButton& button = this->pageButtons[i];
        button.isHidden = !isShown;
        button.manipulator.inaccessible = !isShown;
        button.SetPlayerBitfield(isShown ? 1 : 0);
        if(!isShown) continue;
        PositionAndScale& place = button.positionAndscale[0];
        place.position.x = (i == 0 ? -pageButtonX : pageButtonX) / spread;
        place.position.y = pageButtonY;
        place.scale.x = pageButtonScale;
        place.scale.z = pageButtonScale;
        button.CalcPositions();
    }
}

void UpdatePage::ShowNotes() {
    wchar_t name[Client::nameMax + 1], ownName[Client::nameMax + 1], text[Client::textMax + 1], size[16], pageName[Client::nameMax + 1];
    Text::Info info;
    info.strings[0] = name;
    info.strings[1] = ownName;
    info.strings[2] = text;
    info.strings[3] = size;
    info.strings[4] = pageName;
    Widen(name, shown.name);
    Client::GetOwnName(ownName);
    WidenSize(size, shown.downloadSize);
    if(shownOlderCount == 0) {
        Widen(text, shown.text);
        this->SetText(BMG_UPDATE_NEWS, info);
        return;
    }
    const u32 page = this->notePage <= shownOlderCount ? this->notePage : 0;
    Widen(pageName, page == 0 ? shown.name : shownOlder[page - 1].name);
    Widen(text, page == 0 ? shown.text : shownOlder[page - 1].text);
    info.intToPass[0] = page + 1;
    info.intToPass[1] = shownOlderCount + 1;
    this->SetText(BMG_UPDATE_NEWS_PAGE, info);
}

//The right button goes back in time, the left one forward, round and round
void UpdatePage::TurnPage(bool isOlder) {
    if(this->view != VIEW_NEWS || shownOlderCount == 0 || this->isClosing) return;
    const u32 pages = shownOlderCount + 1;
    this->notePage = (this->notePage + (isOlder ? 1 : pages - 1)) % pages;
    this->ShowNotes();
}

void UpdatePage::Show(View view) {
    this->view = view;
    this->viewFrames = 0;
    wchar_t name[Client::nameMax + 1], ownName[Client::nameMax + 1], text[Client::textMax + 1], size[16];
    Text::Info info;
    info.strings[0] = name;
    info.strings[1] = ownName;
    info.strings[2] = text;
    info.strings[3] = size;
    const Client::News* news = Client::GetNews();
    if((view == VIEW_NEWS || view == VIEW_DONE || view == VIEW_RESTART) && news != nullptr && !this->isMyStuff) {
        shown = *news;
        shownOlderCount = Client::GetOlderCount();
        for(u32 i = 0; i < shownOlderCount; ++i) shownOlder[i] = Client::GetOlder(i);
        this->notePage = 0;
        Client::SetNewsShown();
    }
    this->SetPageButtons(view == VIEW_NEWS && shownOlderCount != 0);
    Widen(name, shown.name);
    Client::GetOwnName(ownName);
    Widen(text, shown.text);
    WidenSize(size, shown.downloadSize);

    switch(view) {
        case VIEW_NOSTART: {
            isNoStartTold = true;
            char failed[Client::nameMax + 1];
            strncpy(failed, Storage::GetHandoff()->state->name, Client::nameMax);
            failed[Client::nameMax] = '\0';
            Widen(name, failed);
            Storage::LogStart(Client::GetOwnNumber()); //before it is gone
            Storage::Forget(); //said once
            this->SetText(BMG_UPDATE_NOSTART, info);
            this->SetButtons(BMG_UPDATE_OK, 0, &info);
            break;
        }
        case VIEW_NEWS:
            this->ShowNotes();
            if(shown.downloadSize != 0) this->SetButtons(BMG_UPDATE_DOWNLOAD, BMG_UPDATE_NOTNOW, &info);
            else this->SetButtons(BMG_UPDATE_OK, 0, &info);
            break;
        case VIEW_PROGRESS:
            this->shownDone = 0xFFFFFFFF;
            this->ShowProgress();
            this->SetButtons(BMG_UPDATE_CANCEL, 0, &info);
            break;
        case VIEW_DONE:
            this->SetText(this->isMyStuff ? BMG_UPDATE_MYSTUFF_NOTE : BMG_UPDATE_DONE, info);
            this->SetButtons(BMG_UPDATE_OK, 0, &info);
            break;
        case VIEW_NOANSWER:
        case VIEW_NOSPACE:
            this->SetText(view == VIEW_NOSPACE ? BMG_UPDATE_NOSPACE : BMG_UPDATE_NOANSWER, info);
            this->SetButtons(BMG_UPDATE_TRYAGAIN, BMG_UPDATE_CLOSE, &info);
            break;
        case VIEW_CHECKING:
            this->SetText(BMG_UPDATE_CHECKING, info);
            this->SetButtons(BMG_UPDATE_CANCEL, 0, &info);
            break;
        case VIEW_NEWEST:
            this->SetText(BMG_UPDATE_NEWEST, info);
            this->SetButtons(BMG_UPDATE_OK, 0, &info);
            break;
        case VIEW_NOCHECK:
            this->SetText(BMG_UPDATE_NOCHECK, info);
            this->SetButtons(BMG_UPDATE_TRYAGAIN, BMG_UPDATE_CLOSE, &info);
            break;
        case VIEW_RESTART:
            info.intToPass[0] = restartSeconds;
            if(this->isMyStuff) { //no countdown: the player chooses (2026-12-18)
                this->SetText(BMG_UPDATE_MYSTUFF_NOTE, info);
                this->SetButtons(BMG_UPDATE_RESTARTNOW, BMG_UPDATE_RESTARTLATER, &info);
            }
            else {
                this->SetText(BMG_UPDATE_RESTARTIN, info);
                this->SetButtons(BMG_UPDATE_RESTARTNOW, 0, &info);
            }
            break;
        case VIEW_RESTARTING:
            this->SetText(IsConsole() ? BMG_UPDATE_RESTARTING_CONSOLE : BMG_UPDATE_RESTARTING, info);
            this->SetButtons(0, 0, &info);
            break;
    }
}

//The new beta is there, and only has to be started: the game does that itself after a few seconds, usually, also when the window was opened by the check
void UpdatePage::ShowReady() {
    this->isRestartWanted = false;
    this->isLeaving = false;
    Restart::Prepare();
    this->Show(Restart::GetState() == Restart::STATE_FAILED ? VIEW_DONE : VIEW_RESTART);
}

void UpdatePage::UpdateRestart() {
    const Restart::State state = Restart::GetState();
    if(this->isLeaving) { //Restart Later: once the reading is over, the memory goes back and the window away
        if(state == Restart::STATE_READING) return;
        Restart::Release();
        this->Close();
        return;
    }
    if(state != Restart::STATE_READING && state != Restart::STATE_READY) {
        Restart::Release();
        this->Show(VIEW_DONE);
        return;
    }
    const u32 seconds = this->viewFrames / 60;
    if(!this->isMyStuff && seconds >= restartSeconds) this->isRestartWanted = true; //My Stuff's waits for the player
    if(this->isRestartWanted) {
        if(state == Restart::STATE_READY) this->Show(VIEW_RESTARTING);
        return;
    }
    if(this->isMyStuff || this->viewFrames % 60 != 0) return;
    wchar_t name[Client::nameMax + 1];
    Widen(name, shown.name);
    Text::Info info;
    info.strings[0] = name;
    info.intToPass[0] = restartSeconds - seconds;
    this->SetText(BMG_UPDATE_RESTARTIN, info);
}

void UpdatePage::ShowProgress() {
    u32 done, total;
    Client::GetDownload(done, total);
    if(done == this->shownDone) return;
    this->shownDone = done;
    wchar_t doneText[16], totalText[16];
    Text::Info info;
    WidenSize(doneText, done);
    WidenSize(totalText, total);
    info.strings[0] = doneText;
    info.strings[1] = totalText;
    info.intToPass[0] = total == 0 ? 0 : done / ((total + 99) / 100);
    if(info.intToPass[0] > 100) info.intToPass[0] = 100;
    this->SetText(BMG_UPDATE_PROGRESS, info);
}

void UpdatePage::AfterControlUpdate() {
    Client::Update(); //gives the thread's memory back once it has ended
    ++this->viewFrames;
    if(this->currentState != STATE_ACTIVE || this->isClosing) return;
    if(this->view == VIEW_CHECKING) {
        if(Client::IsBusy() || this->viewFrames < 45) return; //long enough to read: the answer is usually there at once
        switch(Client::GetAnswer()) {
            case Client::ANSWER_NEWER:
                if(Client::IsDownloaded()) this->ShowReady();
                else this->Show(VIEW_NEWS);
                break;
            case Client::ANSWER_NEWEST: this->Show(VIEW_NEWEST); break;
            default: this->Show(VIEW_NOCHECK); break;
        }
        return;
    }
    if(this->view == VIEW_RESTART) this->UpdateRestart();
    if(this->view == VIEW_RESTARTING && this->viewFrames == (IsConsole() ? 200 : 30)) Restart::Go(); //there is more to read on a console
    if(this->view != VIEW_PROGRESS) return;
    u32 done, total;
    const Client::DownloadState state = Client::GetDownload(done, total);
    if(state == Client::DOWNLOAD_RUNNING || Client::IsBusy()) {
        if(this->curStateDuration % 6 == 0) this->ShowProgress();
        return;
    }
    switch(state) {
        case Client::DOWNLOAD_DONE: this->ShowReady(); break;
        case Client::DOWNLOAD_NOSPACE: this->Show(VIEW_NOSPACE); break;
        case Client::DOWNLOAD_STOPPED: this->Close(); break;
        default: this->Show(VIEW_NOANSWER); break;
    }
}

void UpdatePage::OnButtonClick(PushButton& button, u32 hudSlotId) {
    if(button.buttonId >= 2) this->TurnPage(button.buttonId == 3);
    else this->Choose(button.buttonId == 0);
}

//B: what the second button does, or the only one; nothing while the update's restart counts down (My Stuff's: Restart Later)
void UpdatePage::OnBackPress(u32 hudSlotId) {
    if(this->currentState == STATE_ACTIVE && (this->view != VIEW_RESTART || this->isMyStuff)) this->Choose(this->buttons[1].isHidden);
}

void UpdatePage::Choose(bool isFirst) {
    if(this->isClosing) return;
    switch(this->view) {
        case VIEW_NOSTART:
            if(this->isCheck) this->StartCheck();
            else if(Client::GetNews() != nullptr) this->Show(VIEW_NEWS); //and the newer beta, if there is one: the same once more, perhaps
            else this->Close();
            return;
        case VIEW_RESTART: //Restart Now; Restart Later only in My Stuff's window
            if(isFirst) this->isRestartWanted = true;
            else if(this->isMyStuff) this->isLeaving = true;
            return;
        case VIEW_RESTARTING:
            return;
        case VIEW_NOCHECK:
            if(isFirst) this->StartCheck();
            else this->Close();
            return;
        case VIEW_PROGRESS:
            Client::StopDownload(); //AfterControlUpdate closes the window once it has stopped
            return;
        case VIEW_CHECKING: //Cancel: the check goes on, and the main menu has its news
        case VIEW_NEWEST:
        case VIEW_DONE:
            this->Close();
            return;
        case VIEW_NEWS:
            if(!isFirst || this->buttons[1].isHidden) this->Close();
            else if(Client::StartDownload()) this->Show(VIEW_PROGRESS);
            else this->Show(VIEW_NOANSWER);
            return;
        default: //Try Again and Close
            if(isFirst && Client::StartDownload()) this->Show(VIEW_PROGRESS);
            else if(!isFirst) this->Close();
    }
}

void UpdatePage::Close() {
    if(this->isMyStuff) isMyStuffAnswered = true; //the settings under it leave now (SettingsPanel)
    this->isClosing = true;
    this->EndStateAnimated(1, 0.0f);
}

}//namespace Update
}//namespace Pulsar
