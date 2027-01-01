#include <kamek.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceWifi.hpp>
#include <MarioKartWii/UI/Page/Other/Title.hpp>
#include <MarioKartWii/UI/Page/Other/Message.hpp>
#include <MarioKartWii/RKSYS/RKSYSMgr.hpp>
#include <MarioKartWii/RKSYS/LicenseMgr.hpp>
#include <MarioKartWii/GlobalFunctions.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <PulsarSystem.hpp>
#include <Gamemodes/KO/KOMgr.hpp>
#include <Gamemodes/KO/KORaceEndPage.hpp>
#include <Debug/Debug.hpp>
#include <UI/UI.hpp>
#include <MarioKartWii/Kart/KartLink.hpp>
#include <Settings/Settings.hpp>
#include <MarioKartWii/UI/Page/Menu/MainMenu.hpp>
#include <Dolphin/DolphinIOS.hpp>
#include <UI/LauncherButton.hpp>
#include <UI/OnlineModePopup.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>
#include <Network/OnlineMode.hpp>
#include <Update/UpdatePage.hpp>

u16 pulTextBoxBytes = (Pulsar::UI::TextBoxChars::usual + 1) * 2; //0x128, see the BMG size patch below



namespace Pulsar {

namespace UI {
//No ghost saving on RKSYS
kmWrite32(0x8054913C, 0x60000000);
kmWrite32(0x80855f48, 0x48000148);

//BMG size patch (Diamond): how many characters a text box can hold. nw4r::lyt::TextBox's constructor reads that from the box's layout; until
//Beta 178 every box got 147 here, whatever its layout says: 3.8 KB each (26 bytes a character), and a menu has hundreds of them. Since Beta 179:
// - while the pack's own controls load, what they ask for (UI::TextBoxChars, UI.hpp), nothing else changes the variable
// - made for 40 characters or fewer (buttons, names): 64. The game's own texts fit in what their layouts ask for, in every language, and
//   none of the pack's texts in such a box is longer
// - made for more than 147 (the message windows): what the layout asks for, as in the game. With 147 the end of long messages was missing
// - all others, like the line at the bottom of a menu: 147
//r12 and r0 are free there, and so is the condition; r29 is the box in its layout file (0x4c: bytes, with the end of the text)
kmCallDefAsm(0x8007B37C) {
    nofralloc
    lis r12, pulTextBoxBytes@ha
    lhz r0, pulTextBoxBytes@l(r12)
    cmplwi r0, 0x128
    bnelr
    lhz r12, 0x4c(r29)
    cmplwi r12, 0x128
    bgt own
    cmplwi r12, 0x56
    bgelr
    li r0, 0x82
    blr
own:
    mr r0, r12
    blr
}

//A row of the results: 7 boxes made for 148 characters each, for names, times and points. 24 rows are 0.45 MB
static void LoadResultRow(ControlLoader* loader, const char* folder, const char* name, const char* variant, const char** animations) { //CtrlRaceResult::Load
    TextBoxChars chars(40);
    loader->Load(folder, name, variant, animations);
}
kmCall(0x807f4f10, LoadResultRow);

//The race intro's line, "track by author", has a box made for 40 characters; the longest one of the packs takes 60, and a track update can bring a longer one
static void LoadIntroTrackName(ControlLoader* loader, const char* folder, const char* name, const char* variant, const char** animations) { //Pages::RaceIntro::OnInit
    TextBoxChars chars(TextBoxChars::usual - 1);
    loader->Load(folder, name, variant, animations);
}
kmCall(0x808552a8, LoadIntroTrackName);

static PageId AfterWifiResults(PageId id) {
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    const System* system = System::sInstance;

    if (system->IsContext(PULSAR_MODE_KO)) id = system->koMgr->KickPlayersOut(id); //return KO::RaceEndPage with the choice to spectate if the local players are out 
    return id;
}
kmBranch(0x80646754, AfterWifiResults);


//Credit to Kazuki for making the original ASM code, and Brawlbox for porting it to C++
//In place of the game's Mario Kart Channel: the Luminous Launcher's channel, or the Homebrew Channel (UI/LauncherButton.hpp)
static void LaunchChannelButton(SectionMgr* sectionMgr) {
    const SectionId id = sectionMgr->nextSectionId;
    if (id == SECTION_CHANNEL_FROM_MENU || id == SECTION_CHANNEL_FROM_CHECK_RANKINGS || id == SECTION_CHANNEL_FROM_DOWNLOADS) {
        Debug::LaunchLauncherChannel();
        Debug::LaunchSoftware();
    }
    else sectionMgr->LoadSection();
}
kmCall(0x80553a60, LaunchChannelButton);

//On Dolphin, the main menu's Luminous Launcher button (the game's Mario Kart Channel button) has nothing to start, so it isn't shown
//there, and Retro WFC, alone on the bottom row then, moves to its middle; consoles keep the
//game's layout. The Channel frame, which draws the button, is hidden, and the button can't take the cursor: inaccessible for the
//D-pad, and no player may use it, as the pointer skips only such buttons
static void MainMenuOnActivate(Pages::MainMenu* page) {
    page->Pages::MainMenu::OnActivate(); //what the page's vtable held
    OnlineModePopup::OnMainMenuActivate(*page); //the Retro WFC buttons ask first: Retro WFC or Direct Join
    if(!Dolphin::IsEmulator()) {
        LauncherButton::OnMainMenuActivate(*page);
        return;
    }
    page->buttonTitles[3].isHidden = true; //the Channel frame, the button's parent
    PushButton& channel = *page->topMenuChannel;
    channel.isHidden = true;
    channel.manipulator.inaccessible = true;
    channel.SetPlayerBitfield(0); //PushButton::Init, which runs after OnActivate, keeps it
    if(channel.IsSelected()) page->SelectButton(*page->topMenuSingle); //OnActivate picked the button last used

    //the Retro WFC frame, with its buttons (its children), centered under the Single Player and Multiplayer frames
    LayoutUIControl& wifi = page->buttonTitles[2];
    wifi.positionAndscale[0].position.x = (page->buttonTitles[0].positionAndscale[0].position.x
        + page->buttonTitles[1].positionAndscale[0].position.x) / 2.0f;
    wifi.CalcPositions();
}
kmWritePointer(0x808da0d0, MainMenuOnActivate); //Pages::MainMenu's vtable, OnActivate

//the main menu is back in front: the Retro WFC or Direct Join question has closed, if that is what was over it
static void MainMenuOnResume(Pages::MainMenu* page) {
    page->Pages::Menu::OnResume(); //what the page's vtable held
    OnlineModePopup::OnMainMenuResume(*page);
}
kmWritePointer(0x808da0f4, MainMenuOnResume); //Pages::MainMenu's vtable, OnResume

//Every frame of the main menu: once per start of the game it asks whether a newer beta is out, and a window tells the player (Update/UpdatePage). The license page's button
//asks whenever the player wants (Update/LicensePage)
static void MainMenuAfterControlUpdate(Pages::MainMenu* page) { //the game's own does nothing
    if(LauncherButton::OnMainMenuUpdate(*page)) return; //the game is about to end
    Update::UpdatePage::OnMainMenuUpdate(*page);
    OnlineModePopup::OnMainMenuUpdate(*page);
}
kmWritePointer(0x808da0ec, MainMenuAfterControlUpdate); //Pages::MainMenu's vtable, AfterControlUpdate

//Top left message when a race is about to start in a froom
static void FixStartMessageFroom(CtrlRaceWifiStartMessage* startMsg, u32 bmgId, Text::Info* info) {
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    const SectionId id = sectionMgr->curSection->sectionId;
    //an Extended Teams battle plays in the friend VS section (UI/ExtendedTeamSelect/ExtendedTeamBattle.cpp): the game's text for a battle,
    //as its battle sections have it ("Balloon Battle" 1445, "Coin Runners" 1446)
    if (UI::ExtendedTeamManager::IsBattleActivated()) bmgId = Racedata::sInstance->racesScenario.settings.battleType == BATTLE_BALLOON ? 1445 : 1446;
    else if (id == SECTION_P1_WIFI_FRIEND_VS || id == SECTION_P1_WIFI_FRIEND_TEAMVS
        || id == SECTION_P2_WIFI_FRIEND_VS || id == SECTION_P2_WIFI_FRIEND_TEAMVS) {
        const System* system = System::sInstance;
        const u32 raceNumber = sectionMgr->sectionParams->onlineParams.currentRaceNumber + 1;
        bmgId = BMG_GP_RACE;
        if (system->IsContext(PULSAR_MODE_KO)) {
            const KO::Mgr* koMgr = system->koMgr;
            const u32 playerCount = system->nonTTGhostPlayersCount;
            u32 koCount = 0;
            if (playerCount == 2) koCount = 1;
            else if (raceNumber % koMgr->racesPerKO == 0) koCount = koMgr->GetKOCount(playerCount);
            bmgId = BMG_KO_ELIM_START_NONE + koCount;
        }
        info->intToPass[0] = raceNumber;
        info->intToPass[1] = system->netMgr.racesPerGP + 1;
    }
    startMsg->SetMessage(bmgId, info);
}
kmCall(0x807f8b7c, FixStartMessageFroom);

static void DisplayDate(CtrlMenuPressStart* start) {
    start->Load();
    start->SetMessage(BMG_DATE);
}
kmCall(0x8063ac58, DisplayDate);

//Left alone, the title screen plays its video, then the demo race. Without the video on the disc (the Korean one has none) the video's
//page waited for it forever, until A was pressed. Such a disc goes straight to the demo; Reset is what the video's page does when it closes
static bool IsTitleVideoNext(SectionParams& params) {
    TitleParams& title = params.titleParams;
    if(!title.isNextEventTitleTHP) return false;
    if(DVD::ConvertPathToEntryNum("/thp/title/title.thp") >= 0) return true;
    title.Reset();
    return false;
}
kmCall(0x8063b0a8, IsTitleVideoNext); //lbz r0, isNextEventTitleTHP
kmWrite32(0x8063b0ac, 0x2c030000); //cmpwi r0, 0 -> cmpwi r3, 0

static void CustomRoomDenyText(Pages::MessageBoxTransparent* msgBox, u32 bmgId, const Text::Info* info) {
    if (Pulsar::System::sInstance->netMgr.denyType == Network::DENY_TYPE_BAD_PACK) bmgId = BMG_ROOM_DENY;
    msgBox->SetMessageWindowText(bmgId, info);
}
kmCall(0x805dd90c, CustomRoomDenyText);
/*
SectionParams& FavouriteCombo(SectionParams& params) {
    const RKSYS::Mgr* rksysMgr = RKSYS::Mgr::sInstance;
    s32 curLicense = rksysMgr->curLicenseId;
    if (curLicense >= 0) {
        const RKSYS::LicenseMgr& license = rksysMgr->licenses[curLicense];
        CharacterId favChar = license.GetFavouriteCharacter();
        KartId favKart = license.GetFavouriteKart();

        const s32 charWeight = GetCharacterWeightClass(favChar);
        const s32 kartWeight = GetKartWeightClass(favKart);
        if (kartWeight != -1) {
            if (charWeight == -1 || charWeight != kartWeight) {
                switch (kartWeight) {
                case 0:
                    favChar = BABY_DAISY;
                    break;
                case 1:
                    favChar = DAISY;
                    break;
                case 2:
                    favChar = FUNKY_KONG;
                }
            }
            params.characters[0] = favChar;
            params.karts[0] = favKart;
            params.combos[0].selCharacter = favChar;
            params.combos[0].selKart = favKart;
        }
    }

    return params;
}
kmBranch(0x805e4228, FavouriteCombo);*/


void SetDefaultToFavouriteCombo(SectionParams& params, PushButton& button) {
    const RKSYS::Mgr* rksysMgr = RKSYS::Mgr::sInstance;
    const RKSYS::LicenseMgr& LicenseMgr = rksysMgr->licenses[button.buttonId - 1];
    params.ChangeLicense();
    params.characters[0] = LicenseMgr.GetFavouriteCharacter();
    params.karts[0] = LicenseMgr.GetFavouriteKart();
}
kmCall(0x805eb7c4, SetDefaultToFavouriteCombo);


u8 ModifyCheckRankings() {
    register Pages::RaceMenu* ttEnd;
    asm(mr ttEnd, r28;);
    register float animLength;
    asm(fmr animLength, f31;);
    if(Network::IsDirectJoinPicked()) Network::SetOnlineMode(Network::ONLINEMODE_RWFC); //"Go to Retro WFC" is Retro WFC, not Direct Join
    ttEnd->ChangeSectionBySceneChange(SECTION_P1_WIFI, 0, animLength);
    return 0;
    //ttEnd->EndStateAnimated(0, animLength);

}
kmCall(0x8085b4bc, ModifyCheckRankings);
kmPatchExitPoint(ModifyCheckRankings, 0x8085bbe0);

static bool s_hasSavedCameraParams = false;
static CameraParamBin s_savedCameraParams;

CameraParamBin* GetKartParamCamera(u32 weight, u32 screenCount) {
    CameraParamBin* cameraParam = Kart::Link::GetCameraParamBin(weight, screenCount);
    if (cameraParam != nullptr && !s_hasSavedCameraParams) {
        s_savedCameraParams = *cameraParam;
        s_hasSavedCameraParams = true;
    } // Closing brace added here

    MenuSetting2FOV fovChange = static_cast<MenuSetting2FOV>(Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_MENU2, SETTINGMENU2_RADIO_FOV));
    if (fovChange != MENUSETTING2_FOV_DEFAULT) {
        if (fovChange == MENUSETTING2_FOV_169) {
            for (int i = 0; i < 9; ++i) {
                s_savedCameraParams.camerasParam[i][0] = cameraParam->camerasParam[i][1];
                s_savedCameraParams.camerasParam[i][1] = cameraParam->camerasParam[i][1];
                s_savedCameraParams.camerasParam[i][2] = cameraParam->camerasParam[i][3];
                s_savedCameraParams.camerasParam[i][3] = cameraParam->camerasParam[i][3];
            }
        } else if (fovChange == MENUSETTING2_FOV_43) {
            for (int i = 0; i < 9; ++i) {
                s_savedCameraParams.camerasParam[i][0] = cameraParam->camerasParam[i][0];
                s_savedCameraParams.camerasParam[i][1] = cameraParam->camerasParam[i][0];
                s_savedCameraParams.camerasParam[i][2] = cameraParam->camerasParam[i][2];
                s_savedCameraParams.camerasParam[i][3] = cameraParam->camerasParam[i][2];
            }
        }

        return &s_savedCameraParams;
    }

    return cameraParam;
}

kmCall(0x805a20d4, GetKartParamCamera);
}//namespace UI
}//namespace Pulsar