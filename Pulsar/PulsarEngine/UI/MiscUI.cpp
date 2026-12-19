#include <kamek.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceWifi.hpp>
#include <MarioKartWii/UI/Page/Other/Title.hpp>
#include <MarioKartWii/UI/Page/Other/Message.hpp>
#include <MarioKartWii/RKSYS/RKSYSMgr.hpp>
#include <MarioKartWii/RKSYS/LicenseMgr.hpp>
#include <MarioKartWii/GlobalFunctions.hpp>
#include <PulsarSystem.hpp>
#include <Gamemodes/KO/KOMgr.hpp>
#include <Gamemodes/KO/KORaceEndPage.hpp>
#include <Debug/Debug.hpp>
#include <UI/UI.hpp>
#include <MarioKartWii/Kart/KartLink.hpp>
#include <Settings/Settings.hpp>
#include <MarioKartWii/UI/Page/Menu/MainMenu.hpp>
#include <Dolphin/DolphinIOS.hpp>
#include <UI/OnlineModePopup.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamManager.hpp>
#include <Network/OnlineMode.hpp>
#include <Network/UpdateCheck.hpp>

u16 pulTextBoxBytes = (Pulsar::UI::TextBoxChars::usual + 1) * 2; //0x128, see the BMG size patch below



namespace Pulsar {

namespace UI {
//No ghost saving on RKSYS
kmWrite32(0x8054913C, 0x60000000);
kmWrite32(0x80855f48, 0x48000148);

//BMG size patch (Diamond): nw4r::lyt::TextBox's constructor takes the size of its text memory from here and not from its layout (it was
//"li r0, 0x128": 147 characters and the end). The size is a variable since 2026-12-15, so that the pack's own controls with short texts can
//ask for less while they load (UI::TextBoxChars, UI.hpp); nothing else changes it. r12 and r0 are free there, the constructor reloads the rest
kmCallDefAsm(0x8007B37C) {
    nofralloc
    lis r12, pulTextBoxBytes@ha
    lhz r0, pulTextBoxBytes@l(r12)
    blr
}

static PageId AfterWifiResults(PageId id) {
    const SectionMgr* sectionMgr = SectionMgr::sInstance;
    const System* system = System::sInstance;

    if (system->IsContext(PULSAR_MODE_KO)) id = system->koMgr->KickPlayersOut(id); //return KO::RaceEndPage with the choice to spectate if the local players are out 
    return id;
}
kmBranch(0x80646754, AfterWifiResults);


//Credit to Kazuki for making the original ASM code, and Brawlbox for porting it to C++
static void LaunchRiivolutionButton(SectionMgr* sectionMgr) {
    const SectionId id = sectionMgr->nextSectionId;
    if (id == SECTION_CHANNEL_FROM_MENU || id == SECTION_CHANNEL_FROM_CHECK_RANKINGS || id == SECTION_CHANNEL_FROM_DOWNLOADS) Debug::LaunchSoftware();
    else sectionMgr->LoadSection();
}
kmCall(0x80553a60, LaunchRiivolutionButton);

//On Dolphin, the main menu's Homebrew Channel button (the game's Mario Kart Channel button) would only restart the game (see
//Debug::LaunchSoftware), so it isn't shown there, and Retro WFC, alone on the bottom row then, moves to its middle; consoles keep the
//game's layout. The Channel frame, which draws the button, is hidden, and the button can't take the cursor: inaccessible for the
//D-pad, and no player may use it, as the pointer skips only such buttons
static void MainMenuOnActivate(Pages::MainMenu* page) {
    page->Pages::MainMenu::OnActivate(); //what the page's vtable held
    OnlineModePopup::OnMainMenuActivate(*page); //the Retro WFC buttons ask first: Retro WFC or Direct Join
    if(!Dolphin::IsEmulator()) return;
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

//Every frame of the main menu. Once per start of the game it asks which beta is the newest, in the background, and tells the player when that
//is a newer one than theirs (Network/UpdateCheck): in the game's large window, which A closes. Not while a button's click or another page is
//already taking the menu away: then it comes when the main menu is back
static void MainMenuAfterControlUpdate(Pages::MainMenu* page) { //the game's own does nothing
    typedef Network::UpdateCheck UpdateCheck;
    UpdateCheck::Update();
    if(!UpdateCheck::HasNews() || page->currentState != STATE_ACTIVE || page->updateState || page->curStateDuration < 30 || !ExpSection::IsTopLayer(*page)) return;
    Pages::MessageBoxTransparent* window = SectionMgr::sInstance->curSection->Get<Pages::MessageBoxTransparent>();
    if(window == nullptr) return;
    wchar_t name[UpdateCheck::nameMax + 1], ownName[UpdateCheck::nameMax + 1], text[UpdateCheck::textMax + 1];
    UpdateCheck::TakeNews(name, ownName, text);
    Text::Info info;
    info.strings[0] = name;
    info.strings[1] = ownName;
    info.strings[2] = text;
    window->Reset();
    window->SetMessageWindowText(BMG_NEW_BETA, &info);
    page->AddPageLayer(PAGE_MESSAGE_BOX_TRANSPARENT, 0);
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
            else if (raceNumber % koMgr->racesPerKO == 0) {
                const u32 koPerRace = koMgr->koPerRace;
                if (playerCount - koPerRace > 1) koCount = koPerRace; //eliminating the setting's amount of players, does not lead in a potential final
                else koCount = playerCount - (1 + koMgr->alwaysFinal); //check if the setting is on, if it is, leave 2 players, otherwise, leave 1 player/the ko count is the complement
            }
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