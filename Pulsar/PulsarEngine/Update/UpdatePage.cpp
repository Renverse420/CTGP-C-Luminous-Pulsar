#include <core/rvl/OS/OS.hpp>
#include <core/rvl/OS/OSCache.hpp>
#include <core/System/SystemManager.hpp>
#include <core/nw4r/lyt/Pane.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <PulsarSystem.hpp>
#include <UI/EventTable/RoomTable.hpp>
#include <Update/UpdateClient.hpp>
#include <Update/UpdateStorage.hpp>
#include <Update/Restart.hpp>
#include <Update/UpdatePage.hpp>

extern "C" void* RKNetSOAlloc(u32 id, s32 size); //80658418, 0x20-aligned: the network heap, empty while offline (UpdateClient.cpp)
extern "C" void RKNetSOFree(u32 id, void* block, s32 size); //80658498
extern "C" void GXInvalidateTexAll();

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
static const float qrScale = 1.6f; //TeamMii's picture is 75 units: a code 120 high, between the window's first line and the link's two
static const float qrY = 48.0f;
static const u32 restartSeconds = 5;

static void Widen(wchar_t* to, const char* from) {
    do *to++ = static_cast<u8>(*from); while(*from++ != '\0');
}

static void FormatSize(char* to, u32 size, u32 bytes) { //"687 KB", "1.4 MB"
    const u32 kilobytes = (bytes + 1023) / 1024;
    if(kilobytes < 1000) snprintf(to, size, "%d KB", kilobytes);
    else snprintf(to, size, "%d.%d MB", kilobytes / 1024, kilobytes % 1024 * 10 / 1024);
}

static void WidenSize(wchar_t* to, u32 bytes) {
    char text[16];
    FormatSize(text, sizeof(text), bytes);
    Widen(to, text);
}

static void FormatTime(char* to, u32 size, u32 seconds) { //"about 20 s", "about 3 min"
    if(seconds < 60) snprintf(to, size, "about %d s", seconds <= 5 ? 5 : (seconds + 4) / 5 * 5);
    else snprintf(to, size, "about %d min", (seconds + 30) / 60);
}

//A link in as few lines as it takes, of at most 50 characters (60% of the usual size: BMG_UPDATE_QR): after a '/' in a line's second half where the rest still
//fits in the lines left, else lines of even length
static const u32 linkLineMax = 50;
static void WidenLink(wchar_t* to, const char* link) {
    const u32 length = strlen(link);
    u32 at = 0;
    while(length - at > linkLineMax) {
        const u32 lines = (length - at + linkLineMax - 1) / linkLineMax;
        u32 cut = at + (length - at + lines - 1) / lines;
        for(u32 i = at + linkLineMax; i > at + linkLineMax / 2; --i) {
            if(link[i - 1] != '/' || length - i > (lines - 1) * linkLineMax) continue;
            cut = i;
            break;
        }
        for(; at < cut; ++at) *to++ = static_cast<u8>(link[at]);
        *to++ = '\n';
    }
    for(; at < length; ++at) *to++ = static_cast<u8>(link[at]);
    *to = 0;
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

UpdatePage::UpdatePage() : view(VIEW_NEWS), notePage(0), shownDone(0), viewFrames(0), isClosing(false), isCheck(false), isMyStuff(false), isRestartWanted(false), isLeaving(false),
    isGoingBack(false), hasQRPane(false), qrTexture(nullptr), qrTextureSize(0) {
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

    this->InitControlGroup(8);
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
    //the QR code's picture: the team select's face (UIAssets.szs), alone: the code has a white border of its own
    this->AddControl(7, this->qr, 0);
    {
        static const char* noAnimations[] = { nullptr, nullptr, nullptr, nullptr }; //its groups' (TeamSelect's "Translate"...): none; nullptr itself won't do
        ControlLoader loader(&this->qr);
        loader.Load(UI::controlFolder, "TeamMii", "Mii0", noAnimations);
    }
    this->qr.drawPriority = -400.0f; //over the window
    nw4r::lyt::Pane* face = this->qr.layout.GetPaneByName("chara");
    this->hasQRPane = face != nullptr && face->GetMaterial() != nullptr && face->GetMaterial()->GXMemNum.texMap > 0;
    if(face != nullptr) face->trans.x = 0.0f;
    static const char* const others[3] = { "bg", "border", "chara_shadow" };
    for(int i = 0; i < 3; ++i) {
        nw4r::lyt::Pane* pane = this->qr.layout.GetPaneByName(others[i]);
        if(pane != nullptr) pane->flag &= ~1; //not drawn
    }
    PositionAndScale& qrPlace = this->qr.positionAndscale[0];
    qrPlace.position.x = 0.0f;
    qrPlace.position.y = qrY;
    qrPlace.scale.x = qrScale;
    qrPlace.scale.z = qrScale;
    this->qr.CalcPositions();
    this->qr.isHidden = true;
}

void UpdatePage::OnDispose() {
    this->FreeQR();
    Restart::End();
}

void UpdatePage::OnActivate() {
    this->isClosing = false;
    this->isCheck = isCheckWanted;
    isCheckWanted = false;
    this->isMyStuff = isMyStuffWanted;
    isMyStuffWanted = false;
    this->isGoingBack = false;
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

//The news' pages: each beta's notes, the newest beta's first, in pages of Client::pageLines lines (since Beta 112 a beta can have several)
static const char* GetNotes(u32 beta) { return beta == 0 ? shown.text : shownOlder[beta - 1].text; }

static u32 CountPages(const char* text) {
    u32 lines = 1;
    for(; *text != '\0'; ++text) lines += *text == '\n';
    return (lines + Client::pageLines - 1) / Client::pageLines;
}

static u32 CountPages() {
    u32 pages = 0;
    for(u32 beta = 0; beta <= shownOlderCount; ++beta) pages += CountPages(GetNotes(beta));
    return pages;
}

//A page's lines: at most max characters and a 0
static void WidenPage(wchar_t* to, const char* text, u32 page, u32 max) {
    for(u32 skipped = 0; *text != '\0' && skipped < page * Client::pageLines; ++text) skipped += *text == '\n';
    for(u32 lines = 0, length = 0; *text != '\0' && length < max; ++text, ++length) {
        if(*text == '\n' && ++lines == Client::pageLines) break;
        *to++ = static_cast<u8>(*text);
    }
    *to = 0;
}

//The download's size and about how long it takes: "3.4 MB, about 20 s"
static void WidenDownload(wchar_t* to) {
    char text[40];
    FormatSize(text, sizeof(text), shown.neededSize);
    if(shown.seconds != 0) {
        const u32 length = strlen(text);
        strcpy(text + length, ", ");
        FormatTime(text + length + 2, sizeof(text) - length - 2, shown.seconds);
    }
    Widen(to, text);
}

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
    wchar_t name[Client::nameMax + 1], ownName[Client::nameMax + 1], text[Client::textMax + 1], size[40], pageName[Client::nameMax + 1];
    Text::Info info;
    info.strings[0] = name;
    info.strings[1] = ownName;
    info.strings[2] = text;
    info.strings[3] = size;
    info.strings[4] = pageName;
    Widen(name, shown.name);
    Client::GetOwnName(ownName);
    WidenDownload(size);
    const u32 pages = CountPages();
    if(pages <= 1) {
        WidenPage(text, shown.text, 0, Client::textMax);
        this->SetText(BMG_UPDATE_NEWS, info);
        return;
    }
    const u32 page = this->notePage < pages ? this->notePage : 0;
    u32 beta = 0, first = 0; //the beta of the page, and its first page
    while(beta < shownOlderCount && first + CountPages(GetNotes(beta)) <= page) first += CountPages(GetNotes(beta++));
    Widen(pageName, beta == 0 ? shown.name : shownOlder[beta - 1].name);
    WidenPage(text, GetNotes(beta), page - first, Client::textMax);
    info.intToPass[0] = page + 1;
    info.intToPass[1] = pages;
    this->SetText(BMG_UPDATE_NEWS_PAGE, info);
}

//The right button goes back in time, the left one forward, round and round
void UpdatePage::TurnPage(bool isOlder) {
    const u32 pages = CountPages();
    if(this->view != VIEW_NEWS || pages <= 1 || this->isClosing) return;
    this->notePage = (this->notePage + (isOlder ? 1 : pages - 1)) % pages;
    this->ShowNotes();
}

//---------------- the QR code (since Beta 112) ----------------

static const u32 qrWorkSize = (RoomTable::QRWorkSize + 0x1F) & ~0x1F;

//The code of the news' link as an IA4 texture on TeamMii's face, one texel a module with a light border of 4 or more, as the room table's (EventTablePage::MakeQR).
//Its memory from the network heap, only while it is shown
void UpdatePage::ShowQR(bool isShown) {
    if(isShown && this->qrTexture == nullptr && this->hasQRPane && shown.link[0] != '\0') {
        u8* work = static_cast<u8*>(RKNetSOAlloc(0, qrWorkSize));
        const u32 side = work == nullptr ? 0 : RoomTable::MakeQR(shown.link, strlen(shown.link), work);
        const u32 textureSide = (side + 8 + 7) & ~7;
        if(side != 0) {
            this->qrTextureSize = textureSide * textureSide;
            this->qrTexture = static_cast<u8*>(RKNetSOAlloc(0, this->qrTextureSize));
        }
        if(this->qrTexture != nullptr) {
            const u32 offset = (textureSide - side) / 2;
            for(u32 y = 0; y < textureSide; ++y) {
                for(u32 x = 0; x < textureSide; ++x) {
                    const bool isInCode = x >= offset && y >= offset && x - offset < side && y - offset < side;
                    const bool isDark = isInCode && RoomTable::QRModule(work, side, x - offset, y - offset);
                    //IA4: 8x4 texel tiles of 32 bytes, alpha in the high nibble
                    this->qrTexture[((y >> 2) * (textureSide >> 3) + (x >> 3)) * 32 + (y & 3) * 8 + (x & 7)] = isDark ? 0xF0 : 0xFF;
                }
            }
            OS::DCFlushRange(this->qrTexture, this->qrTextureSize);
            nw4r::lyt::Material* material = this->qr.layout.GetPaneByName("chara")->GetMaterial();
            nw4r::lyt::TexMap& map = material->GetTexMapAry()[0];
            map.image = this->qrTexture;
            map.palette = nullptr;
            map.width = textureSide;
            map.height = textureSide;
            map.minLOD = 0.0f;
            map.maxLOD = 0.0f;
            map.LODBias = 0;
            map.paletteEntryNum = 0;
            map.bits.textureFormat = GX::GX_TF_IA4;
            map.bits.mipmap = 0;
            map.bits.wrapS = 0; //clamp
            map.bits.wrapT = 0;
            map.bits.minFilter = 0; //near: sharp modules
            map.bits.magFilter = 0;
            map.bits.biasClampEnable = 0;
            map.bits.edgeLODEnable = 0;
            map.bits.anisotropy = 0;
            map.bits.paletteFormat = 0;
            for(int i = 0; i < 2; ++i) { //black and white as the material's two colors, should it map the texture between them
                material->tevColours[i].r = i == 0 ? 0 : 255;
                material->tevColours[i].g = i == 0 ? 0 : 255;
                material->tevColours[i].b = i == 0 ? 0 : 255;
                material->tevColours[i].a = 255;
            }
            GXInvalidateTexAll(); //the texture cache may hold what was at that address before
            OS::Report("Pulsar: update: QR code of the link, %d modules\n", side);
        }
        if(work != nullptr) RKNetSOFree(0, work, qrWorkSize);
    }
    this->qr.isHidden = !isShown || this->qrTexture == nullptr;
}

void UpdatePage::FreeQR() {
    this->qr.isHidden = true;
    if(this->qrTexture == nullptr) return;
    RKNetSOFree(0, this->qrTexture, this->qrTextureSize);
    this->qrTexture = nullptr;
}

//---------------- the views ----------------

void UpdatePage::Show(View view) {
    if(this->view == VIEW_QR && view != VIEW_QR) this->FreeQR();
    this->view = view;
    this->viewFrames = 0;
    wchar_t name[Client::nameMax + 1], ownName[Client::nameMax + 1], text[Client::textMax + 1], size[40], packName[Client::nameMax + 1];
    wchar_t link[Client::linkMax + Client::linkMax / (linkLineMax / 2) + 1];
    Text::Info info;
    info.strings[0] = name;
    info.strings[1] = ownName;
    info.strings[2] = text;
    info.strings[3] = size;
    info.strings[4] = packName;
    info.strings[5] = link;
    const Client::News* news = Client::GetNews();
    if((view == VIEW_NEWS || view == VIEW_DONE || view == VIEW_RESTART) && news != nullptr && !this->isMyStuff) {
        shown = *news;
        shownOlderCount = Client::GetOlderCount();
        for(u32 i = 0; i < shownOlderCount; ++i) shownOlder[i] = Client::GetOlder(i);
        this->notePage = 0;
        Client::SetNewsShown();
    }
    this->SetPageButtons(view == VIEW_NEWS && CountPages() > 1);
    Widen(name, shown.name);
    Client::GetOwnName(ownName);
    WidenPage(text, shown.text, 0, Client::textMax);
    WidenDownload(size);
    const bool hasPack = Client::GetPackName(packName);
    WidenLink(link, shown.link);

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
            else if(shown.link[0] != '\0' && this->hasQRPane) this->SetButtons(BMG_UPDATE_OK, BMG_UPDATE_QR_BUTTON, &info); //the zip's link, as a QR code
            else this->SetButtons(BMG_UPDATE_OK, 0, &info);
            break;
        case VIEW_QR:
            this->SetText(BMG_UPDATE_QR, info);
            this->SetButtons(BMG_UPDATE_BACK, 0, &info);
            this->ShowQR(true);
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
            if(this->isCheck && Storage::GetActive() != nullptr && hasPack) { //under an update: and back to the pack's own beta
                this->SetText(BMG_UPDATE_NEWEST_UPDATED, info);
                this->SetButtons(BMG_UPDATE_OK, BMG_UPDATE_USEPACK, &info);
            }
            else {
                this->SetText(BMG_UPDATE_NEWEST, info);
                this->SetButtons(BMG_UPDATE_OK, 0, &info);
            }
            break;
        case VIEW_GOBACK:
            this->SetText(BMG_UPDATE_GOBACK, info);
            this->SetButtons(BMG_UPDATE_GOBACK_BUTTON, BMG_UPDATE_CANCEL, &info);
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
                this->SetText(this->isGoingBack ? BMG_UPDATE_GOINGBACK : BMG_UPDATE_RESTARTIN, info);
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

//Back to the pack's own beta: the update is forgotten (its files stay until the next download takes them away), and the game starts again as after a download.
//Where it can't by itself, the player is told to start it again: "Beta 97 is ready!"
void UpdatePage::GoBack() {
    Storage::Forget();
    OS::Report("Pulsar: update: back to the pack's own beta\n");
    wchar_t packName[Client::nameMax + 1];
    Client::GetPackName(packName);
    for(u32 i = 0; i <= Client::nameMax; ++i) shown.name[i] = static_cast<char>(packName[i]);
    this->isGoingBack = true;
    this->ShowReady();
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
    wchar_t name[Client::nameMax + 1], packName[Client::nameMax + 1];
    Widen(name, shown.name);
    Client::GetPackName(packName);
    Text::Info info;
    info.strings[0] = name;
    info.strings[4] = packName;
    info.intToPass[0] = restartSeconds - seconds;
    this->SetText(this->isGoingBack ? BMG_UPDATE_GOINGBACK : BMG_UPDATE_RESTARTIN, info);
}

void UpdatePage::ShowProgress() {
    u32 done, total;
    Client::GetDownload(done, total);
    if(done == this->shownDone) return;
    this->shownDone = done;
    wchar_t doneText[16], totalText[16], leftText[32];
    Text::Info info;
    WidenSize(doneText, done);
    WidenSize(totalText, total);
    const u32 seconds = Client::GetSecondsLeft();
    char time[24], left[32];
    left[0] = '\0';
    if(seconds != 0) {
        FormatTime(time, sizeof(time), seconds);
        snprintf(left, sizeof(left), "%s left", time);
    }
    Widen(leftText, left);
    info.strings[0] = doneText;
    info.strings[1] = totalText;
    info.strings[2] = leftText;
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

//B: what the second button does, or the only one; nothing while the update's restart counts down (My Stuff's: Restart Later). Where the second button goes back to
//the pack's beta or shows the QR code, B closes
void UpdatePage::OnBackPress(u32 hudSlotId) {
    if(this->currentState != STATE_ACTIVE || (this->view == VIEW_RESTART && !this->isMyStuff)) return;
    if(this->view == VIEW_NEWEST || (this->view == VIEW_NEWS && shown.downloadSize == 0)) this->Close();
    else this->Choose(this->buttons[1].isHidden);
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
        case VIEW_NEWEST: //OK; Use <the pack's beta> under an update
            if(isFirst || this->buttons[1].isHidden) this->Close();
            else this->Show(VIEW_GOBACK);
            return;
        case VIEW_GOBACK:
            if(isFirst) this->GoBack();
            else this->Show(VIEW_NEWEST);
            return;
        case VIEW_QR:
            this->Show(VIEW_NEWS);
            return;
        case VIEW_CHECKING: //Cancel: the check goes on, and the main menu has its news
        case VIEW_DONE:
            this->Close();
            return;
        case VIEW_NEWS:
            if(shown.downloadSize == 0) { //OK, or the QR code
                if(isFirst || this->buttons[1].isHidden) this->Close();
                else this->Show(VIEW_QR);
            }
            else if(!isFirst) this->Close();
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
    this->FreeQR();
    this->isClosing = true;
    this->EndStateAnimated(1, 0.0f);
}

}//namespace Update
}//namespace Pulsar
