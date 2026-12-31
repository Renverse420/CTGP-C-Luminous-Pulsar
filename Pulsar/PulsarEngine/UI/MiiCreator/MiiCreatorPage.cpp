#include <kamek.hpp>
#include <core/System/SystemManager.hpp>
#include <core/egg/DVD/DvdRipper.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <core/nw4r/lyt/Pane.hpp>
#include <core/nw4r/snd.hpp>
#include <core/rvl/DVD/DVD.hpp>
#include <core/rvl/PAD.hpp>
#include <core/rvl/WPAD.hpp>
#include <MarioKartWii/Archive/ArchiveMgr.hpp>
#include <MarioKartWii/Audio/SinglePlayer.hpp>
#include <MarioKartWii/Mii/MiiManager.hpp>
#include <MarioKartWii/RKSYS/RKSYSMgr.hpp>
#include <MarioKartWii/Scene/GameScene.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <PulsarSystem.hpp>
#include <Dolphin/DolphinIOS.hpp>
#include <UI/EventTable/EventTable.hpp>
#include <UI/EventTable/KeyboardPage.hpp>
#include <UI/ExtendedTeamSelect/TeamColorList.hpp>
#include <UI/MiiCreator/MiiCreatorPage.hpp>
#include <UI/MiiCreator/MiiList.hpp>

//small rather than fast: the code counts against what the mod may take at startup; none of this is time critical
#pragma optimize_for_size on

namespace Pulsar {
namespace UI {

using namespace MiiParts;

static const char iconsFile[] = "/Binaries/MiiCreator.pul";
static const char keyFile[] = "button/ctrl/MiiSelectMii.brctr";
static const u32 iconSide = 64;

//---------------- what each tab has ----------------

//the Mii Channel's order: what looks alike is together (from https://github.com/Stewared/MiiJS, ISC license)
static const u8 hairOrder[72] = {
    33, 40, 51, 44, 39, 70, 45, 49, 59, 56, 68, 31, 32, 47, 37, 48, 66, 52, 58, 50, 55, 64, 60, 62, 43, 38, 42, 23, 67, 54, 36, 41, 65, 30, 57, 34,
    12, 13, 69, 26, 4, 25, 1, 19, 5, 8, 27, 7, 14, 3, 22, 10, 6, 20, 11, 63, 17, 35, 21, 0, 61, 16, 46, 9, 18, 2, 28, 53, 71, 24, 15, 29
};
static const u8 browOrder[24] = { 6, 0, 12, 1, 9, 19, 7, 21, 8, 17, 5, 4, 11, 10, 2, 3, 14, 20, 15, 13, 22, 18, 16, 23 };
static const u8 eyeOrder[48] = {
    2, 4, 0, 8, 39, 17, 1, 26, 16, 15, 27, 20, 33, 11, 19, 32, 9, 12, 23, 34, 21, 25, 40, 35, 5, 41, 13, 36, 37, 6, 24, 30, 31, 18, 28, 46, 7, 44, 38, 42, 45, 29, 3, 43, 22, 10, 14, 47
};
static const u8 noseOrder[12] = { 1, 10, 2, 3, 6, 0, 5, 4, 8, 9, 7, 11 };
static const u8 mouthOrder[24] = { 23, 1, 18, 21, 22, 5, 0, 8, 10, 16, 6, 13, 7, 9, 2, 11, 3, 4, 15, 17, 20, 19, 14, 12 };

//what the library draws them with (RFL_Model.c, RFLi_Config.h)
static const u8 skinColors[6][3] = { { 240, 216, 196 }, { 255, 188, 128 }, { 216, 136, 80 }, { 255, 176, 144 }, { 152, 80, 48 }, { 82, 46, 28 } };
static const u8 hairColors[8][3] = { { 30, 26, 24 }, { 56, 32, 21 }, { 85, 38, 23 }, { 112, 64, 36 }, { 114, 114, 120 }, { 73, 54, 26 }, { 122, 89, 40 }, { 193, 159, 100 } };
static const u8 eyeColors[6][3] = { { 0, 0, 0 }, { 124, 128, 128 }, { 112, 80, 64 }, { 112, 110, 64 }, { 88, 104, 184 }, { 72, 128, 104 } };
static const u8 mouthColors[3][3] = { { 190, 78, 38 }, { 216, 48, 40 }, { 207, 68, 71 } };
static const u8 glassesColors[6][3] = { { 16, 16, 16 }, { 96, 56, 16 }, { 152, 24, 16 }, { 32, 48, 96 }, { 144, 88, 0 }, { 96, 88, 80 } };
static const u8 favoriteColors[12][3] = {
    { 184, 64, 48 }, { 240, 120, 40 }, { 248, 216, 32 }, { 128, 200, 40 }, { 0, 116, 40 }, { 32, 72, 152 }, { 64, 160, 216 }, { 232, 96, 120 }, { 112, 44, 168 }, { 72, 56, 24 }, { 224, 224, 224 }, { 24, 24, 20 }
};

struct MiiCreator::TabInfo {
    MiiView view; //of the grid's pictures
    const u8* order;
    u8 choices;
    MiiParts::Value value;
    MiiParts::Value color;
    const u8 (*colors)[3];
    Adjust adjusts[adjustCount]; //two in a row; step 0: none
};

static const MiiView portraitView = { 0.0f, -2.0f, 72.0f, 0.0f };
static const MiiView featureView = { 0.0f, -8.0f, 44.0f, 0.0f }; //of the face's second page

#define UP_AND_DOWN(value) { value, -1, ICON_UP, BMG_MIICREATOR_HIGHER }, { value, 1, ICON_DOWN, BMG_MIICREATOR_LOWER }
#define SMALLER_AND_BIGGER(value) { value, -1, ICON_SMALLER, BMG_MIICREATOR_SMALLER }, { value, 1, ICON_BIGGER, BMG_MIICREATOR_BIGGER }
#define CLOSER_AND_APART(value) { value, -1, ICON_CLOSER, BMG_MIICREATOR_CLOSER }, { value, 1, ICON_APART, BMG_MIICREATOR_APART }
#define TURN(value) { value, -1, ICON_TURN_LEFT, BMG_MIICREATOR_TURN }, { value, 1, ICON_TURN_RIGHT, BMG_MIICREATOR_TURN }
#define NOTHING { VALUE_COUNT, 0, 0, 0 }, { VALUE_COUNT, 0, 0, 0 }

const MiiCreator::TabInfo MiiCreator::tabInfos[TAB_COUNT] = {
    { { 0.0f, -3.0f, 66.0f, 0.0f }, nullptr, 8, FACE_TYPE, FACE_COLOR, skinColors, { NOTHING, NOTHING, NOTHING, NOTHING } },
    { { 0.0f, -1.0f, 70.0f, 0.0f }, hairOrder, 72, HAIR_TYPE, HAIR_COLOR, hairColors, { { HAIR_FLIP, 1, ICON_FLIP, BMG_MIICREATOR_FLIP }, { VALUE_COUNT, 0, 0, 0 }, NOTHING, NOTHING, NOTHING } },
    { { 0.0f, -3.0f, 30.0f, 0.0f }, browOrder, 24, BROW_TYPE, BROW_COLOR, hairColors, { UP_AND_DOWN(BROW_Y), CLOSER_AND_APART(BROW_X), SMALLER_AND_BIGGER(BROW_SIZE), TURN(BROW_ROTATION) } },
    { { 0.0f, -5.0f, 30.0f, 0.0f }, eyeOrder, 48, EYE_TYPE, EYE_COLOR, eyeColors, { UP_AND_DOWN(EYE_Y), CLOSER_AND_APART(EYE_X), SMALLER_AND_BIGGER(EYE_SIZE), TURN(EYE_ROTATION) } },
    { { 0.0f, -10.0f, 26.0f, 0.0f }, noseOrder, 12, NOSE_TYPE, VALUE_COUNT, nullptr, { UP_AND_DOWN(NOSE_Y), SMALLER_AND_BIGGER(NOSE_SIZE), NOTHING, NOTHING } },
    { { 0.0f, -18.0f, 28.0f, 0.0f }, mouthOrder, 24, MOUTH_TYPE, MOUTH_COLOR, mouthColors, { UP_AND_DOWN(MOUTH_Y), SMALLER_AND_BIGGER(MOUTH_SIZE), NOTHING, NOTHING } },
    { { 0.0f, -17.0f, 36.0f, 0.0f }, nullptr, 8, MUSTACHE_TYPE, BEARD_COLOR, hairColors, { UP_AND_DOWN(MUSTACHE_Y), SMALLER_AND_BIGGER(MUSTACHE_SIZE), NOTHING, NOTHING } },
    { { 0.0f, -6.0f, 42.0f, 0.0f }, nullptr, 9, GLASSES_TYPE, GLASSES_COLOR, glassesColors, { UP_AND_DOWN(GLASSES_Y), SMALLER_AND_BIGGER(GLASSES_SIZE), NOTHING, NOTHING } },
    { { 0.0f, -8.0f, 48.0f, 0.0f }, nullptr, 2, MOLE_TYPE, VALUE_COUNT, nullptr, { UP_AND_DOWN(MOLE_Y), { MOLE_X, -1, ICON_LEFT, BMG_MIICREATOR_LEFT }, { MOLE_X, 1, ICON_RIGHT, BMG_MIICREATOR_RIGHT }, SMALLER_AND_BIGGER(MOLE_SIZE), NOTHING } },
    { { 0.0f, 0.0f, 76.0f, 0.0f }, nullptr, 2, SEX, FAVORITE_COLOR, favoriteColors,
        { { HEIGHT, 4, ICON_TALLER, BMG_MIICREATOR_TALLER }, { HEIGHT, -4, ICON_SHORTER, BMG_MIICREATOR_SHORTER }, { BUILD, -4, ICON_THINNER, BMG_MIICREATOR_THINNER }, { BUILD, 4, ICON_HEAVIER, BMG_MIICREATOR_HEAVIER }, NOTHING, NOTHING } }
};

//---------------- places ----------------

static bool IsWideScreen() { return SystemManager::sInstance->isWideScreen == 1; }

struct Places { //on the screen's own scale: 608 wide in 4:3, 832 in 16:9
    float portraitX, portraitY, portraitSize;
    float nameY, buttonY; //under it
    float nameHeight;
    float firstTabX, tabY, tabPitch, tabSize;
    float firstCellX, firstCellY, cellPitchX, cellPitchY, cellSize;
    float arrowSize;
    float infoY, colorY, colorPitch, colorSize;
    float adjustX, adjustY, adjustPitchX, adjustPitchY, adjustSize;
    float windowX, windowY, windowScale, answerY, answerWidth;
};
static const Places wide = {
    -288.0f, 62.0f, 196.0f, -62.0f, -106.0f, 38.0f,
    -124.0f, 143.0f, 55.0f, 50.0f,
    -72.0f, 85.0f, 72.0f, 68.0f, 68.0f, 44.0f,
    -108.0f, -141.0f, 44.0f, 40.0f,
    276.0f, 85.0f, 58.0f, 52.0f, 50.0f,
    120.0f, 40.0f, 0.86f, -98.0f, 220.0f
};
static const Places narrow = {
    -210.0f, 82.0f, 156.0f, -18.0f, -58.0f, 36.0f,
    -108.0f, 146.0f, 43.0f, 40.0f,
    -63.0f, 94.0f, 60.0f, 60.0f, 58.0f, 32.0f,
    -85.0f, -119.0f, 35.0f, 33.0f,
    217.0f, 94.0f, 47.0f, 47.0f, 44.0f,
    85.0f, 40.0f, 0.68f, -80.0f, 170.0f
};
static const Places& GetPlaces() { return IsWideScreen() ? wide : narrow; }

static const float layoutSide = 75.0f; //of the Mii select page's button
static const float freeScale = 0.92f; //of a picture without the cursor
static const float textFontX = 21.4f;
static const float textFontY = 26.0f;
static const float keyFreeScale = 0.9f; //the text keys' (Keyboard)

MiiCreator::Place MiiCreator::GetPlace(u32 key) const {
    const Places& p = GetPlaces();
    Place place = { 0.0f, 0.0f, 0.0f, 0.0f };
    if(key < KEY_CELL) {
        place.x = p.firstTabX + p.tabPitch * (key - KEY_TAB);
        place.y = p.tabY;
        place.width = place.height = p.tabSize;
    }
    else if(key < KEY_COLOR) {
        place.x = p.firstCellX + p.cellPitchX * ((key - KEY_CELL) % 4);
        place.y = p.firstCellY - p.cellPitchY * ((key - KEY_CELL) / 4);
        place.width = place.height = p.cellSize;
    }
    else if(key < KEY_ADJUST) {
        place.x = p.firstTabX + p.colorPitch * (key - KEY_COLOR);
        place.y = p.colorY;
        place.width = place.height = p.colorSize;
    }
    else if(key < KEY_PREV) {
        place.x = p.adjustX + p.adjustPitchX * ((key - KEY_ADJUST) % 2);
        place.y = p.adjustY - p.adjustPitchY * ((key - KEY_ADJUST) / 2);
        place.width = place.height = p.adjustSize;
    }
    else if(key <= KEY_NEXT) {
        const float distance = (p.cellSize + p.arrowSize) / 2.0f;
        place.x = key == KEY_PREV ? p.firstCellX - distance : p.firstCellX + p.cellPitchX * 3.0f + distance;
        place.y = p.firstCellY - p.cellPitchY;
        place.width = place.height = p.arrowSize;
    }
    else if(key == KEY_NAME) {
        place.x = p.portraitX;
        place.y = p.nameY;
        place.width = p.portraitSize;
        place.height = p.nameHeight;
    }
    else if(key <= KEY_SAVE) {
        place.x = p.portraitX + (key == KEY_RANDOM ? -0.25f : 0.25f) * p.portraitSize;
        place.y = p.buttonY;
        place.width = p.portraitSize / 2.0f;
        place.height = p.nameHeight;
    }
    else if(key < KEY_COUNT) {
        place.x = p.windowX + (key == KEY_ANSWER ? -0.5f : 0.5f) * (p.answerWidth + 8.0f);
        if(!this->isShown[KEY_ANSWER + 1]) place.x = p.windowX;
        place.y = p.answerY;
        place.width = p.answerWidth;
        place.height = 50.0f;
    }
    else { //Back
        place.x = IsWideScreen() ? -290.0f : -212.0f;
        place.y = -182.0f;
        place.width = 120.0f;
        place.height = 30.0f;
    }
    return place;
}

//---------------- the controls ----------------

static nw4r::lyt::Material* GetMaterial(LayoutUIControl& control, const char* name) {
    nw4r::lyt::Pane* pane = control.layout.GetPaneByName(name);
    return pane != nullptr ? pane->GetMaterial() : static_cast<nw4r::lyt::Material*>(nullptr);
}

static void HidePane(LayoutUIControl& control, const char* name) {
    nw4r::lyt::Pane* pane = control.layout.GetPaneByName(name);
    if(pane != nullptr) pane->flag &= ~1; //not drawn
}

static void SetColor(GX::ColorS10& color, const u8* rgb) {
    color.r = rgb[0];
    color.g = rgb[1];
    color.b = rgb[2];
}

static void SetColors(nw4r::lyt::Material* material, const u8* dark, const u8* light) { //what a picture's black and its white become
    if(material == nullptr) return;
    SetColor(material->tevColours[0], dark);
    SetColor(material->tevColours[1], light);
}

//The colors behind the Miis, for the moonlit menus and for light ones: CTGP Classic's, or a player's own MenuOther.szs
struct Look {
    u8 picture[3]; //of the grid
    u8 chosen[3]; //the one the Mii has
    u8 backdrop[2][3]; //of the large one: its edge and its middle
};
static const Look moonlit = { { 120, 146, 190 }, { 255, 190, 60 }, { { 14, 24, 54 }, { 150, 182, 236 } } };
static const Look light = { { 204, 207, 214 }, { 255, 168, 40 }, { { 128, 132, 142 }, { 248, 249, 252 } } };
static const u8 black[3] = { 0, 0, 0 };
static const u8 white[3] = { 255, 255, 255 };
static const u8 dimmed[3] = { 130, 130, 130 };

//the game's animations find panes and materials by their names: these are the page's own from now on
static void TakePane(nw4r::lyt::Pane* pane) {
    if(pane == nullptr) return;
    pane->UnbindAllAnimation(false);
    pane->name[0] = 'x';
}

static void TakeMaterial(nw4r::lyt::Material* material) {
    if(material == nullptr) return;
    material->UnbindAllAnimation();
    material->name[0] = 'x';
}

static void PlaceControl(LayoutUIControl& control, float x, float y, float scale) {
    PositionAndScale& place = control.positionAndscale[0];
    place.position.x = IsWideScreen() ? x * (608.0f / 832.0f) : x; //16:9 spreads the controls' places, not the controls
    place.position.y = y;
    place.position.z = 0.0f;
    place.scale.x = scale;
    place.scale.z = scale;
    control.CalcPositions();
}

static const char* const picturePanes[] = { "chara", "chara_light_02" };

//A picture button: the Mii select page's, with the picture in its middle and without the animations that make it a third larger under the cursor: here the next ones are too near (BeforeControlUpdate)
static void LoadPictureKey(PushButton& key, u32 players, float side) {
    key.Load(UI::buttonFolder, "MiiSelectMii", "ButtonMii0", players, 0, false);
    TakePane(key.layout.GetPaneByName("pause_w_null"));
    TakeMaterial(GetMaterial(key, "color_base"));
    key.color_base = nullptr; //the game gives it the player's color, every frame
    TakeMaterial(GetMaterial(key, "chara"));
    for(u32 i = 0; i < sizeof(picturePanes) / sizeof(picturePanes[0]); ++i) {
        nw4r::lyt::Pane* pane = key.layout.GetPaneByName(picturePanes[i]);
        if(pane == nullptr) continue;
        pane->origin = 4; //its middle, not its lower edge
        pane->trans.x = pane->trans.y = 0.0f;
        pane->scale.x = pane->scale.z = side / 50.0f; //its animation keeps it 50 wide
        pane->size.x = pane->size.z = 50.0f;
    }
    HidePane(key, "chara_shadow");
    HidePane(key, "chara_light_01"); //the light that starts at three times the size
    HidePane(key, "chara_c_down");
}

bool MiiCreator::HasFiles() {
    return DVD::ConvertPathToEntryNum(iconsFile) >= 0 && GetCustomMsg(BMG_MIICREATOR_TAB_HINT_WIIMOTE) != nullptr && ArchiveMgr::sInstance->GetFile(ARCHIVE_HOLDER_UI, keyFile) != nullptr
        && ArchiveMgr::sInstance->GetFile(ARCHIVE_HOLDER_UI, "button/ctrl/NumberPadKeyboard.brctr") != nullptr && ArchiveMgr::sInstance->GetFile(ARCHIVE_HOLDER_UI, "control/ctrl/TeamMii.brctr") != nullptr;
}

MiiCreator::MiiCreator() : icons(nullptr), look(nullptr), isLightSoft(false), toDraw(0), drawing(-1), keyBefore(0), view(VIEW_START), tab(TAB_FACE), isNew(true), isOnKeyboard(false), isSaveWanted(false), isBackToMii(false), isClosing(false), isReloadWanted(false), isTabHelp(false), lastHelp(0) {
    externControlCount = KEY_COUNT;
    internControlCount = 4;
    hasBackButton = true;
    extraControlNumber = 0;
    extraControlype = 0; //no models (Menu::OnInit)
    curMovieCount = 0; //no movies (Menu::OnActivate)
    controlSources = 2; //the title and the bottom bar
    titleBmg = BMG_MIICREATOR_TITLE;
    nextPageId = PAGE_NONE;
    prevPageId = PAGE_NONE;
    nextSection = SECTION_NONE;
    movieStartFrame = -1;
    isLocked = false;
    activePlayerBitfield = 1;
    controlCount = 0;
    memset(&this->mii, 0, sizeof(this->mii));
    memset(&this->before, 0, sizeof(this->before));
    memset(this->pages, 0, sizeof(this->pages));
    memset(this->isShown, 0, sizeof(this->isShown));

    onButtonClickHandler.subject = this;
    onButtonClickHandler.ptmf = &MiiCreator::OnKeyClick;
    onButtonSelectHandler.subject = this;
    onButtonSelectHandler.ptmf = &MiiCreator::OnButtonSelect;
    onButtonDeselectHandler.subject = this;
    onButtonDeselectHandler.ptmf = &MiiCreator::OnButtonDeselect;
    onBackPressHandler.subject = this;
    onBackPressHandler.ptmf = &MiiCreator::OnBackPress;
    onBackButtonClickHandler.subject = this;
    onBackButtonClickHandler.ptmf = &MiiCreator::OnBackButtonClick;
    onHandledPressHandler.subject = this;
    onHandledPressHandler.ptmf = &MiiCreator::OnHandledPress;
    onNameHandler.subject = this;
    onNameHandler.ptmf = &MiiCreator::OnName;

    this->controlsManipulatorManager.Init(1, false);
    this->SetManipulatorManager(this->controlsManipulatorManager);
    this->controlsManipulatorManager.SetGlobalHandler(BACK_PRESS, this->onBackPressHandler, false, false);
    for(int action = UP_PRESS; action <= RIGHT_PRESS; ++action) { //with a handler for them, the game doesn't move the cursor itself
        this->controlsManipulatorManager.SetGlobalHandler(static_cast<Action>(action), this->onHandledPressHandler, false, false);
    }
}

void MiiCreator::OnInit() {
    EGG::Heap* heap = GameScene::GetCurrent()->structsHeaps.heaps[1]; //MEM2 has more than 10 MB free here
    if(Dolphin::IsEmulator()) MiiList::SetBuffer(EGG::Heap::alloc<RFL::Database>(sizeof(RFL::Database), 0x20, heap));
    this->icons = EGG::DvdRipper::LoadToMainRAM(iconsFile, nullptr, heap, EGG::DvdRipper::ALLOC_FROM_HEAD, 0, nullptr, nullptr);
    this->heads.Init(1 + cellCount, 0, nullptr); //without pictures of its own
    this->pictures[0].Init(heap, 256, GX::GX_TF_RGBA8);
    for(u32 i = 0; i < cellCount; ++i) this->pictures[1 + i].Init(heap, 96, GX::GX_TF_RGB5A3);
    MenuInteractable::OnInit();
    //the moonlit look's own color of the Mii select page's buttons; it is black in the game's and in Classic's
    const nw4r::lyt::Material* face = GetMaterial(this->keys[KEY_PREV], "color_base");
    this->look = face != nullptr && face->tevColours[1].b == 0 ? &light : &moonlit;
    SetColors(GetMaterial(this->portrait, "chara_shadow"), this->look->backdrop[0], this->look->backdrop[1]);
}

UIControl* MiiCreator::CreateExternalControl(u32 id) {
    PushButton& key = this->keys[id];
    this->AddControl(this->controlCount++, key, 0);
    const Place place = this->GetPlace(id);
    if(id >= KEY_NAME) {
        TextBoxChars chars(24);
        key.Load(UI::buttonFolder, "NumberPadKeyboard", "Key1", this->activePlayerBitfield, 0, false);
        Keyboard::ShapeKey(key, (place.width - 4.0f) / keyFreeScale, (place.height - 4.0f) / keyFreeScale, place.width, place.height, textFontX, textFontY);
        PlaceControl(key, place.x, place.y, 1.0f);
        if(id == KEY_RANDOM) key.SetMessage(BMG_MIICREATOR_RANDOM);
        else if(id == KEY_SAVE) key.SetMessage(BMG_MIICREATOR_SAVE);
        return &key;
    }
    const bool isCell = id >= KEY_CELL && id < KEY_COLOR;
    LoadPictureKey(key, this->activePlayerBitfield, isCell ? 60.0f : 68.0f); //a frame of its color around each of the grid's
    PlaceControl(key, place.x, place.y, place.width / layoutSide);
    if(id < KEY_CELL) this->SetKeyIcon(id, id - KEY_TAB);
    else if(id == KEY_PREV) this->SetKeyIcon(id, ICON_PREV);
    else if(id == KEY_NEXT) this->SetKeyIcon(id, ICON_NEXT);
    else if(id >= KEY_COLOR && id < KEY_ADJUST) this->SetKeyIcon(id, ICON_RING);
    if(id >= KEY_CELL && id < KEY_ADJUST) { //all of the color
        nw4r::lyt::Pane* face = key.layout.GetPaneByName("color_base");
        if(face != nullptr) for(u32 i = 0; i < 4; ++i) face->SetVtxColor(i, 0xFFFFFFFF);
    }
    SetColors(GetMaterial(key, "chara"), black, white);
    return &key;
}

UIControl* MiiCreator::CreateControl(u32 id) {
    static const char* noAnimations[] = { nullptr, nullptr, nullptr, nullptr };
    const Places& p = GetPlaces();
    if(id == 0) { //a key that isn't one
        TextBoxChars chars(2);
        this->AddControl(this->controlCount++, this->frame, 0);
        ControlLoader loader(&this->frame);
        loader.Load(UI::buttonFolder, "NumberPadKeyboard", "Key1", noAnimations);
        Keyboard::ShapeKey(this->frame, p.portraitSize, p.portraitSize, 0.0f, 0.0f, textFontX, textFontY);
        PlaceControl(this->frame, p.portraitX, p.portraitY, 1.0f);
        nw4r::lyt::Pane* whole = this->frame.layout.GetPaneByName("pause_w_null");
        if(whole != nullptr) whole->scale.x = whole->scale.z = 1.0f;
        this->frame.SetPaneVisibility("color_down", false);
        HidePane(this->frame, "hight_light_00"); //the light on its upper half
        this->frame.ResetMsg();
        this->frame.drawPriority = -2.0f;
        return &this->frame;
    }
    if(id == 1) {
        this->AddControl(this->controlCount++, this->portrait, 0);
        ControlLoader loader(&this->portrait);
        loader.Load(UI::controlFolder, "TeamMii", "Mii0", noAnimations);
        HidePane(this->portrait, "border");
        HidePane(this->portrait, "bg"); //it repeats its picture
        this->SetIcon(this->portrait, "chara_shadow", ICON_BACKDROP);
        nw4r::lyt::Pane* back = this->portrait.layout.GetPaneByName("chara_shadow");
        if(back != nullptr) {
            back->trans.x = 0.0f;
            back->scale.x = back->scale.z = 1.5f;
            back->size.x = back->size.z = 50.0f;
        }
        nw4r::lyt::Pane* face = this->portrait.layout.GetPaneByName("chara");
        if(face != nullptr) face->trans.x = 0.0f;
        PlaceControl(this->portrait, p.portraitX, p.portraitY, p.portraitSize * 0.96f / layoutSide);
        this->pictures[0].ShowOn(this->portrait, picturePanes, 1);
        this->portrait.drawPriority = -1.0f;
        return &this->portrait;
    }
    if(id == 2) {
        TextBoxChars chars(48);
        this->AddControl(this->controlCount++, this->info, 0);
        ControlLoader loader(&this->info);
        loader.Load(UI::controlFolder, "MiiSelectName", "MiiSelectName", noAnimations);
        PlaceControl(this->info, p.firstCellX + p.cellPitchX * 1.5f, p.infoY, IsWideScreen() ? 0.8f : 0.7f);
        return &this->info;
    }
    if(id == 3) {
        this->AddControl(this->controlCount++, this->window, 0);
        ControlLoader loader(&this->window);
        loader.Load("message_window", "MessageWindowHalf", "MessageWindowHalfPopup", nullptr);
        PlaceControl(this->window, p.windowX, p.windowY, p.windowScale);
        return &this->window;
    }
    return nullptr;
}

void MiiCreator::SetButtonHandlers(PushButton& button) {
    if(button.buttonId == -100) button.SetOnClickHandler(this->onBackButtonClickHandler, 0); //Menu's back button
    else button.SetOnClickHandler(this->onButtonClickHandler, 0);
    button.SetOnSelectHandler(this->onButtonSelectHandler);
    button.SetOnDeselectHandler(this->onButtonDeselectHandler);
}

void MiiCreator::SetIcon(LayoutUIControl& control, const char* pane, u32 icon) {
    nw4r::lyt::Material* material = GetMaterial(control, pane);
    if(this->icons != nullptr && material != nullptr) material->GetTexMapAry()->ReplaceImage(static_cast<TPLPalettePtr>(this->icons), icon);
}

void MiiCreator::SetKeyIcon(u32 key, u32 icon) {
    for(u32 i = 0; i < sizeof(picturePanes) / sizeof(picturePanes[0]); ++i) this->SetIcon(this->keys[key], picturePanes[i], icon);
}

void MiiCreator::SetShown(u32 key, bool isShown) {
    this->isShown[key] = isShown;
    this->keys[key].isHidden = !isShown;
    TeamColorList::SetReachable(this->keys[key], isShown); //the pointer finds hidden ones, too
}

//---------------- what it shows ----------------

static void SetBar(LayoutUIControl& bar, u32 bmgId, const Text::Info* info) {
    bar.isHidden = bmgId == 0;
    if(bmgId == 0) return;
    bar.SetTextBoxMessage("mii_name", bmgId, info);
    bar.SetTextBoxMessage("shadow", bmgId, info);
}

void MiiCreator::ShowView(View view) {
    this->view = view;
    const bool isEditing = view == VIEW_EDIT;
    for(u32 i = 0; i < KEY_COUNT; ++i) this->SetShown(i, isEditing && (i < KEY_CELL || (i >= KEY_NAME && i < KEY_ANSWER)));
    this->window.isHidden = isEditing;
    this->backButton.isHidden = view == VIEW_SAVING;
    TeamColorList::SetReachable(this->backButton, view != VIEW_SAVING);
    if(isEditing) {
        this->ShowName();
        this->ShowTab(this->tab, this->pages[this->tab]);
    }
    else {
        SetBar(this->info, 0, nullptr);
        this->bottomText->SetMessage(0);
    }
    this->lastHelp = 0;
}

void MiiCreator::ShowNote(u32 bmgId, bool isBackToMii, const Text::Info* info) {
    this->isBackToMii = isBackToMii;
    this->ShowView(VIEW_NOTE);
    this->ShowQuestion(bmgId, BMG_MIICREATOR_OK, 0, info);
}

void MiiCreator::ShowQuestion(u32 bmgId, u32 firstBmg, u32 secondBmg, const Text::Info* info) {
    this->window.SetMessage(bmgId, info);
    const u32 answers[2] = { firstBmg, secondBmg };
    for(u32 i = 0; i < 2; ++i) this->SetShown(KEY_ANSWER + i, answers[i] != 0);
    for(u32 i = 0; i < 2; ++i) {
        if(answers[i] == 0) continue;
        this->keys[KEY_ANSWER + i].SetMessage(answers[i]);
        const Place place = this->GetPlace(KEY_ANSWER + i);
        PlaceControl(this->keys[KEY_ANSWER + i], place.x, place.y, 1.0f);
    }
    if(firstBmg != 0) this->SelectKey(KEY_ANSWER);
}

u32 MiiCreator::GetPageCount() const {
    if(this->tab == TAB_FACE) return 2; //its shapes, and what it has on it
    return (tabInfos[this->tab].choices + cellCount - 1) / cellCount;
}

u32 MiiCreator::GetChosenPage(Tab tab) const {
    const TabInfo& info = tabInfos[tab];
    if(info.order == nullptr) return 0;
    const u32 number = Get(this->mii, info.value);
    for(u32 i = 0; i < info.choices; ++i) if(info.order[i] == number) return i / cellCount;
    return 0;
}

void MiiCreator::SelectChosen() {
    for(u32 i = 0; i < cellCount; ++i) {
        Choice choice;
        if(!this->GetChoice(i, choice) || Get(this->mii, choice.value) != choice.number) continue;
        this->SelectKey(KEY_CELL + i);
        return;
    }
    this->SelectKey(KEY_CELL);
}

bool MiiCreator::GetChoice(u32 cell, Choice& choice) const {
    const TabInfo& info = tabInfos[this->tab];
    const u32 page = this->pages[this->tab];
    const u32 idx = page * cellCount + cell;
    choice.value = info.value;
    choice.number = idx;
    if(this->tab == TAB_FACE && page == 1) {
        choice.value = FACE_FEATURE;
        choice.number = cell;
        return true;
    }
    if(idx >= info.choices) return false;
    if(info.order != nullptr) choice.number = info.order[idx];
    else if(this->tab == TAB_BEARD && idx >= 4) { //the second row
        choice.value = BEARD_TYPE;
        choice.number = idx - 4;
    }
    return true;
}

void MiiCreator::ShowTab(Tab tab, u32 page) {
    const bool isOther = tab != this->tab || page != this->pages[tab];
    this->tab = tab;
    this->pages[tab] = page;
    const TabInfo& info = tabInfos[tab];
    const u32 pageCount = this->GetPageCount();
    this->StopPictures();
    this->toDraw &= 1; //the large one
    for(u32 i = 0; i < cellCount; ++i) {
        Choice choice;
        const bool isShown = this->GetChoice(i, choice);
        const u32 key = KEY_CELL + i;
        this->SetShown(key, isShown);
        if(!isShown) continue;
        if(tab == TAB_BODY) this->SetKeyIcon(key, ICON_MALE + i);
        else {
            this->pictures[1 + i].ShowOn(this->keys[key], picturePanes, sizeof(picturePanes) / sizeof(picturePanes[0]));
            this->toDraw |= 2 << i;
        }
        if(isOther) this->keys[key].SetPaneVisibility("chara", tab == TAB_BODY); //until its own is drawn
    }
    for(u32 i = 0; i < colorCount; ++i) {
        const bool isShown = info.colors != nullptr && i <= GetMax(info.color);
        this->SetShown(KEY_COLOR + i, isShown);
        if(isShown) SetColors(GetMaterial(this->keys[KEY_COLOR + i], "color_base"), info.colors[i], info.colors[i]);
    }
    for(u32 i = 0; i < adjustCount; ++i) {
        const bool isShown = info.adjusts[i].step != 0;
        this->SetShown(KEY_ADJUST + i, isShown);
        if(isShown) this->SetKeyIcon(KEY_ADJUST + i, info.adjusts[i].icon);
    }
    this->SetShown(KEY_PREV, pageCount > 1);
    this->SetShown(KEY_NEXT, pageCount > 1);
    this->ShowChosen();
    this->lastHelp = 0;
}

void MiiCreator::ShowChosen() {
    const TabInfo& info = tabInfos[this->tab];
    for(u32 i = 0; i < TAB_COUNT; ++i) SetColors(GetMaterial(this->keys[KEY_TAB + i], "chara"), black, i == this->tab ? white : dimmed);
    for(u32 i = 0; i < cellCount; ++i) {
        Choice choice;
        if(!this->GetChoice(i, choice)) continue;
        const u8* color = Get(this->mii, choice.value) == choice.number ? this->look->chosen : this->look->picture;
        SetColors(GetMaterial(this->keys[KEY_CELL + i], "color_base"), color, color);
    }
    if(info.colors != nullptr) for(u32 i = 0; i <= GetMax(info.color); ++i) this->keys[KEY_COLOR + i].SetPaneVisibility("chara", Get(this->mii, info.color) == i);

    Text::Info text;
    const u32 pageCount = this->GetPageCount();
    if(this->tab == TAB_BODY) { //as the game sorts them (Mii::Load, 805260b0)
        const s32 height = Get(this->mii, HEIGHT);
        const s32 build = Get(this->mii, BUILD);
        SetBar(this->info, build <= 104 - height ? BMG_MIICREATOR_LIGHT : build <= 150 - height ? BMG_MIICREATOR_MEDIUM : BMG_MIICREATOR_HEAVY, nullptr);
    }
    else if(pageCount > 1) {
        text.intToPass[0] = this->pages[this->tab] + 1;
        text.intToPass[1] = pageCount;
        SetBar(this->info, BMG_MIICREATOR_PAGE, &text);
    }
    else SetBar(this->info, 0, nullptr);
}

void MiiCreator::ShowName() {
    wchar_t name[maxName + 1];
    memcpy(name, this->mii.miiName, maxName * 2);
    name[maxName] = 0;
    Text::Info info;
    info.strings[0] = name;
    this->keys[KEY_NAME].SetMessage(name[0] != 0 ? BMG_TEXT : BMG_MIICREATOR_NONAME, &info);
}

void MiiCreator::ShowHelp() {
    const u32 key = this->GetSelected();
    u32 help = 0;
    if(this->view == VIEW_EDIT) {
        if(key < KEY_CELL) help = BMG_MIICREATOR_TABS + (key - KEY_TAB);
        else if(key < KEY_COLOR) {
            help = BMG_MIICREATOR_TABS + this->tab;
            if(this->tab == TAB_FACE && this->pages[TAB_FACE] == 1) help = BMG_MIICREATOR_FEATURES;
            else if(this->tab == TAB_BODY) help = key == KEY_CELL ? BMG_MIICREATOR_MALE : BMG_MIICREATOR_FEMALE;
        }
        else if(key < KEY_ADJUST) help = BMG_MIICREATOR_COLORS + this->tab;
        else if(key < KEY_PREV) help = tabInfos[this->tab].adjusts[key - KEY_ADJUST].bmgId;
        else if(key <= KEY_NEXT) help = BMG_MIICREATOR_MORE;
        else if(key == KEY_NAME) help = BMG_MIICREATOR_NAME;
        else if(key == KEY_RANDOM) help = BMG_MIICREATOR_RANDOM_HELP;
        else if(key == KEY_SAVE) help = BMG_MIICREATOR_SAVE_HELP;
    }
    const bool isTab = this->view == VIEW_EDIT && key < KEY_CELL;
    if(help == this->lastHelp && isTab == this->isTabHelp) return;
    this->lastHelp = help;
    this->isTabHelp = isTab;
    if(isTab) { //with the buttons that go to the next one
        const Input::RealControllerHolder* controller = SectionMgr::sInstance->pad.padInfos[0].controllerHolder;
        const ControllerType type = controller != nullptr && controller->curController != nullptr ? controller->curController->GetType() : GCN;
        Text::Info info;
        info.strings[0] = const_cast<wchar_t*>(GetCustomMsg(help));
        this->bottomText->SetMessage(type == GCN || type == CLASSIC ? BMG_MIICREATOR_TAB_HINT : BMG_MIICREATOR_TAB_HINT_WIIMOTE, &info);
    }
    else this->bottomText->SetMessage(help);
}

//---------------- the pictures ----------------

void MiiCreator::OnChange(bool isWholeGrid) {
    this->toDraw |= 1;
    if(isWholeGrid && this->tab != TAB_BODY) {
        Choice choice;
        for(u32 i = 0; i < cellCount; ++i) if(this->GetChoice(i, choice)) this->toDraw |= 2 << i;
    }
    this->ShowChosen();
}

//The game's light on its Mii pictures is made for small ones from the side: from the front it leaves a light face white
void MiiCreator::SetLight(bool isSoft) {
    static const u32 softness = 55; //percent
    GX::Color* light = GetMiiLight();
    if(light == nullptr || isSoft == this->isLightSoft) return;
    this->isLightSoft = isSoft;
    if(!isSoft) {
        *light = this->usualLight;
        return;
    }
    this->usualLight = *light;
    light->r = light->r * softness / 100;
    light->g = light->g * softness / 100;
    light->b = light->b * softness / 100;
}

void MiiCreator::StopPictures() {
    if(this->drawing < 0) return;
    Mii* mii = this->heads.GetMii(this->drawing);
    if(mii != nullptr) this->pictures[this->drawing].Cancel(*mii);
    this->toDraw |= 1 << this->drawing;
    this->drawing = -1;
}

//One at a time: the game draws one a frame, and forgets only one request of a Mii that goes
void MiiCreator::DrawPictures() {
    if(this->drawing >= 0) {
        if(!this->pictures[this->drawing].IsDrawn()) return;
        if(this->drawing > 0) this->keys[KEY_CELL + this->drawing - 1].SetPaneVisibility("chara", true);
        this->drawing = -1;
    }
    if(this->toDraw == 0) return;
    u32 idx = 0;
    while((this->toDraw & 1 << idx) == 0) ++idx;
    this->toDraw &= ~(1 << idx);
    if(!this->pictures[idx].IsReady()) return;
    RFL::StoreData shown = this->mii;
    if(idx > 0) {
        Choice choice;
        if(!this->GetChoice(idx - 1, choice)) return;
        Set(shown, choice.value, choice.number);
        if(this->tab == TAB_BROWS || this->tab == TAB_EYES) Set(shown, GLASSES_TYPE, 0); //they can hide what is chosen here
        if(this->tab == TAB_BROWS) Set(shown, HAIR_TYPE, 23); //so can many of the others
    }
    if(!RFL::CheckValidRaw(&shown)) { //without a name or a number yet: ones that it has only here
        if(shown.miiName[0] == 0) shown.miiName[0] = '?';
        reinterpret_cast<u8*>(&shown.createID)[0] |= 0x80;
        reinterpret_cast<u8*>(&shown.createID)[3] |= 1;
        MiiList::SetChecksum(shown);
    }
    this->heads.LoadMii(idx, &shown);
    Mii* mii = this->heads.GetMii(idx);
    if(mii == nullptr) return;
    this->pictures[idx].Draw(*mii, idx == 0 ? portraitView : this->tab == TAB_FACE && this->pages[TAB_FACE] == 1 ? featureView : tabInfos[this->tab].view);
    this->drawing = idx;
}

//---------------- the cursor ----------------

u32 MiiCreator::GetSelected() const {
    const ControlManipulator* current = this->controlsManipulatorManager.holders[0].curManipulator;
    if(current == &this->backButton.manipulator) return KEY_COUNT;
    for(u32 i = 0; i < KEY_COUNT; ++i) if(current == &this->keys[i].manipulator) return i;
    return KEY_COUNT + 1;
}

void MiiCreator::SelectKey(u32 key) {
    if(key == KEY_COUNT) this->backButton.Select(0);
    else this->keys[key].Select(0);
}

//To the nearest key in that direction, one in line with this one before all others
void MiiCreator::HandleDirections() {
    const u32* const held = this->controlsManipulatorManager.holders[0].info.pressTimes;
    float x = 0.0f;
    float y = 0.0f;
    if(Keyboard::IsRepeated(held[UP_PRESS], 7, 4)) y = 1.0f;
    else if(Keyboard::IsRepeated(held[DOWN_PRESS], 7, 4)) y = -1.0f;
    else if(Keyboard::IsRepeated(held[LEFT_PRESS], 7, 4)) x = -1.0f;
    else if(Keyboard::IsRepeated(held[RIGHT_PRESS], 7, 4)) x = 1.0f;
    else return;
    const u32 from = this->GetSelected();
    if(from > KEY_COUNT) return;
    const Place here = this->GetPlace(from);
    u32 best = from;
    float bestDistance = 100000.0f;
    for(u32 i = 0; i <= KEY_COUNT; ++i) {
        if(i == from || (i < KEY_COUNT && !this->isShown[i]) || (i == KEY_COUNT && this->backButton.isHidden)) continue;
        if(x != 0.0f && (i < KEY_CELL) != (from < KEY_CELL)) continue; //left and right stay in the tabs, and out of them
        const Place there = this->GetPlace(i);
        const float dx = there.x - here.x;
        const float dy = there.y - here.y;
        const float along = x != 0.0f ? dx * x : dy * y;
        if(along < 8.0f) continue;
        float across = x != 0.0f ? dy : dx;
        if(across < 0.0f) across = -across;
        const float beside = across - (x != 0.0f ? here.height + there.height : here.width + there.width) * 0.45f; //so far out of line
        const float distance = along + across * 0.3f + (beside > 0.0f ? 1000.0f + beside * 3.0f : 0.0f);
        if(distance < bestDistance) {
            bestDistance = distance;
            best = i;
        }
    }
    if(best != from) this->SelectKey(best);
}

//L and R, - and + on a Wii Remote (as on the settings page): the next tab
void MiiCreator::HandleShoulders() {
    const Input::RealControllerHolder* controller = SectionMgr::sInstance->pad.padInfos[0].controllerHolder;
    if(controller == nullptr || controller->curController == nullptr) return;
    u16 left = WPAD::WPAD_BUTTON_MINUS;
    u16 right = WPAD::WPAD_BUTTON_PLUS;
    const ControllerType type = controller->curController->GetType();
    if(type == GCN) {
        left = PAD::PAD_BUTTON_L;
        right = PAD::PAD_BUTTON_R;
    }
    else if(type == CLASSIC) {
        left = WPAD::WPAD_CL_TRIGGER_L;
        right = WPAD::WPAD_CL_TRIGGER_R;
    }
    const u16 pressed = controller->inputStates[0].buttonRaw & ~controller->inputStates[1].buttonRaw;
    const bool isLeft = (pressed & left) != 0;
    if(isLeft == ((pressed & right) != 0)) return; //neither or both
    const Tab next = static_cast<Tab>((this->tab + (isLeft ? TAB_COUNT - 1 : 1)) % TAB_COUNT);
    this->ShowTab(next, this->GetChosenPage(next));
    this->SelectChosen();
    this->PlaySound(isLeft ? SOUND_ID_LEFT_ARROW_PRESS : SOUND_ID_RIGHT_ARROW_PRESS, -1);
}

//A stays pressed on what moves a part: it goes on
void MiiCreator::HandleHeld() {
    const u32 key = this->GetSelected();
    const u32 held = this->controlsManipulatorManager.holders[0].info.pressTimes[FORWARD_PRESS];
    if(key < KEY_ADJUST || key >= KEY_PREV || tabInfos[this->tab].adjusts[key - KEY_ADJUST].value == HAIR_FLIP || static_cast<s32>(held) <= 0 || !Keyboard::IsRepeated(held, 6, 4)) return;
    this->DoAdjust(key - KEY_ADJUST);
}

//---------------- the page ----------------

//With the game's own option "Miis" off (Nintendo WFC Settings), whoever isn't on a license here looks like somebody else, picked by the Mii's number. Not where Miis are chosen (Pages::MiiSelect does it, too)
static void ShowRealMiis(bool isOn) { reinterpret_cast<bool*>(MiiManager::sInstance)[0x265] = isOn; }

MiiCreator::~MiiCreator() {
    MiiList::SetBuffer(nullptr);
    ShowRealMiis(false);
}

int MiiCreator::IsHomeMenuWorking() const { return this->view == VIEW_SAVING ? 3 : 0; } //3: not now, as on the game's own pages that save. RESET and POWER still work, and leave the list as it was

void MiiCreator::OnActivate() {
    this->isClosing = false;
    this->nextPageId = PAGE_NONE;
    ShowRealMiis(true);
    this->SetLight(true);
    MenuInteractable::OnActivate();
    this->bottomText->SetMessage(0);
    if(this->isOnKeyboard) {
        this->isOnKeyboard = false;
        this->ShowView(VIEW_EDIT);
        this->keys[KEY_NAME].SelectInitial(0);
        if(this->isSaveWanted) {
            this->isSaveWanted = false;
            if(this->mii.miiName[0] != 0) this->Save(0.0f);
        }
        return;
    }
    this->isSaveWanted = false;
    this->isReloadWanted = false;
    this->tab = TAB_FACE;
    memset(this->pages, 0, sizeof(this->pages));
    for(u32 i = 0; i < cellCount; ++i) this->keys[KEY_CELL + i].SetPaneVisibility("chara", false); //the Mii from before
    MiiList::Refresh();
    //the license's own Mii, for the picture and the question
    const RKSYS::Mgr* rksys = RKSYS::Mgr::sInstance;
    const bool hasMii = rksys->curLicenseId >= 0 && Mii::ComputeRFLStoreData(this->mii, &rksys->licenses[rksys->curLicenseId].createID);
    if(!hasMii) MiiParts::MakeNew(this->mii);
    this->toDraw = 1;
    this->ShowView(VIEW_START);
    const bool isOwn = hasMii && MiiList::IsOwn(this->mii.createID);
    if(MiiList::IsLauncherTooOld()) this->ShowNote(BMG_MIICREATOR_OLD_LAUNCHER, false);
    else if(MiiList::GetState() == MiiList::STATE_BROKEN) this->ShowNote(BMG_MIICREATOR_BROKEN, false);
    else if(!hasMii) this->Start(true);
    else this->ShowQuestion(isOwn ? BMG_MIICREATOR_START : BMG_MIICREATOR_START_COPY, BMG_MIICREATOR_NEW, isOwn ? BMG_MIICREATOR_EDIT : BMG_MIICREATOR_EDIT_COPY);
}

void MiiCreator::OnDeactivate() {
    this->StopPictures();
    this->toDraw |= 1;
    this->SetLight(false);
    ShowRealMiis(false);
}

void MiiCreator::BeforeControlUpdate() {
    this->DrawPictures();
    for(u32 i = 0; i < KEY_NAME; ++i) { //the one with the cursor is a little larger
        nw4r::lyt::Pane* whole = this->keys[i].layout.GetPaneByName("xause_w_null");
        if(whole == nullptr) continue;
        const bool isSelected = this->keys[i].IsSelected();
        const float wanted = isSelected ? 1.08f : freeScale;
        whole->scale.x += (wanted - whole->scale.x) * 0.35f;
        whole->scale.z = whole->scale.x;
    }
    const MiiList::Result result = MiiList::Update();
    if(this->currentState != STATE_ACTIVE || this->isClosing) return;
    if(this->view == VIEW_SAVING) {
        this->OnSaving(result);
        return;
    }
    if(this->view == VIEW_EDIT) this->HandleShoulders();
    this->HandleDirections();
    if(this->view == VIEW_EDIT) this->HandleHeld();
    this->ShowHelp();
}

void MiiCreator::Start(bool isNew) {
    if(isNew) MiiParts::MakeNew(this->mii);
    this->isNew = isNew || !MiiList::IsOwn(this->mii.createID);
    RFL::IDX guest;
    if(!isNew && RFL::SearchDefaultData(&this->mii.createID, &guest)) this->OnName(L""); //one of the game's own, whose name in its data is "no name"
    if(this->isNew && MiiList::IsFull()) {
        this->ShowNote(Dolphin::IsEmulator() ? BMG_MIICREATOR_FULL_EMULATOR : BMG_MIICREATOR_FULL, false);
        return;
    }
    memcpy(&this->before, &this->mii, sizeof(this->mii));
    this->toDraw = 1;
    this->ShowView(VIEW_EDIT);
    this->SelectChosen();
}

void MiiCreator::DoAdjust(u32 idx) {
    const Adjust& adjust = tabInfos[this->tab].adjusts[idx];
    if(adjust.step == 0) return;
    const s32 old = Get(this->mii, adjust.value);
    s32 number = old + adjust.step;
    if(adjust.value == HAIR_FLIP) number = 1 - old;
    if(number < static_cast<s32>(GetMin(adjust.value))) number = GetMin(adjust.value);
    if(number > static_cast<s32>(GetMax(adjust.value))) number = GetMax(adjust.value);
    if(number == old) return;
    Set(this->mii, adjust.value, number);
    this->OnChange(true);
}

void MiiCreator::OnKeyClick(PushButton& button, u32 hudSlotId) {
    const u32 key = button.buttonId;
    if(this->isClosing || key >= KEY_COUNT || !this->isShown[key]) return;
    if(key < KEY_CELL) {
        const Tab next = static_cast<Tab>(key - KEY_TAB);
        this->ShowTab(next, this->GetChosenPage(next));
    }
    else if(key < KEY_COLOR) {
        Choice choice;
        if(!this->GetChoice(key - KEY_CELL, choice)) return;
        Set(this->mii, choice.value, choice.number);
        this->OnChange(this->tab == TAB_BEARD); //a mustache is on the beards' pictures, too, and a beard on the mustaches'
    }
    else if(key < KEY_ADJUST) {
        Set(this->mii, tabInfos[this->tab].color, key - KEY_COLOR);
        this->OnChange(true);
    }
    else if(key < KEY_PREV) this->DoAdjust(key - KEY_ADJUST);
    else if(key <= KEY_NEXT) {
        const u32 count = this->GetPageCount();
        this->ShowTab(this->tab, (this->pages[this->tab] + (key == KEY_NEXT ? 1 : count - 1)) % count);
    }
    else if(key == KEY_NAME) this->OpenKeyboard(button.GetAnimationFrameSize());
    else if(key == KEY_RANDOM) {
        MiiParts::MakeRandom(this->mii);
        this->ShowTab(this->tab, this->GetChosenPage(this->tab));
        this->toDraw |= 1;
    }
    else if(key == KEY_SAVE) this->Save(button.GetAnimationFrameSize());
    else this->Answer(key == KEY_ANSWER, button.GetAnimationFrameSize());
}

void MiiCreator::Answer(bool isFirst, float delay) {
    switch(this->view) {
        case VIEW_START:
            this->Start(isFirst);
            break;
        case VIEW_LEAVE:
            if(isFirst) this->Leave(delay);
            else {
                this->ShowView(VIEW_EDIT);
                this->SelectKey(this->keyBefore <= KEY_COUNT ? this->keyBefore : KEY_NAME);
            }
            break;
        case VIEW_USE:
            if(isFirst) this->UseForLicense();
            this->Leave(delay);
            break;
        case VIEW_NOTE:
            if(!this->isBackToMii) this->Leave(delay);
            else {
                this->ShowView(VIEW_EDIT);
                this->SelectKey(KEY_SAVE);
            }
            break;
        default:
            break;
    }
}

void MiiCreator::OpenKeyboard(float delay) {
    Keyboard* keyboard = ExpSection::GetSection()->GetPulPage<Keyboard>();
    if(keyboard == nullptr) return;
    wchar_t name[maxName + 1];
    memcpy(name, this->mii.miiName, maxName * 2);
    name[maxName] = 0;
    keyboard->Prepare(BMG_MIICREATOR_NAME, name, maxName, id, this->onNameHandler);
    this->isOnKeyboard = true;
    this->isClosing = true;
    this->nextPageId = static_cast<PageId>(PULPAGE_KEYBOARD);
    this->EndStateAnimated(0, delay);
}

void MiiCreator::OnName(const wchar_t* name) { //without spaces at its ends: only spaces are no name
    memset(this->mii.miiName, 0, sizeof(this->mii.miiName));
    while(*name == ' ') ++name;
    u32 length = 0;
    for(u32 i = 0; i < maxName && name[i] != 0; ++i) if(name[i] != ' ') length = i + 1;
    memcpy(this->mii.miiName, name, length * 2);
}

void MiiCreator::Save(float delay) {
    if(this->mii.miiName[0] == 0) {
        this->isSaveWanted = true;
        this->OpenKeyboard(delay);
        return;
    }
    if(this->isNew) MiiList::MakeID(this->mii.createID);
    MiiList::SetChecksum(this->mii);
    if(!MiiList::StartSave(this->mii)) {
        this->ShowNote(BMG_MIICREATOR_FAILED, true);
        return;
    }
    this->ShowView(VIEW_SAVING);
    this->ShowQuestion(BMG_MIICREATOR_SAVING, 0, 0);
}

void MiiCreator::OnSaving(u32 result) {
    if(result == MiiList::RESULT_SAVING) return;
    if(result != MiiList::RESULT_SAVED) {
        this->ShowNote(BMG_MIICREATOR_FAILED, true);
        return;
    }
    memcpy(&this->before, &this->mii, sizeof(this->mii));
    this->isNew = false;
    wchar_t name[maxName + 1];
    memcpy(name, this->mii.miiName, maxName * 2);
    name[maxName] = 0;
    Text::Info info;
    info.strings[0] = name;
    const RKSYS::Mgr* rksys = RKSYS::Mgr::sInstance;
    if(memcmp(&rksys->licenses[rksys->curLicenseId].createID, &this->mii.createID, sizeof(RFL::CreateID)) == 0) { //it is the license's own already
        this->UseForLicense();
        this->ShowNote(BMG_MIICREATOR_SAVED, false, &info);
        return;
    }
    this->ShowView(VIEW_USE);
    this->ShowQuestion(BMG_MIICREATOR_USE, BMG_MIICREATOR_YES, BMG_MIICREATOR_NO, &info);
}

//as the game's own Change Mii does it (Pages::LicenseChangeMii::OnActivate)
void MiiCreator::UseForLicense() {
    RKSYS::Mgr* rksys = RKSYS::Mgr::sInstance;
    RKSYS::LicenseMgr& license = rksys->licenses[rksys->curLicenseId];
    memset(license.miiName, 0, (maxName + 1) * 2);
    memcpy(license.miiName, this->mii.miiName, maxName * 2);
    memcpy(&license.createID, &this->mii.createID, sizeof(RFL::CreateID));
    SectionMgr* sectionMgr = SectionMgr::sInstance;
    sectionMgr->sectionParams->localPlayerMiis.LoadStoreMii(0, &license.createID);
    sectionMgr->rksysRequester->RequestSaveLicense();
    this->isReloadWanted = true;
}

void MiiCreator::Leave(float delay) {
    if(this->isClosing) return;
    this->isClosing = true;
    if(this->isReloadWanted) { //the license's card is only drawn when its page is made
        Audio::SinglePlayer::sInstance->canNotCancel = true; //the music goes on (Pages::LicenseChangeMii)
        SectionMgr* sectionMgr = SectionMgr::sInstance;
        sectionMgr->SetNextSection(SECTION_LICENSE_SETTINGS_MENU, 0);
        sectionMgr->RequestSceneChange(0, 0xFF);
        return;
    }
    this->nextPageId = PAGE_LICENSE_SETTINGS;
    this->EndStateAnimated(1, delay);
}

void MiiCreator::OnBackButtonClick(PushButton& button, u32 hudSlotId) {
    this->OnBackPress(hudSlotId);
}

void MiiCreator::OnBackPress(u32 hudSlotId) {
    if(this->isClosing || this->view == VIEW_SAVING) return;
    if(this->view == VIEW_EDIT && memcmp(&this->before, &this->mii, sizeof(this->mii)) != 0) {
        this->keyBefore = this->GetSelected();
        this->ShowView(VIEW_LEAVE);
        this->ShowQuestion(BMG_MIICREATOR_LEAVE, BMG_MIICREATOR_LEAVE_YES, BMG_MIICREATOR_LEAVE_NO);
        this->SelectKey(KEY_ANSWER + 1); //nothing is lost by a button pressed twice
    }
    else if(this->view == VIEW_LEAVE || this->view == VIEW_NOTE) this->Answer(false, 0.0f);
    else this->Leave(0.0f);
}

}//namespace UI
}//namespace Pulsar
