#include <MarioKartWii/UI/Page/RaceHUD/RaceHUD.hpp>
#include <UI/RoomMessages.hpp>
#include <UI/UI.hpp>
#include <IO/StartFiles.hpp>
#include <PulsarSystem.hpp>

//Expanded Pages:
#include <Ghost/UI/ExpGhostSelect.hpp>
#include <SlotExpansion/UI/ExpCupSelect.hpp>
#include <Settings/UI/ExpFroomPage.hpp>
#include <Settings/UI/ExpGlobePage.hpp>
#include <Settings/UI/ExpOptionsPage.hpp>
#include <Settings/UI/ExpWFCMainPage.hpp>
#include <UI/ChangeCombo/ChangeCombo.hpp>
#include <UI/RoomKick/RoomKickPage.hpp>
#include <UI/SelectStage/VariantSelect.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamSelect.hpp>
#include <UI/ExtendedTeamSelect/Result/ExtendedTeamResultTotal.hpp>
#include <UI/ExtendedTeamSelect/Result/ExtendedTeamResultIrregularTotal.hpp>

//Pulsar Custom Pages:
#include <UI/TeamSelect/TeamSelect.hpp>
#include <Gamemodes/KO/KORaceEndPage.hpp>
#include <Gamemodes/KO/KOMgr.hpp>
#include <Gamemodes/KO/KOWinnerPage.hpp>
#include <Settings/UI/SettingsPanel.hpp>
#include <Settings/UI/NumberPadPage.hpp>
#include <SlotExpansion/UI/CTOrderPopup.hpp>
#include <SlotExpansion/UI/CupOrganizer.hpp>
#include <SlotExpansion/UI/TrackFinder.hpp>
#include <SlotExpansion/UI/ExpCourseSelect.hpp>
#include <SlotExpansion/UI/ExpBattleCupSelect.hpp>
#include <UI/EventTable/EventTable.hpp>
#include <UI/EventTable/KeyboardPage.hpp>
#include <UI/EventTable/RoomTable.hpp>
#include <Update/UpdatePage.hpp>
#include <Update/LicensePage.hpp>
#include <UI/MiiCreator/ExpLicenseSettings.hpp>
#include <UI/MiiCreator/MiiCreatorPage.hpp>
#include <UI/RoomList/RoomList.hpp>


namespace Pulsar {
namespace UI {

const char controlFolder[] = "control";
const char buttonFolder[] = "button";
const char raceFolder[] = "game_image";
const char bgFolder[] = "bg";

TextBoxChars::~TextBoxChars() { pulTextBoxBytes = previous; }

//ExpSection
static ExpSection* CreateSection() {
    return new ExpSection;
}
kmCall(0x8063504c, CreateSection);
kmWrite32(0x80635058, 0x60000000);

//The Battle and VS menus' Rules button and the drift select screen's Help button: UIAssets' copies with the settings buttons' look. They need
//their own names because the menus' own archives, which all have the game's, are searched before UIAssets
kmWrite24(0x808acdab, 'PUL'); //RuleSetting -> PULeSetting (BattleModeSelect, 8083b24c)
kmWrite24(0x808ae7da, 'PUL'); //RuleSetting -> PULeSetting (VSModeSelect, 80852298)
kmWrite24(0x808adecf, 'PUL'); //DriftHelp -> PULftHelp (DriftSelect, 8084dee8)

void ExpSection::CreatePages(ExpSection& self, SectionId id) {
    const System* system = System::sInstance;
    StartFiles::RedrawMiis();
    self.CreateSectionPages(id);
    memset(&self.pulPages, 0, sizeof(Page*) * PULPAGE_MAX);
    self.CreatePulPages();
}
kmCall(0x80622088, ExpSection::CreatePages);

void ExpSection::CreatePulPages() {

    const System* system = System::sInstance;
    switch(this->sectionId) {


        case SECTION_GP:                          //0x1e
        case SECTION_TT:                          //0x1f
        case SECTION_P1VS:                        //0x20
        case SECTION_P2VS:                        //0x21
        case SECTION_P3VS:                        //0x22
        case SECTION_P4VS:                        //0x23
        case SECTION_P1TEAM_VS:                   //0x24
        case SECTION_P2TEAM_VS:                   //0x25
        case SECTION_P3TEAM_VS:                   //0x26
        case SECTION_P4TEAM_VS:                   //0x27
            if(system->IsContext(PULSAR_MODE_OTT)) {
                this->CreateAndInitPage(*this, PAGE_TT_SPLITS);
                Pages::RaceHUD::sInstance->nextPageId = PAGE_TT_SPLITS;
            }
            //offline, the context is never on: offline Team VS with Extended Teams (the setting) needs them as much
            if(system->IsContext(PULSAR_EXTENDEDTEAMS) || ExtendedTeamManager::IsActivated()) {
                this->CreateAndInitPage(*this, PULPAGE_EXTENDEDTEAMS_RESULT_TOTAL);
                this->CreateAndInitPage(*this, PULPAGE_EXTENDEDTEAMS_RESULT_TOTAL_IRREGULAR);
            }
            break;
        //An offline Extended Teams battle: the game's results after a battle are red's and blue's (BattleLeaderboardUpdate, then
        //BattleLeaderboardTotal). Instead each player's points (GPVSLeaderboardUpdate, as after a VS race) and the teams' totals, then the
        //battle's own end menus (ExtendedTeamResultTotal::GetNextPage); the HUD's next page was the battle results (BattleHUD's constructor)
        case SECTION_P1BATTLE:                    //0x28
        case SECTION_P2BATTLE:                    //0x29
        case SECTION_P3BATTLE:                    //0x2a
        case SECTION_P4BATTLE:                    //0x2b
            if(ExtendedTeamManager::IsOfflineBattleActivated()) {
                if(this->pages[PAGE_GPVS_LEADERBOARD_UPDATE] == nullptr) this->CreateAndInitPage(*this, PAGE_GPVS_LEADERBOARD_UPDATE);
                this->CreateAndInitPage(*this, PULPAGE_EXTENDEDTEAMS_RESULT_TOTAL);
                this->CreateAndInitPage(*this, PULPAGE_EXTENDEDTEAMS_RESULT_TOTAL_IRREGULAR);
                Pages::RaceHUD::sInstance->nextPageId = PAGE_GPVS_LEADERBOARD_UPDATE;
            }
            break;
            case SECTION_P1_WIFI_VS_VOTING:            //0x58
            case SECTION_P1_WIFI_BATTLE_VOTING:        //0x59
            case SECTION_P2_WIFI_VS_VOTING:            //0x5e
            case SECTION_P2_WIFI_BATTLE_VOTING:        //0x5f
            case SECTION_P1_WIFI_FROOM_VS_VOTING:      //0x60
            case SECTION_P1_WIFI_FROOM_TEAMVS_VOTING:  //0x61
            case SECTION_P1_WIFI_FROOM_BALLOON_VOTING: //0x62
            case SECTION_P1_WIFI_FROOM_COIN_VOTING:    //0x63
            case SECTION_P2_WIFI_FROOM_VS_VOTING:      //0x64
            case SECTION_P2_WIFI_FROOM_TEAMVS_VOTING:  //0x65
            case SECTION_P2_WIFI_FROOM_BALLOON_VOTING: //0x66
            case SECTION_P2_WIFI_FROOM_COIN_VOTING:    //0x67
            this->CreateAndInitPage(*this, SettingsPanel::id); //the VR page's Settings button (ExpVR)
            this->CreateAndInitPage(*this, NumberPad::id); //the HUD colors' Red, Green and Blue open it
            //a friend room's GP points, over the VR page (ExpVR opens it)
            if(this->sectionId >= SECTION_P1_WIFI_FROOM_VS_VOTING) this->CreateAndInitPage(*this, EventTablePage::id);
            break;

        case SECTION_P1_WIFI_VS: //0x68
        case SECTION_P2_WIFI_VS: //0x69
        case SECTION_P1_WIFI_FRIEND_VS:       //0x70
        case SECTION_P1_WIFI_FRIEND_TEAMVS:   //0x71
        case SECTION_P2_WIFI_FRIEND_VS:       //0x74
        case SECTION_P2_WIFI_FRIEND_TEAMVS:   //0x75
        case SECTION_P1_WIFI_FRIEND_BALLOON:  //0x72
        case SECTION_P1_WIFI_FRIEND_COIN:     //0x73
        case SECTION_P2_WIFI_FRIEND_BALLOON:  //0x76
        case SECTION_P2_WIFI_FRIEND_COIN:     //0x77
            if(system->IsContext(PULSAR_MODE_OTT)) {
                this->CreateAndInitPage(*this, PAGE_TT_SPLITS);
                Pages::RaceHUD::sInstance->nextPageId = PAGE_TT_SPLITS;
            }
            if(system->IsContext(PULSAR_MODE_KO)) {
                this->CreateAndInitPage(*this, KO::RaceEndPage::id);
                this->CreateAndInitPage(*this, KO::WinnerPage::id);
            }
            if(system->IsContext(PULSAR_EXTENDEDTEAMS)) {
                this->CreateAndInitPage(*this, PULPAGE_EXTENDEDTEAMS_RESULT_TOTAL);
                this->CreateAndInitPage(*this, PULPAGE_EXTENDEDTEAMS_RESULT_TOTAL_IRREGULAR);
            }
            break;
        case SECTION_SINGLE_P_FROM_MENU:         //0x48
        case SECTION_SINGLE_P_TT_CHANGE_CHARA:   //0x49
        case SECTION_SINGLE_P_TT_CHANGE_COURSE:  //0x4a
        case SECTION_SINGLE_P_VS_NEXT_RACE:      //0x4b
        case SECTION_SINGLE_P_BT_NEXT_BATTLE:    //0x4c
        case SECTION_SINGLE_P_MR_CHOOSE_MISSION: //0x4d
        case SECTION_SINGLE_P_CHAN_RACE_GHOST:   //0x4e
        case SECTION_SINGLE_P_LIST_RACE_GHOST:   //0x50
        case SECTION_P1_WIFI:                    //0x55
        case SECTION_P1_WIFI_FROM_FROOM_RACE:    //0x56
        case SECTION_P1_WIFI_FROM_FIND_FRIEND:   //0x57
        case SECTION_P2_WIFI:                    //0x5b
        case SECTION_P2_WIFI_FROM_FROOM_RACE:    //0x5c
        case SECTION_OPTIONS:                    //0x8c
            this->CreateAndInitPage(*this, SettingsPanel::id);
            this->CreateAndInitPage(*this, NumberPad::id); //the settings' number rows open it
    }
    if(this->Get<Pages::GlobeSearch>() != nullptr && RoomList::HasFiles()) this->CreateAndInitPage(*this, RoomList::id); //the page before it, when there is more than one room
    if(this->hasAutoVote) {
        this->CreateAndInitPage(*this, PAGE_AUTO_ENDING2);
        this->CreateAndInitPage(*this, PAGE_MESSAGEBOX);
        this->CreateAndInitPage(*this, PAGE_SELECT_STAGE_MGR);
    }
    if(this->Get<ExpFroom>() != nullptr) {
        this->CreateAndInitPage(*this, PULPAGE_TEAMSELECT);
        this->CreateAndInitPage(*this, RoomKickPage::id);
        //Not gated on the context: the section's pages are created when the friend room loads, while PULSAR_EXTENDEDTEAMS only comes
        //later, from the host's ROOM packet; gated, the page would be missing exactly when the race start asks for it
        this->CreateAndInitPage(*this, PULPAGE_EXTENDEDTEAMSELECT);
        //the room's table of whole GPs (ExpFroom opens it after each GP): only in the room a GP comes back to (a room entered from the
        //menus starts a new table), with only the lines its table needs (about 12.5 KB each, the first 35 KB), and only if the section's heap has
        //the memory: the room after a GP has about 2.3 MB left since the pages ask for shorter texts (UI::TextBoxChars, 2026-12-15; it had 630 KB
        //before), and no other heap can give it then.
        //Without the memory for the teams' section, the players only (their rows keep their teams' colors)
        if((this->sectionId == SECTION_P1_WIFI_FROM_FROOM_RACE || this->sectionId == SECTION_P2_WIFI_FROM_FROOM_RACE) && RoomTable::HasTable()) {
            EGG::Heap* heap = System::sInstance->heap->BecomeCurrentHeap(); //(gives the current heap: the section's)
            heap->BecomeCurrentHeap();
            const s32 left = heap->getAllocatableSize(4);
            static const u32 margin = 16 * 1024;
            EventTablePage::isRoomTeamSectionDropped = false;
            u32 needed = EventTablePage::GetRoomPageSize();
            if(left < 0 || static_cast<u32>(left) < needed + margin) {
                EventTablePage::isRoomTeamSectionDropped = true;
                needed = EventTablePage::GetRoomPageSize();
            }
            if(left > 0 && static_cast<u32>(left) >= needed + margin) {
                EventTablePage::isNextInRoom = true;
                this->CreateAndInitPage(*this, EventTablePage::id);
                EventTablePage::isNextInRoom = false;
                OS::Report("Pulsar: room table page made%s: %d bytes, %d left\n", EventTablePage::isRoomTeamSectionDropped ? " without its teams" : "",
                    left - heap->getAllocatableSize(4), heap->getAllocatableSize(4));
                //the host changes the players' names there: without the memory for the keyboard, only the points
                if(EventTablePage::IsRoomHost()) {
                    const s32 leftForKeys = heap->getAllocatableSize(4);
                    if(leftForKeys > static_cast<s32>(Keyboard::memoryNeeded + margin)) {
                        this->CreateAndInitPage(*this, Keyboard::id);
                        OS::Report("Pulsar: keyboard page made: %d bytes, %d left\n", leftForKeys - heap->getAllocatableSize(4),
                            heap->getAllocatableSize(4));
                    }
                    else OS::Report("Pulsar: no keyboard page here: %d bytes left\n", leftForKeys);
                }
            }
            else OS::Report("Pulsar: no room table page here: %d bytes left, about %d needed\n", left, needed);
        }
    }
    //The variant page is a second CourseSelect, so it only exists in sections that already have one: anywhere else nothing reaches it
    if(this->Get<Pages::CourseSelect>() != nullptr) {
        this->CreateAndInitPage(*this, PULPAGE_VARIANTSELECT);
    }
    //the CT order popup opens over the cup select (ExpCupSelect)
    if(this->Get<Pages::CupSelect>() != nullptr) {
        this->CreateAndInitPage(*this, CTOrderPopup::id);
        this->CreateAndInitPage(*this, TrackFinder::id); //and the track finder
        //the cup organizer, which the popup opens. Not online: the vote's time is too short for it, and its menu has less memory left
        if(CupOrganizer::IsSection(this->sectionId)) this->CreateAndInitPage(*this, CupOrganizer::id);
    }
    //the game's two-button box over the main menu, for its Retro WFC buttons' question: Retro WFC or Direct Join (OnlineModePopup). The
    //main menu's sections don't have it; their archive (Title.szs) has its controls
    if(this->pages[PAGE_MAIN_MENU] != nullptr && this->pages[PAGE_VOTERANDOM_MESSAGE_BOX] == nullptr) {
        this->CreateAndInitPage(*this, PAGE_VOTERANDOM_MESSAGE_BOX);
    }
    if(this->pages[PAGE_LICENSE_SETTINGS] != nullptr && MiiCreator::HasFiles()) { //with the keyboard for the Mii's name
        this->CreateAndInitPage(*this, MiiCreator::id);
        this->CreateAndInitPage(*this, Keyboard::id);
    }
    //a newer beta is out
    if(this->pages[PAGE_MAIN_MENU] != nullptr || this->pages[PAGE_LICENSE_SELECT] != nullptr) this->CreateAndInitPage(*this, Update::UpdatePage::id);
}

void ExpSection::CreateAndInitPage(ExpSection& self, u32 id) {


    Page* page;
    PageId initId = static_cast<PageId>(id); //in case a pulpage wants a specific init id
    switch(id) {
        case PAGE_CUP_SELECT:
            page = new ExpCupSelect;
            break;
        case PAGE_COURSE_SELECT: //its cup strip has the cup select's 10 cups
            page = new ExpCourseSelect;
            break;
        case PAGE_BATTLE_CUP_SELECT: //4 battle cups: it has the 2 cup buttons the game's control doesn't
            page = new ExpBattleCupSelect;
            break;
        case PAGE_GHOST_SELECT:
            page = new ExpGhostSelect;
            break;
        case PAGE_FRIEND_ROOM:
            page = new ExpFroom;
            break;
        case PAGE_GLOBE: //every one: its OnInit is patched to make room for ExpGlobe's mode bubble
            page = new ExpGlobe;
            break;
            /* not needed since only static vars
        case PAGE_FRIEND_ROOM_MESSAGES:
            page = new ExpFroomMessages;
            break;
            */
        case PAGE_OPTIONS:
            page = new ExpOptions;
            break;
            /* not needed since only static vars
        case PAGE_SINGLE_PLAYER_MENU:
            page = new ExpSinglePlayer;
            break;
            */
        case PAGE_LICENSE_SELECT:
            page = new Update::ExpLicenseSelect;
            break;
        case PAGE_LICENSE_SETTINGS:
            page = new ExpLicenseSettings;
            break;
        case PAGE_WFC_MAIN:
            page = new ExpWFCMain;
            break;
        case PAGE_WFC_MODE_SELECT:
            page = new ExpWFCModeSel;
            break;
        case PAGE_VR:
            page = new ExpVR;
            break;
        case PAGE_SELECT_STAGE_MGR:
            page = new ExpSELECTStageMgr;
            break;
        case PAGE_CHARACTER_SELECT:
            page = new ExpCharacterSelect;
            break;
        case PAGE_KART_SELECT:
            page = new ExpKartSelect;
            break;
        case PAGE_BATTLE_KART_SELECT:
            page = new ExpBattleKartSelect;
            break;
        case PAGE_MULTIPLAYER_KART_SELECT:
            page = new ExpMultiKartSelect;
            break;
        case PAGE_GPVS_LEADERBOARD_UPDATE:
            page = new ExpGPVSLeaderboardUpdate;
            break;
        case PAGE_GPVS_TOTAL_LEADERBOARDS:
            page = new ExpGPVSLeaderboardTotal;
            break;
        case PAGE_WW_LEADERBOARDS_UPDATE:
            page = new ExpWWLeaderboardUpdate;
            break;

            //PULPAGES
        case TeamSelect::id:
            page = new TeamSelect;
            break;
        case RoomKickPage::id:
            page = new RoomKickPage;
            break;
        case KO::RaceEndPage::id:
            initId = KO::RaceEndPage::fakeId;
            page = new KO::RaceEndPage;
            break;
        case KO::WinnerPage::id:
            page = new KO::WinnerPage;
            break;
        case SettingsPanel::id:
            page = new SettingsPanel;
            break;
        case NumberPad::id:
            page = new NumberPad;
            break;
        case PULPAGE_VARIANTSELECT:
            page = new VariantSelect;
            break;
        case CTOrderPopup::id: //made after the game's pages: it shows the menus' top bar again if the section has it
            page = new CTOrderPopup(self.pages[PAGE_TOP_MENU_OVERLAY] != nullptr);
            break;
        case CupOrganizer::id:
            page = new CupOrganizer;
            break;
        case TrackFinder::id:
            page = new TrackFinder;
            break;
        case Update::UpdatePage::id:
            page = new Update::UpdatePage;
            break;
        case EventTablePage::id:
            page = new EventTablePage;
            break;
        case Keyboard::id:
            page = new Keyboard;
            break;
        case RoomList::id:
            page = new RoomList;
            break;
        case MiiCreator::id:
            page = new MiiCreator;
            break;
        case ExtendedTeamSelect::id:
            page = new ExtendedTeamSelect;
            break;
        case ExtendedTeamResultTotal::id:
            page = new ExtendedTeamResultTotal;
            break;
        case ExtendedTeamResultIrregularTotal::id:
            page = new ExtendedTeamResultIrregularTotal;
            break;
        default:
            page = self.CreatePageById(initId);


    }
    if(id < PULPAGE_INITIAL) self.Set(page, initId);
    else self.SetPulPage(page, static_cast<PulPageId>(id));
    page->Init(initId);

}
kmBranch(0x80622d08, ExpSection::CreateAndInitPage);

void ExpSection::DisposePulPages(SectionPad& pad, bool enablePointer) {
    pad.EnablePointer(enablePointer); //default
    register ExpSection* section;
    asm(mr section, r31;);
    for(int pulPageId = 0; pulPageId < PULPAGE_MAX; ++pulPageId) {
        Page* page = section->pulPages[pulPageId];
        if(page != nullptr) {
            page->Dispose();
            delete page;
        }
    }
}
kmCall(0x80622268, ExpSection::DisposePulPages);

void ExpSection::AddPageLayer(ExpSection& self, u32 id) {
    AddPageLayerAnimatedReturnTopLayer(self, id, 0xff);
}
kmBranch(0x80622da0, ExpSection::AddPageLayer);

Page* ExpSection::AddPageLayerAnimatedReturnTopLayer(ExpSection& self, u32 id, u32 animDirection) {

    if(animDirection == 0xff) animDirection = self.animDirection;
    Page* page;
    if(id < PULPAGE_INITIAL) {
        page = self.pages[id];
    }
    else page = self.pulPages[id - PULPAGE_INITIAL];

    if(page == nullptr) return nullptr;

    self.activePages[++self.layerCount] = page;
    if(animDirection != 0xffffffff) page->animationDirection = animDirection; //inlined Page::SetAnimDirection
    page->Activate();
    return page;
}
kmBranch(0x80622e00, ExpSection::AddPageLayerAnimatedReturnTopLayer);

//The game keeps its top layer 4 bytes past this header's activePages: Section::GetTopLayerPage reads 0x354 + (layerCount - 1) * 4, which
//is activePages[layerCount] here (activePages starts at 0x350), where AddPageLayerAnimatedReturnTopLayer stores it too
bool ExpSection::IsTopLayer(const Page& page) {
    const Section* section = SectionMgr::sInstance->curSection;
    return section->layerCount > 0 && section->activePages[section->layerCount] == &page;
}


kmWrite32(0x80623128, 0x48000020); //skip the usual activate
kmWrite32(0x80623140, 0x60000000); //nop layerCount increase, as AddPageLayer will do it for us
kmWrite32(0x80623144, 0x60000000); //nop setanimdirection as r29 is faulty

void ExpSection::SetNextPage(u32 id, u32 animDirection) {
    register ExpSection* self;
    asm(mr self, r28;);
    AddPageLayerAnimatedReturnTopLayer(*self, id, animDirection);
}
kmCall(0x8062314c, ExpSection::SetNextPage);

//Various Util funcs
void ChangeImage(LayoutUIControl& control, const char* paneName, const char* tplName) {
    TPLPalettePtr tplRes = static_cast<TPLPalettePtr>(control.layout.resources->multiArcResourceAccessor.GetResource(lyt::res::RESOURCETYPE_TEXTURE, tplName));
    if(tplRes != nullptr) control.layout.GetPaneByName(paneName)->GetMaterial()->GetTexMapAry()->ReplaceImage(tplRes);
};

//Implements the use of Pulsar's BMGHolders when needed: an id is looked up in the asset BMG (message/Config.bmg in RaceAssets.szs),
//then in Config.pul's BMG, then in the holder the game asked
static const BMGHolder* customSource; //holder the last looked up id was found in, nullptr = the game's

static int GetMsgIdxByBmgId(const BMGHolder& bmg, s32 bmgId) {
    if(bmg.messageIds == nullptr) return -1; //holder without a file, such as the asset BMG when the assets have none
    const BMGMessageIds& msgIds = *bmg.messageIds;
    int ret = -1;
    for(int i = 0; i < msgIds.msgCount; ++i) {
        int curBmgId = msgIds.messageIds[i];
        if(curBmgId == bmgId) {
            ret = i;
            break;
        }
        else if(curBmgId > bmgId) break;
    }
    return ret;
}

static int GetMsgIdxById(const BMGHolder& normalHolder, s32 bmgId) {
    const System* system = System::sInstance;
    const BMGHolder* const customHolders[2] ={ &system->GetAssetBMG(), &system->GetBMG() };
    for(int i = 0; i < 2; ++i) {
        const int ret = GetMsgIdxByBmgId(*customHolders[i], bmgId);
        if(ret >= 0) {
            customSource = customHolders[i];
            return ret;
        }
    }
    customSource = nullptr;
    return GetMsgIdxByBmgId(normalHolder, bmgId);
}
kmBranch(0x805f8c88, GetMsgIdxById);

wchar_t* GetMsgByMsgIdx(const BMGHolder& bmg, s32 msgIdx) {
    if(bmg.info == nullptr) return nullptr;
    const BMGInfo& info = *bmg.info;
    if(msgIdx < 0 || msgIdx >= info.msgCount) return nullptr;
    const u32 offset = info.entries[msgIdx].dat1Offset & 0xFFFFFFFE;
    const BMGData& data = *bmg.data;
    return reinterpret_cast<wchar_t*>((u8*)&data + offset);
}

wchar_t* GetMsg(const BMGHolder& normalHolder, s32 msgIdx) {
    wchar_t* ret = nullptr;
    if(customSource != nullptr) ret = GetMsgByMsgIdx(*customSource, msgIdx);
    if(ret == nullptr) ret = GetMsgByMsgIdx(normalHolder, msgIdx);
    return ret;
}
kmBranch(0x805f8cf0, GetMsg);

const u8* GetFontIndex(const BMGHolder& bmg, s32 msgIdx) {
    if(bmg.info == nullptr) return nullptr;
    const BMGInfo& info = *bmg.info;
    if(msgIdx < 0 || msgIdx >= info.msgCount) return nullptr;
    return &info.entries[msgIdx].font;
};

const u8* GetFont(const BMGHolder& normalHolder, s32 msgIdx) {
    const u8* ret = nullptr;
    if(customSource != nullptr) ret = GetFontIndex(*customSource, msgIdx);
    if(ret == nullptr) ret = GetFontIndex(normalHolder, msgIdx);
    return ret;
}
kmBranch(0x805f8d2c, GetFont);

//Text of a Pulsar id (asset BMG, then Config.pul), nullptr if neither has it
const wchar_t* GetCustomMsg(s32 bmgId) {
    const BMGHolder& bmg = System::sInstance->GetBMG();
    const int idx = GetMsgIdxById(bmg, bmgId);
    return GetMsg(bmg, idx);
}

const wchar_t* GetConfigMsg(s32 bmgId) {
    const BMGHolder& bmg = System::sInstance->GetBMG();
    if(bmg.messageIds == nullptr) return nullptr;
    const BMGMessageIds& ids = *bmg.messageIds;
    s32 low = 0, high = ids.msgCount; //they are in order
    while(low < high) {
        const s32 middle = (low + high) / 2;
        if(static_cast<s32>(ids.messageIds[middle]) < bmgId) low = middle + 1;
        else high = middle;
    }
    if(low >= ids.msgCount || static_cast<s32>(ids.messageIds[low]) != bmgId) return nullptr;
    return GetMsgByMsgIdx(bmg, low);
}

const wchar_t* GetCommonMsg(s32 bmgId, const LayoutUIControl* control) {
    const BMGHolder& normal = control->commonBmgs;

    int idx = GetMsgIdxById(normal, bmgId);
    return GetMsg(normal, idx);
}

void ResetMatColor(lyt::Pane* pane, u32 color) {
    lyt::Material* mat = pane->material;
    ut::Color colors(color);
    mat->tevColours[0].r = colors.r;
    mat->tevColours[0].g = colors.g;
    mat->tevColours[0].b = colors.b;
    mat->tevColours[0].a = colors.a;
    mat->tevColours[1].r = 0xff;
    mat->tevColours[1].g = 0xff;
    mat->tevColours[1].b = 0xff;
    mat->tevColours[1].a = 0xff;
}
void UnbindRLMC(lyt::Material* mat) {
    for(ut::LinkList<lyt::AnimationLink, offsetof(lyt::AnimationLink, link)>::Iterator it = mat->animLinkList.GetBeginIter();
        it != mat->animLinkList.GetEndIter(); ++it) {
        if(!it->disable) {
            lyt::AnimTransform* anim = it->animTrans;
            u32 idx = it->idx;
            const lyt::res::AnimationBlock* res = anim->resource;
            u32 animOffsets = ut::ConvertOffsToPtr<u32>(res, res->animOffsetToAnimOffsetsArray)[idx];
            const lyt::res::AnimationContent* animContent = ut::ConvertOffsToPtr<lyt::res::AnimationContent>(res, animOffsets);

            const u32* animInfoOffsets = ut::ConvertOffsToPtr<u32>(animContent, sizeof(*animContent));
            for(int i = 0; i < animContent->infoCount; ++i) {
                const lyt::res::AnimationInfo* animInfo = ut::ConvertOffsToPtr<lyt::res::AnimationInfo>(animContent, animInfoOffsets[i]);
                if(animInfo->kind == lyt::res::ANIMATIONTYPE_RLMC) mat->UnbindAnimation(anim);
            }
        }
        if(mat->animLinkList.GetSize() == 0) break;
    }
}

}//namespace UI
}//namespace Pulsar