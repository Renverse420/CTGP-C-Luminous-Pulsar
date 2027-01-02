#include <kamek.hpp>
#include <core/egg/mem/Heap.hpp>
#include <core/egg/3D/Texture.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceBase.hpp>
#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <core/nw4r/lyt/Picture.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <core/nw4r/lyt/TextBox.hpp>
#include <MarioKartWii/UI/Page/System/DpdPointer.hpp>
#include <core/nw4r/math/Triangular.hpp>
#include <core/rvl/dvd/dvd.hpp>
#include <core/rvl/OS/OS.hpp>
#include <Settings/Settings.hpp>
#include <IO/MyStuff.hpp>

//ControlManipulator's color functions after their first instruction, which their kmBranch below takes the place of
extern "C" void GetHudColor2nd(); //805f03e0, ControlManipulator::GetHudColor's second instruction
extern "C" void GetHudSlotIdColor2nd(); //805f0444, ControlManipulator::GetHudSlotIdColor's
extern "C" void GetHudSlotIdColorSingle2nd(); //805f04dc, ControlManipulator::GetHudSlotIdColorSingle's

namespace Pulsar {
namespace UI {
//HUD Colors, the HUD color page's switch (2026-12-17): Disabled leaves every color below as the game has it
static bool IsHUDColorOn() {
    return Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_HUDCOLOR, SETTINGHUDCOLOR_RADIO_SWITCH) != HUDCOLORS_DISABLED;
}

//HUD Color (Top) in hudR/G/B and (Bottom) in hudRR/GG/BB, from the HUD color settings page
static u8 hudR = 255;
static u8 hudG = 255;
static u8 hudB = 255;
static u8 hudRR = 255;
static u8 hudGG = 255;
static u8 hudBB = 255;

//a HUD color: its picker's preset, or for Custom the color's Red, Green and Blue
static void GetHUDColorSetting(u32 pickerSetting, u32 redSetting, u32 greenSetting, u32 blueSetting, u8& red, u8& green, u8& blue) {
    const Settings::Mgr& settings = Settings::Mgr::Get();
    u8 preset = settings.GetSettingValue(Settings::SETTINGSTYPE_HUDCOLOR, pickerSetting);
    if(preset > HUDCOLOR_CUSTOM) preset = HUDCOLOR_WHITE; //as the settings page reads it
    if(preset == HUDCOLOR_CUSTOM) {
        red = settings.GetSettingValue(Settings::SETTINGSTYPE_HUDCOLOR, redSetting);
        green = settings.GetSettingValue(Settings::SETTINGSTYPE_HUDCOLOR, greenSetting);
        blue = settings.GetSettingValue(Settings::SETTINGSTYPE_HUDCOLOR, blueSetting);
    }
    else {
        const u8* color = Settings::Params::hudColorPresets[preset];
        red = color[0];
        green = color[1];
        blue = color[2];
    }
}

void UpdateHUDColor() {
    GetHUDColorSetting(SETTINGHUDCOLOR_SCROLL_TOP, SETTINGHUDCOLOR_SCROLL_TOP_RED, SETTINGHUDCOLOR_SCROLL_TOP_GREEN,
        SETTINGHUDCOLOR_SCROLL_TOP_BLUE, hudR, hudG, hudB);
}
void UpdateHUDColor2() {
    GetHUDColorSetting(SETTINGHUDCOLOR_SCROLL_BOTTOM, SETTINGHUDCOLOR_SCROLL_BOTTOM_RED, SETTINGHUDCOLOR_SCROLL_BOTTOM_GREEN,
        SETTINGHUDCOLOR_SCROLL_BOTTOM_BLUE, hudRR, hudGG, hudBB);
}

void GetHUDColor(void* self, RGBA16* c0, RGBA16* c1) {
    UpdateHUDColor();
    c1->red = hudR;
    c1->green = hudG;
    c1->blue = hudB;
    c1->alpha = 0xFD;
    UpdateHUDColor2();
    c0->red = hudRR;
    c0->green = hudGG;
    c0->blue = hudBB;
    c0->alpha = 0xFD;

}

//The game's own colors for menu buttons, from its table of a color set per player (single player first): each function's first
//instruction, then the rest of it
static asm void GameGetHudColor(register const void* manipulator, register RGBA16* primary, register RGBA16* secondary) {
    nofralloc
    lwz r0, 0x78(r3)
    b GetHudColor2nd
}

static asm void GameGetHudSlotIdColor(register u32 hudSlotId, register RGBA16* primary, register RGBA16* secondary) {
    nofralloc
    cmpwi r3, 0
    b GetHudSlotIdColor2nd
}

//black unless a player's cursor is on the control, then the third color of that player's set
static asm void GameGetHudSlotIdColorSingle(register const void* manipulator, register RGBA16* color) {
    nofralloc
    li r0, 5
    b GetHudSlotIdColorSingle2nd
}

//ControlManipulator::GetHudColor (a control's frame, every frame) and GetHudSlotIdColor (a player's): the HUD colors, or the game's
static void GetManipulatorHUDColor(const void* manipulator, RGBA16* c0, RGBA16* c1) {
    if (IsHUDColorOn()) GetHUDColor(nullptr, c0, c1);
    else GameGetHudColor(manipulator, c0, c1);
}
kmBranch(0x805f03dc, GetManipulatorHUDColor);

static void GetSlotHUDColor(u32 hudSlotId, RGBA16* c0, RGBA16* c1) {
    if (IsHUDColorOn()) GetHUDColor(nullptr, c0, c1);
    else GameGetHudSlotIdColor(hudSlotId, c0, c1);
}
kmBranch(0x805f0440, GetSlotHUDColor);

void GetHUDBaseColor(void* self, RGBA16* c) {
    if (!IsHUDColorOn()) {
        GameGetHudSlotIdColorSingle(self, c);
        return;
    }
    UpdateHUDColor();
    c->red = 0;
    c->green = 0;
    c->blue = 0;
    c->alpha = 0x46;
}
kmBranch(0x805f04d8, GetHUDBaseColor);

void GetHUDRaceColor(nw4r::lyt::Pane* _this, u32 idx, nw4r::ut::Color color) {
    if (!IsHUDColorOn()) { //the game's color
        _this->SetVtxColor(idx, color);
        return;
    }
    UpdateHUDColor();
    if (idx < 2) {
        color.r = hudR;
        color.g = hudG;
        color.b = hudB;
        color.a = 0xFD;
    } else {
        color.r = hudR > 0 ? hudRR - 0 : 0;
        color.g = hudG > 0 ? hudGG - 0 : 0;
        color.b = hudB > 0 ? hudBB - 0 : 0;
        color.a = 0xFD;
    }
    _this->SetVtxColor(idx, color);
}
kmCall(0x807ec1dc, GetHUDRaceColor);

//true when the HUD colors change how the race HUD looks (not both White, nor HUD Colors off: then hudR to hudBB are White, so that
//TintMenuBand gives the bands back their white)
static bool IsHUDTinted() {
    if (!IsHUDColorOn()) {
        hudR = hudG = hudB = 255;
        hudRR = hudGG = hudBB = 255;
        return false;
    }
    UpdateHUDColor();
    UpdateHUDColor2();
    return hudR != 255 || hudG != 255 || hudB != 255 || hudRR != 255 || hudGG != 255 || hudBB != 255;
}

//Race minimap: CtrlRace2DMap shows the minimap in its picture pane race_null; give it the HUD colors like the rest of the race HUD
static void InitMinimapControl(CtrlRaceBase* map) {
    map->CtrlRaceBase::InitSelf(); //the call this replaces, at the end of CtrlRace2DMap::InitSelf
    if (IsHUDTinted()) map->HudSlotColorEnable("race_null", true); //ends in the SetVtxColor call GetHUDRaceColor replaces
}
kmCall(0x807eab24, InitMinimapControl);

//MinimapMgr draws the minimap into a 220x220 texture; with the Coloured Minimap patch (MiscRace.cpp) it keeps the map model's colors.
//When the HUD colors tint the map, draw it in grayscale instead, so the tint gives the HUD color whatever colors the map model has
static EGG::CpuTexture* CreateMinimapTexture(EGG::CpuTexture* texture, u16 width, u16 height, GX::TexFmt format) {
    if (IsHUDTinted()) format = GX::GX_TF_IA8;
    return new (texture) EGG::CpuTexture(width, height, format);
}
kmCall(0x807dfc54, CreateMinimapTexture);

//Menu bands: the bands at the top and bottom of the menus have a glowing line along their edge and glowing stars in their corner. They take
//the HUD colors, each piece fading from HUD Color (Top) at its top to HUD Color (Bottom) at its bottom like a race HUD element
static const char* const menuBandLayouts[] = { "obi_top", "obi_bottom", "obi_bottom_message", "option_obi_top" };
//Since Beta 166 a line is a picture of its own in front of its glass, with its light: the light is where the picture is dark (the material's
//black color, C0), the line where it is bright (its white color, C1). With HUD colors both are white, so that the vertex colors give the
//light exactly the line's color, wherever the animation is; otherwise the light is blue and the line ice white
static const char* const menuBandLines[] = { "obi_line_l", "obi_line_c", "obi_line_r", "check" };
static const u8 lineLight[3] = { 92, 164, 255 }; //as in the layouts
static const u8 lineCore[3] = { 238, 246, 255 };
//A player's own menus (My Stuff) have the game's bands: their textures are white where the color goes and black or transparent elsewhere
static const char* const menuBandPanes[] = { "obi_base_l", "obi_base_l_00", "obi_base_c", "obi_base_r", "check" };

//Band animation: each point of a band slowly goes from its own HUD color to the mix of HUD Color (Top) and (Bottom) and back, the top
//of each piece starting from Top and its bottom from Bottom, and the change sweeps across the screen from left to right
static const u32 BAND_WAVE_PERIOD = 3000; //ms for a point to go to the mix and back
static const float BAND_WAVE_LENGTH = 4000.0f; //layout units: the widest pieces are about 1000 wide, a quarter of a wave
static const float BAND_WAVE_MIX = 0.5f; //how far toward the other color it goes: 0.5 reaches the even mix, 1 the other color

//one channel of HUD Color (Top) mixed with (Bottom): 0 gives the top channel, 1 the bottom one. Unlike GetHUDRaceColor, the bottom
//color keeps the channels HUD Color (Top) has at 0
static u8 MixHUDChannel(u8 top, u8 bottom, float bottomWeight) {
    return static_cast<u8>(top + (static_cast<float>(bottom) - top) * bottomWeight + 0.5f);
}

//the x of a pane's left and right edges in the layout: its size and horizontal origin give its rectangle, then its position and
//scale and those of its parents apply (the bands have no rotation)
static void GetPaneEdgesX(const nw4r::lyt::Pane& pane, float& left, float& right) {
    left = -pane.size.x * (pane.origin % 3) / 2.0f; //origin % 3: 0 left, 1 center, 2 right
    right = left + pane.size.x;
    for (const nw4r::lyt::Pane* cur = &pane; cur != nullptr; cur = cur->parent) {
        left = cur->trans.x + left * cur->scale.x;
        right = cur->trans.x + right * cur->scale.x;
    }
}

//how far the change is at x: 0 to 1 and back
static float GetWave(float x) {
    const float timeIdx = 256.0f * (OS::TicksToMilliseconds(OS::GetTime()) % BAND_WAVE_PERIOD) / BAND_WAVE_PERIOD; //an nw4r angle index: 256 is a full turn
    return 0.5f - 0.5f * nw4r::math::CosFIdx(timeIdx - x * (256.0f / BAND_WAVE_LENGTH));
}

//the mix of the two HUD colors: 0 is HUD Color (Top), 1 (Bottom)
static void SetMixedHUDColor(nw4r::ut::Color& color, float bottomWeight) { //the alpha stays
    color.r = MixHUDChannel(hudR, hudRR, bottomWeight);
    color.g = MixHUDChannel(hudG, hudGG, bottomWeight);
    color.b = MixHUDChannel(hudB, hudBB, bottomWeight);
}

//a piece's four corners, each where the animation is at its x (xOffset: where its control is)
static void SetWaveColors(nw4r::lyt::Picture& piece, float xOffset) {
    float edgesX[2];
    GetPaneEdgesX(piece, edgesX[0], edgesX[1]);
    for (u32 vtx = 0; vtx < 4; ++vtx) { //0 and 1 are the top left and right vertices, 2 and 3 the bottom ones
        const float towardMix = GetWave(edgesX[vtx & 1] + xOffset) * BAND_WAVE_MIX;
        SetMixedHUDColor(piece.vertexColours[vtx], vtx < 2 ? towardMix : 1.0f - towardMix); //some unused pieces are hidden with a vertex alpha of 0
    }
}

static void SetMaterialRGB(nw4r::lyt::Pane& pane, const u8* light, const u8* line) { //the alphas stay
    nw4r::lyt::Material* material = pane.GetMaterial();
    if (material == nullptr) return;
    for (u32 i = 0; i < 2; ++i) {
        const u8* color = i == 0 ? light : line;
        material->tevColours[i].r = color[0];
        material->tevColours[i].g = color[1];
        material->tevColours[i].b = color[2];
    }
}

static const u8 white[3] = { 255, 255, 255 };

//a line with its light, a picture: the HUD colors, or (isTinted false) its own two colors back
static void TintLinePicture(nw4r::lyt::Picture& line, bool isTinted, float xOffset) {
    if (isTinted) {
        SetMaterialRGB(line, white, white);
        SetWaveColors(line, xOffset);
        return;
    }
    SetMaterialRGB(line, lineLight, lineCore);
    for (u32 vtx = 0; vtx < 4; ++vtx) {
        nw4r::ut::Color& color = line.vertexColours[vtx];
        color.r = 255;
        color.g = 255;
        color.b = 255;
    }
}

static bool IsMenuBandLayout(const char* layoutName) {
    for (u32 i = 0; i < sizeof(menuBandLayouts) / sizeof(menuBandLayouts[0]); ++i) {
        if (strcmp(layoutName, menuBandLayouts[i]) == 0) return true;
    }
    return false;
}

static u32 GetDiscFileSize(const char* path) { //0 when the file isn't on the disc
    DVD::FileInfo info;
    if (!DVD::Open(path, &info)) return 0;
    const u32 size = info.length;
    DVD::Close(&info);
    return size;
}

//My Stuff (IO/MyStuff.cpp): the player's files take the place of the game's by name, so a Title, Globe or MenuSingle .szs of their own replaces the game's, and
//its bands keep their own colors. The game's archives are the same size on the Japanese, European and US discs (the pack's changes are
//in <Menu>Assets.szs since 2026-12-14, IO/Misc.cpp): another size is someone else's archive. The Korean disc's are <Menu>_R.szs, sizes of
//their own (IO/Misc.cpp has the same list)
struct PackArchive {
    const char* name; //as Section::GetArchiveName gives it, without .szs
    u32 originalSize;
    u32 koreanSize;
    bool isChecked;
    bool isCustom;
    u8 checkedMode; //My Stuff's when it was checked
};
static PackArchive packArchives[] = {
    { "/Scene/UI/Title", 1721264, 1679455, false, false, 0 },
    { "/Scene/UI/Globe", 685243, 641695, false, false, 0 },
    { "/Scene/UI/MenuSingle", 1331300, 1131230, false, false, 0 },
    { "/Scene/UI/MenuMulti", 957459, 957459, false, false, 0 }
};

//true when the current section's controls come from one of the archives above (the UI archive GameScene loads for the section)
//and the player replaced it
static bool IsCustomSectionArchive() {
    const Section* section = SectionMgr::sInstance->curSection;
    if (section == nullptr) return false;
    const char* archive = Section::GetArchiveName(section->sectionId);
    if (archive == nullptr) return false;
    for (u32 i = 0; i < sizeof(packArchives) / sizeof(packArchives[0]); ++i) {
        PackArchive& pack = packArchives[i];
        if (strcmp(archive, pack.name) != 0) continue;
        const u8 myStuff = MyStuff::GetMode();
        if (!pack.isChecked || pack.checkedMode != myStuff) { //the disc's files don't change while the game runs, only which ones My Stuff takes
            pack.isChecked = true;
            pack.checkedMode = myStuff;
            const bool isKorean = *reinterpret_cast<const char*>(0x80000003) == 'K'; //the disc's id, RMCK
            char path[0x40];
            snprintf(path, sizeof(path), isKorean ? "%s_R.szs" : "%s.szs", pack.name);
            const u32 size = GetDiscFileSize(path);
            pack.isCustom = size != 0 && size != (isKorean ? pack.koreanSize : pack.originalSize);
        }
        return pack.isCustom || (i == 0 && IsPlayersTitle()); //the title's is the game's too when only its language archive is the player's
    }
    return false;
}

//nw4r::lyt::Pane::flag only uses bits 0 to 2 (visible, influenced alpha, location adjust): bit 7 marks the band pieces colored here,
//so that going back to White/White gives them back their white and leaves every other pane alone
static const u8 PANEFLAG_HUD_TINTED = 0x80;
static bool hasTintedMenuBands = false;

//Gives a band's pieces the current HUD colors, or back their own for White/White: in a player's own archive and the game's the bands' vertex
//colors are white, and mixing White with White gives white wherever the animation is
static void TintMenuBand(const MainLayout& layout) {
    const bool isTinted = IsHUDTinted(); //also updates hudR to hudBB
    if (!isTinted && !hasTintedMenuBands) return; //White/White and nothing colored yet: the menus stay as they are
    if (IsCustomSectionArchive()) return; //a Title, Globe, MenuSingle or MenuMulti of the player's own (My Stuff) keeps its bands' colors
    const bool hasLines = layout.GetPaneByName("obi_line_c") != nullptr;
    const char* const* panes = hasLines ? menuBandLines : menuBandPanes;
    const u32 count = hasLines ? sizeof(menuBandLines) / sizeof(menuBandLines[0]) : sizeof(menuBandPanes) / sizeof(menuBandPanes[0]);
    for (u32 i = 0; i < count; ++i) {
        nw4r::lyt::Picture* piece = static_cast<nw4r::lyt::Picture*>(layout.GetPaneByName(panes[i]));
        if (piece == nullptr) continue;
        if (!isTinted && (piece->flag & PANEFLAG_HUD_TINTED) == 0) continue; //never colored: nothing to give back
        if (hasLines) TintLinePicture(*piece, isTinted, 0.0f);
        else SetWaveColors(*piece, 0.0f);
        if (isTinted) piece->flag |= PANEFLAG_HUD_TINTED;
        else piece->flag &= ~PANEFLAG_HUD_TINTED;
    }
    if (isTinted) hasTintedMenuBands = true;
}

//HUD Colors off: the panes colored below get back the colors the game had given them. Every pane of a layout and name has the colors of
//the first one met in the section (the section's archives give every copy of a layout the same file): those are kept before this file
//first changes them, and a pane it colors is marked (PANEFLAG_HUD_TINTED) until they are given back, once. Colors that animations set
//every frame (the pointer's, a scroller arrow's border, a row name's white color) come back by themselves
struct SavedColors {
    const Section* section; //the section they were kept in, nullptr for none yet
    SectionId sectionId;
    GX::ColorS10 material[2]; //the material's black and white colors (C0, C1)
    nw4r::ut::Color pane[4]; //a picture's vertex colors, or a text's top and bottom colors (0 and 1)
};
enum RestoredColors {
    RESTORE_MATERIAL = 1,
    RESTORE_PANE = 2
};

static bool IsSavedHere(const SavedColors& saved) {
    const Section* section = SectionMgr::sInstance->curSection;
    return saved.section != nullptr && saved.section == section && saved.sectionId == section->sectionId;
}

//right before a pane is colored: keeps its colors if none of its layout and name have been kept in this section
static void SaveColors(SavedColors& saved, nw4r::lyt::Pane* pane, bool isText) {
    if ((pane->flag & PANEFLAG_HUD_TINTED) != 0 || IsSavedHere(saved)) return;
    const Section* section = SectionMgr::sInstance->curSection;
    if (section == nullptr) return;
    const nw4r::lyt::Material* material = pane->GetMaterial();
    if (material != nullptr) {
        saved.material[0] = material->tevColours[0];
        saved.material[1] = material->tevColours[1];
    }
    if (isText) {
        const nw4r::lyt::TextBox* text = static_cast<const nw4r::lyt::TextBox*>(pane);
        saved.pane[0] = text->color1[0];
        saved.pane[1] = text->color1[1];
    }
    else {
        const nw4r::lyt::Picture* picture = static_cast<const nw4r::lyt::Picture*>(pane);
        for (u32 vtx = 0; vtx < 4; ++vtx) saved.pane[vtx] = picture->vertexColours[vtx];
    }
    saved.section = section;
    saved.sectionId = section->sectionId;
}

static void SetSavedRGB(nw4r::ut::Color& color, const nw4r::ut::Color& from) { //the alphas stay: they were never changed, and some fade
    color.r = from.r;
    color.g = from.g;
    color.b = from.b;
}

//HUD Colors off: a pane colored here gets its kept colors back (what of them: RestoredColors bits), once
static void RestoreColors(const SavedColors& saved, nw4r::lyt::Pane* pane, bool isText, u32 what) {
    if ((pane->flag & PANEFLAG_HUD_TINTED) == 0) return;
    pane->flag &= ~PANEFLAG_HUD_TINTED;
    if (!IsSavedHere(saved)) return;
    nw4r::lyt::Material* material = pane->GetMaterial();
    if ((what & RESTORE_MATERIAL) != 0 && material != nullptr) {
        for (u32 i = 0; i < 2; ++i) {
            material->tevColours[i].r = saved.material[i].r;
            material->tevColours[i].g = saved.material[i].g;
            material->tevColours[i].b = saved.material[i].b;
        }
    }
    if ((what & RESTORE_PANE) == 0) return;
    if (isText) {
        nw4r::lyt::TextBox* text = static_cast<nw4r::lyt::TextBox*>(pane);
        SetSavedRGB(text->color1[0], saved.pane[0]);
        SetSavedRGB(text->color1[1], saved.pane[1]);
    }
    else {
        nw4r::lyt::Picture* picture = static_cast<nw4r::lyt::Picture*>(pane);
        for (u32 vtx = 0; vtx < 4; ++vtx) SetSavedRGB(picture->vertexColours[vtx], saved.pane[vtx]);
    }
}

//Settings rows: the rows of option buttons (RadioButtonControl, in the settings and in the game's VS and battle rules) use
//common_w023_rule_menu, whose fuchi_pattern is the thin line under the row. The layout's vertex colors tint it (yellow in the game's
//copy) and nothing changes them, while RadioButtonControl::Update gives the option buttons' frames the HUD colors every frame. The line
//takes the frames' colors: HUD Color (Bottom) in C0 and HUD Color (Top) in C1, as GetHUDColor gives them to the frames, with white
//vertex colors so that they show as they are; its alphas stay, as they make its pattern and its fade to the right. The rows' animation
//groups don't take in the line, so no animation overwrites these colors before it is drawn
static bool IsRuleRowLayout(const char* layoutName) {
    return strcmp(layoutName, "common_w023_rule_menu") == 0;
}

static SavedColors savedRuleRowLine;

static void TintRuleRowLine(const MainLayout& layout) {
    nw4r::lyt::Picture* line = static_cast<nw4r::lyt::Picture*>(layout.GetPaneByName("fuchi_pattern"));
    if (line == nullptr) return;
    nw4r::lyt::Material* material = line->GetMaterial();
    if (material == nullptr) return;
    if (!IsHUDColorOn()) {
        RestoreColors(savedRuleRowLine, line, false, RESTORE_MATERIAL | RESTORE_PANE);
        return;
    }
    SaveColors(savedRuleRowLine, line, false);
    line->flag |= PANEFLAG_HUD_TINTED;
    UpdateHUDColor();
    UpdateHUDColor2();
    GX::ColorS10& bottom = material->tevColours[0]; //where the pattern is dark
    bottom.r = hudRR;
    bottom.g = hudGG;
    bottom.b = hudBB;
    GX::ColorS10& top = material->tevColours[1]; //where it is bright
    top.r = hudR;
    top.g = hudG;
    top.b = hudB;
    for (u32 vtx = 0; vtx < 4; ++vtx) {
        nw4r::ut::Color& color = line->vertexColours[vtx]; //only the color, the alphas fade the line out
        color.r = 255;
        color.g = 255;
        color.b = 255;
    }
}

//The main menu's buttons (Single Player, the Multiplayer ones, the WFC ones): their border is fuchi_pattern, as every menu button's, which
//PushButton::Update gives the HUD colors every frame. The pack's own copies of these three layouts tint it nearly black (15 to 19%), so a
//HUD color barely showed there, while the other menu buttons' borders are white. White vertex colors let it show the HUD colors as they
//are; no animation sets them (theirs set the material and scroll the pattern). Like the menu bands, with HUD Colors off or both White the
//buttons keep the pack's dark borders, and so does a Title of the player's own (My Stuff) its own
static const char* const mainMenuButtonLayouts[] = {
    "common_w072_title_large_1parts", "common_w071_title_large_2parts", "common_w067_title_large_3parts",
    "PULLicense", "PULLicenseBtn", "PULLicense43", "PULLicenseBtn43" //the license page's rows (Update/LicensePage), where they have such a border: around CTGP Classic's selected one
};
static SavedColors savedButtonBorders[sizeof(mainMenuButtonLayouts) / sizeof(mainMenuButtonLayouts[0])];

static void TintMainMenuButtonBorder(const MainLayout& layout) {
    for (u32 i = 0; i < sizeof(mainMenuButtonLayouts) / sizeof(mainMenuButtonLayouts[0]); ++i) {
        if (strcmp(layout.lytName, mainMenuButtonLayouts[i]) != 0) continue;
        nw4r::lyt::Picture* border = static_cast<nw4r::lyt::Picture*>(layout.GetPaneByName("fuchi_pattern"));
        if (border == nullptr) return;
        if (!IsHUDTinted() || IsCustomSectionArchive()) {
            RestoreColors(savedButtonBorders[i], border, false, RESTORE_PANE);
            return;
        }
        SaveColors(savedButtonBorders[i], border, false);
        border->flag |= PANEFLAG_HUD_TINTED;
        for (u32 vtx = 0; vtx < 4; ++vtx) { //the alphas stay
            nw4r::ut::Color& color = border->vertexColours[vtx];
            color.r = 255;
            color.g = 255;
            color.b = 255;
        }
        return;
    }
}

//Selection glows and confirm flashes: a row, option button, value, arrow or button (of the settings, of their number pad, of the game's
//VS and battle rules, which use the same layouts, and the game's page arrows) flashes a copy of its text or arrow, white while it is
//selected and green when it is confirmed. They take the HUD colors, HUD Color (Top) at their top fading to (Bottom) at their bottom
//like a race HUD element: their materials map the glyphs or the arrow to white (the green flashes' map to green), so that their text
//or vertex colors, white in the layouts, show as they are, and those take the HUD colors. Their animations only scale and fade them,
//so these colors stay
struct HUDFlash {
    const char* layout;
    const char* pane;
    bool isText; //a TextBox, which its top and bottom text colors tint; else a Picture, which its vertex colors tint
};
static const HUDFlash hudFlashes[] = {
    { "common_w023_rule_menu", "text_light_02", true }, //a row's name, selected
    { "common_w023_rule_menu", "text_light_01", true }, //confirmed
    { "RadioButton", "text_light_02", true }, //the settings' option buttons
    { "RadioButton", "text_light_01", true },
    { "PULSettingsTab", "text_light_02", true }, //their tabs, a wide copy of them
    { "PULSettingsTab", "text_light_01", true },
    { "common_w024_rule_icon", "text_light_02", true }, //the game's option buttons, which RadioButton copies
    { "common_w024_rule_icon", "text_light_01", true },
    { "common_w048_rule_rap_text", "text_light_02", true }, //a scroller's value
    { "common_w048_rule_rap_text", "text_light_01", true },
    { "common_w134_rule_rap_yaji_l", "chara_light_02", false }, //a scroller's arrows
    { "common_w134_rule_rap_yaji_l", "chara_light_01", false },
    { "common_w135_rule_rap_yaji_r", "chara_light_02", false },
    { "common_w135_rule_rap_yaji_r", "chara_light_01", false },
    { "common_w016_yajirushi_left", "chara_light_02", false }, //the game's page arrows
    { "common_w016_yajirushi_left", "chara_light_01", false },
    { "common_w021_yajirushi_right", "chara_light_02", false },
    { "common_w021_yajirushi_right", "chara_light_01", false },
    { "common_w044_id_key", "text_light_02", true }, //the number pad's keys
    { "common_w044_id_key", "text_light_01", true },
    { "SettingsButton", "text_light_01", true }, //Save and the page buttons
};
static SavedColors savedFlashes[sizeof(hudFlashes) / sizeof(hudFlashes[0])];

static void SetRGB(nw4r::ut::Color& color, u8 red, u8 green, u8 blue) { //the alpha stays: the animations fade the flashes with the pane's
    color.r = red;
    color.g = green;
    color.b = blue;
}

static void SetWhite(GX::ColorS10& color) { //the alpha stays
    color.r = 255;
    color.g = 255;
    color.b = 255;
}

//a text's top and bottom colors, or a picture's top and bottom vertex colors
static void SetGradient(nw4r::lyt::Pane* pane, bool isText, const nw4r::ut::Color& top, const nw4r::ut::Color& bottom) {
    if (isText) {
        nw4r::lyt::TextBox* text = static_cast<nw4r::lyt::TextBox*>(pane);
        SetRGB(text->color1[0], top.r, top.g, top.b);
        SetRGB(text->color1[1], bottom.r, bottom.g, bottom.b);
    }
    else {
        nw4r::lyt::Picture* picture = static_cast<nw4r::lyt::Picture*>(pane);
        for (u32 vtx = 0; vtx < 4; ++vtx) { //0 and 1 are the top vertices
            const nw4r::ut::Color& color = vtx < 2 ? top : bottom;
            SetRGB(picture->vertexColours[vtx], color.r, color.g, color.b);
        }
    }
}

static void TintHUDFlashes(const MainLayout& layout) {
    bool isRead = false;
    nw4r::ut::Color top;
    nw4r::ut::Color bottom;
    for (u32 i = 0; i < sizeof(hudFlashes) / sizeof(hudFlashes[0]); ++i) {
        const HUDFlash& flash = hudFlashes[i];
        if (strcmp(layout.lytName, flash.layout) != 0) continue;
        nw4r::lyt::Pane* pane = layout.GetPaneByName(flash.pane);
        if (pane == nullptr) continue;
        if (!IsHUDColorOn()) {
            RestoreColors(savedFlashes[i], pane, flash.isText, RESTORE_MATERIAL | RESTORE_PANE);
            continue;
        }
        SaveColors(savedFlashes[i], pane, flash.isText);
        pane->flag |= PANEFLAG_HUD_TINTED;
        if (!isRead) {
            UpdateHUDColor();
            UpdateHUDColor2();
            SetRGB(top, hudR, hudG, hudB);
            SetRGB(bottom, hudRR, hudGG, hudBB);
            isRead = true;
        }
        nw4r::lyt::Material* material = pane->GetMaterial();
        if (material != nullptr) {
            SetWhite(material->tevColours[0]); //where the glyphs or the arrow are dark
            SetWhite(material->tevColours[1]); //where they are bright
        }
        SetGradient(pane, flash.isText, top, bottom);
    }
}

//The base under a selected setting: the base of a scroller's value box, and of the option button the cursor is on or that is chosen.
//It shows the buttons' blurred checker texture in the HUD colors, like the game's buttons: its material maps the texture's dark squares
//to black (C0) and its bright squares to white (C1), where the layouts map them to two blues, so that the bright squares show its vertex
//colors as they are; those go from HUD Color (Top) at its top to (Bottom) at its bottom like a race HUD element. The texture is opaque, so the material's alphas (C1's) and the vertex alphas stay as they are
struct HUDBase {
    const char* layout;
    const char* pane;
};
static const HUDBase hudBases[] = {
    { "Scroller", "black_base" }, //the settings' scroller values (a dark layer dims it while the scroller isn't selected)
    { "RadioButton", "active_base" }, //the settings' option buttons
    { "PULSettingsTab", "active_base" }, //their tabs, a wide copy of them
    { "common_w024_rule_icon", "active_base" }, //the game's option buttons, which RadioButton copies
};
static SavedColors savedBases[sizeof(hudBases) / sizeof(hudBases[0])];

static void TintHUDBases(const MainLayout& layout) {
    for (u32 i = 0; i < sizeof(hudBases) / sizeof(hudBases[0]); ++i) {
        const HUDBase& base = hudBases[i];
        if (strcmp(layout.lytName, base.layout) != 0) continue;
        nw4r::lyt::Picture* picture = static_cast<nw4r::lyt::Picture*>(layout.GetPaneByName(base.pane));
        if (picture == nullptr) continue;
        if (!IsHUDTinted()) { //both White or HUD Colors off: the layouts' own blue
            RestoreColors(savedBases[i], picture, false, RESTORE_MATERIAL | RESTORE_PANE);
            continue;
        }
        SaveColors(savedBases[i], picture, false);
        picture->flag |= PANEFLAG_HUD_TINTED;
        nw4r::lyt::Material* material = picture->GetMaterial();
        if (material != nullptr) {
            GX::ColorS10& dark = material->tevColours[0];
            dark.r = 0;
            dark.g = 0;
            dark.b = 0;
            SetWhite(material->tevColours[1]);
        }
        UpdateHUDColor();
        UpdateHUDColor2();
        nw4r::ut::Color top;
        nw4r::ut::Color bottom;
        SetRGB(top, hudR, hudG, hudB);
        SetRGB(bottom, hudRR, hudGG, hudBB);
        SetGradient(picture, false, top, bottom);
    }
}

//The arrows: a scroller's (white with a blue edge) and the game's page arrows (khaki with a pale yellow edge). Their texture is white
//inside the arrow and black at its edge, so their material's white color (C1) is the inside and its black color (C0) the edge. They
//take HUD Color (Bottom): the inside that color, the edge a pale version of it like the page arrows' pale yellow, so that a dark color
//still shows an outline. No animation sets these colors (a dark copy over a scroller's arrow dims it while it isn't selected)
struct HUDArrow {
    const char* layout;
    const char* pane;
};
static const HUDArrow hudArrows[] = {
    { "common_w134_rule_rap_yaji_l", "chara" }, //a scroller's arrows
    { "common_w135_rule_rap_yaji_r", "chara" },
    { "common_w016_yajirushi_left", "color_yajirushi" }, //the game's page arrows
    { "common_w021_yajirushi_right", "color_yajirushi" },
};
static SavedColors savedArrows[sizeof(hudArrows) / sizeof(hudArrows[0])];
static const float ARROW_EDGE_WHITE = 0.8f; //how far the edge goes from HUD Color (Bottom) toward white

static void TintHUDArrows(const MainLayout& layout) {
    for (u32 i = 0; i < sizeof(hudArrows) / sizeof(hudArrows[0]); ++i) {
        const HUDArrow& arrow = hudArrows[i];
        if (strcmp(layout.lytName, arrow.layout) != 0) continue;
        nw4r::lyt::Pane* pane = layout.GetPaneByName(arrow.pane);
        if (pane == nullptr) continue;
        nw4r::lyt::Material* material = pane->GetMaterial();
        if (material == nullptr) continue;
        if (!IsHUDColorOn()) {
            RestoreColors(savedArrows[i], pane, false, RESTORE_MATERIAL);
            continue;
        }
        SaveColors(savedArrows[i], pane, false);
        pane->flag |= PANEFLAG_HUD_TINTED;
        UpdateHUDColor2();
        GX::ColorS10& inside = material->tevColours[1]; //the alphas stay: they cut the arrow out of its texture
        inside.r = hudRR;
        inside.g = hudGG;
        inside.b = hudBB;
        GX::ColorS10& edge = material->tevColours[0];
        edge.r = MixHUDChannel(hudRR, 255, ARROW_EDGE_WHITE);
        edge.g = MixHUDChannel(hudGG, 255, ARROW_EDGE_WHITE);
        edge.b = MixHUDChannel(hudBB, 255, ARROW_EDGE_WHITE);
    }
}

//The other lines with a light, by their panes' names (the pack's menus alone have them): "hud_line", around the main menu's boxes and the license
//windows, a picture like the bands'; "hud_window", around a message window, and "hud_glow", the light along the inside of a button's border,
//frames of one picture, so that each has one color at a time: with HUD colors it goes from HUD Color (Top) to (Bottom) and back, in step with
//the bands' change where it is on the screen
static bool hasTintedLines = false;
//on a layout's root pane (its flag's other free bit): it has none of these lines, so that they are looked for once and not in every frame of a race's whole HUD
static const u8 PANEFLAG_NO_LINES = 0x40;

static void TintHUDLines(const MainLayout& layout) {
    nw4r::lyt::Pane* root = layout.layout.rootPane;
    if (root == nullptr || (root->flag & PANEFLAG_NO_LINES) != 0) return;
    const bool isTinted = IsHUDTinted(); //also updates hudR to hudBB
    if (!isTinted && !hasTintedLines) return;
    bool hasLines = false;
    const LayoutUIControl& control = *reinterpret_cast<const LayoutUIControl*>(reinterpret_cast<const u8*>(&layout) - offsetof(LayoutUIControl, layout)); //every layout that comes here is a control's
    const float x = control.positionAndscale[3].position.x;
    static const char* const names[] = { "hud_line", "hud_glow", "hud_window", "hud_window_00", "hud_window_01" }; //the last two in the yes and no window
    for (u32 i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        nw4r::lyt::Pane* pane = layout.GetPaneByName(names[i]);
        if (pane == nullptr) continue;
        hasLines = true;
        if (!isTinted && (pane->flag & PANEFLAG_HUD_TINTED) == 0) continue; //never colored: nothing to give back
        if (i == 0) TintLinePicture(*static_cast<nw4r::lyt::Picture*>(pane), isTinted, 0.0f); //its place in the root pane, which has the control's
        else {
            nw4r::lyt::Material* frame = static_cast<nw4r::lyt::Window*>(pane)->GetFrameMaterial(0);
            if (frame == nullptr) continue;
            nw4r::ut::Color color;
            SetMixedHUDColor(color, GetWave(x + pane->trans.x));
            const u8 mixed[3] = { color.r, color.g, color.b };
            const u8* light = isTinted ? mixed : lineLight;
            const u8* line = isTinted ? mixed : i == 1 ? lineLight : lineCore;
            GX::ColorS10& dark = frame->tevColours[0]; //the alphas stay
            GX::ColorS10& bright = frame->tevColours[1];
            if (i != 1) { //the picture of a button's light is white all over: its black color stays black
                dark.r = light[0];
                dark.g = light[1];
                dark.b = light[2];
            }
            bright.r = line[0];
            bright.g = line[1];
            bright.b = line[2];
        }
        if (isTinted) {
            pane->flag |= PANEFLAG_HUD_TINTED;
            hasTintedLines = true;
        }
        else pane->flag &= ~PANEFLAG_HUD_TINTED;
    }
    if (!hasLines) root->flag |= PANEFLAG_NO_LINES;
}

//the layouts outside races that take the HUD colors: the menu bands, the line under the settings rows, the main menu buttons' borders, the lines
//around boxes, windows and buttons with their light, the flashes and the arrows (the selected settings' bases are colored after the animations, see AnimateAndApplyHUDColors)
static void ApplyHUDColors(const MainLayout& layout) {
    if (IsMenuBandLayout(layout.lytName)) TintMenuBand(layout);
    else {
        if (IsRuleRowLayout(layout.lytName)) TintRuleRowLine(layout);
        TintMainMenuButtonBorder(layout);
        TintHUDLines(layout);
        TintHUDFlashes(layout);
        TintHUDArrows(layout);
    }
}

//A row's name turns from gray blue to ice blue while the row is selected: the rows' animations set its material's white color (C1, which
//the glyphs take) every frame, after OnUpdate, when LayoutUIControl::Draw animates the layout. Right after that, this turns the ice blue
//into the HUD colors: how far the white color has gone from the one to the other, read from its red, is how far its text colors go from white
//to HUD Color (Top) at the top and (Bottom) at the bottom, while the white color goes from gray to white so that they show as they are
struct RowNameColor {
    u8 free[3]; //common_w023_rule_menu's text, its white color while not selected
    u8 selectedRed; //and the red of the one while it is
};
static const RowNameColor rowNameColors[2] = { { { 160, 182, 214 }, 196 }, { { 150, 140, 128 }, 255 } }; //the pack's blues, and the yellows of the game's and most players' menus

static SavedColors savedRowName;

static void TintSelectedRowName(const MainLayout& layout) {
    if (!IsRuleRowLayout(layout.lytName)) return;
    nw4r::lyt::Pane* name = layout.GetPaneByName("text");
    if (name == nullptr) return;
    nw4r::lyt::Material* material = name->GetMaterial();
    if (material == nullptr) return;
    if (!IsHUDColorOn()) { //its white color is the animation's again from this frame on
        RestoreColors(savedRowName, name, true, RESTORE_PANE);
        return;
    }
    SaveColors(savedRowName, name, true);
    name->flag |= PANEFLAG_HUD_TINTED;
    GX::ColorS10& white = material->tevColours[1];
    const RowNameColor& color = rowNameColors[white.b > white.r ? 0 : 1]; //from the one to the other, the blues have more blue and the yellows more red
    float selected = static_cast<float>(white.r - color.free[0]) / (color.selectedRed - color.free[0]);
    if (selected < 0.0f) selected = 0.0f;
    else if (selected > 1.0f) selected = 1.0f;
    white.r = MixHUDChannel(color.free[0], 255, selected);
    white.g = MixHUDChannel(color.free[1], 255, selected);
    white.b = MixHUDChannel(color.free[2], 255, selected);
    UpdateHUDColor();
    UpdateHUDColor2();
    nw4r::ut::Color top;
    nw4r::ut::Color bottom;
    SetRGB(top, MixHUDChannel(255, hudR, selected), MixHUDChannel(255, hudG, selected), MixHUDChannel(255, hudB, selected));
    SetRGB(bottom, MixHUDChannel(255, hudRR, selected), MixHUDChannel(255, hudGG, selected), MixHUDChannel(255, hudBB, selected));
    SetGradient(name, true, top, bottom);
}

//The Wii Remote pointer: its player color animation sets the color of the hand (its material's white color, C1, the outline being C0),
//of its trail and of the player tab under the hand (around the square that shows the player) every frame, when it is drawn. Right after
//that, player 1's hand and trail take HUD Color (Bottom) and its tab HUD Color (Top); the other players' pointers keep their colors, so
//that the players can tell them apart
static bool IsPointerLayout(const char* layoutName) {
    return strcmp(layoutName, "pointing_cursor") == 0 || strcmp(layoutName, "pointing_cursor_race") == 0; //menus, races
}

//Luminous's hand took the place of the game's arrow in the pointer's layout. The arrow's tip is in the middle of its picture, and the layout puts that on the spot the
//pointer aims at. The hand's finger is further left in its picture, at 22.5 of 64 pixels, so its tip was 9.5 units beside the spot, and it turned around the spot and
//not around its tip (the user, 2027-01-01: "yes fix the luminous hand cursor in the next beta"). Now each of its pictures (the hand, its shadow and the trail in the
//menus) shows itself that much further right in its frame: nothing of the hand is cut off there. The player tab on its wrist goes along with it.
//Only for a picture of the hand's size: the game's arrow, also one that somebody has in My Stuff, is 80 pixels wide and stays where it is
static bool MoveHandPicture(nw4r::lyt::Pane* pane, float shift) {
    if (pane == nullptr) return false;
    nw4r::lyt::Material* material = pane->GetMaterial();
    if (material == nullptr || material->GetTexMapAry()->width != 64) return false;
    nw4r::lyt::detail::TexCoordAry& texCoords = static_cast<nw4r::lyt::Picture*>(pane)->texCoords;
    if (texCoords.usedSize == 0) return false;
    Vec2* corners = reinterpret_cast<Vec2*>(texCoords.data);
    for (u32 i = 0; i < 4; ++i) corners[i].x -= shift;
    return true;
}

static void LoadPointer(DpdPointerControl& pointer, u8 idx) {
    pointer.Load(idx);
    static const float shift = 0.5f - 22.5f / 64.0f; //of the picture's width
    nw4r::lyt::Pane* hand = pointer.layout.GetPaneByName("yajirushi_parts");
    if (!MoveHandPicture(hand, shift)) return;
    MoveHandPicture(pointer.yajirushi_sha, shift);
    for (u32 i = 0; i < 15; ++i) MoveHandPicture(pointer.locus0x[i], shift); //none in a race
    pointer.indicator_null->trans.x += shift * hand->size.x; //the tab
    pointer.rk_cursor = nullptr; //the trail in a race, an effect of the game's: a yellow arrow, which stood behind the hand. The game asks for it everywhere, as menus have none
}
kmCall(0x805c966c, LoadPointer); //Pages::DpdPointer::OnInit, for each of the four pointers

static void SetBrightColor(nw4r::lyt::Pane* pane, u8 red, u8 green, u8 blue) {
    if (pane == nullptr) return;
    nw4r::lyt::Material* material = pane->GetMaterial();
    if (material == nullptr) return;
    GX::ColorS10& bright = material->tevColours[1];
    bright.r = red;
    bright.g = green;
    bright.b = blue; //the alpha stays: the trail fades out with it
}

static void TintPointer(const MainLayout& layout) {
    if (!IsPointerLayout(layout.lytName) || !IsHUDColorOn()) return;
    const DpdPointerControl& pointer = *reinterpret_cast<const DpdPointerControl*>(reinterpret_cast<const u8*>(&layout)
        - offsetof(LayoutUIControl, layout)); //every pointer layout is a DpdPointerControl's
    if (pointer.idx != 0) return;
    UpdateHUDColor();
    UpdateHUDColor2();
    SetBrightColor(layout.GetPaneByName("yajirushi_parts"), hudRR, hudGG, hudBB);
    char trailPart[0x10];
    for (u32 i = 0; i < 15; ++i) { //locus00 to locus14, which the race pointer doesn't have
        snprintf(trailPart, sizeof(trailPart), "locus%02d", i);
        SetBrightColor(layout.GetPaneByName(trailPart), hudRR, hudGG, hudBB);
    }
    SetBrightColor(layout.GetPaneByName("base"), hudR, hudG, hudB); //the tab; its slots stay black (C0) and its outline white
}

//A scroller's arrows have a gold border. UpDownControl::Update gives it the HUD colors like the option buttons' frames, but the arrows'
//Loop animation (fuchi_check_loop, which scrolls the border's pattern) also keys its material colors, to white and pale yellow, and it
//is applied after, when the control is drawn. Right after that, the border takes again what the game gives the frames (GetHUDColor):
//HUD Color (Bottom) where the pattern is dark (C0) and (Top) where it is bright (C1), alphas included, as the game copies them.
//The same goes for the frame of the settings' corner button (SettingsPanel's PlaceCornerFrame), which is the game's Back: its animation
//keys white and a pale green, the only button with those, so there the frames' colors come back with the HUD colors off too
static void SetColor(GX::ColorS10& color, const RGBA16& from) {
    color.r = from.red;
    color.g = from.green;
    color.b = from.blue;
    color.a = from.alpha;
}

static void TintAnimatedBorder(const MainLayout& layout) {
    if (strcmp(layout.lytName, "common_w008_back") != 0) {
        if (strcmp(layout.lytName, "common_w134_rule_rap_yaji_l") != 0 && strcmp(layout.lytName, "common_w135_rule_rap_yaji_r") != 0) return;
        if (!IsHUDColorOn()) return;
    }
    nw4r::lyt::Pane* border = layout.GetPaneByName("fuchi_pattern");
    if (border == nullptr) return;
    nw4r::lyt::Material* material = border->GetMaterial();
    if (material == nullptr) return;
    RGBA16 dark;
    RGBA16 bright;
    GetSlotHUDColor(0, &dark, &bright); //the HUD colors, or the game's for its first player
    SetColor(material->tevColours[0], dark);
    SetColor(material->tevColours[1], bright);
}

//LayoutUIControl::Draw applies the control's animations to its layout, then draws it: colors that the animations set go here, and the
//selected settings' bases, whose settings copies take other layouts' animations, so that none can change them before they are drawn
static void AnimateAndApplyHUDColors(MainLayout* layout) {
    layout->Animate(); //the call this replaces
    TintSelectedRowName(*layout);
    TintPointer(*layout);
    TintAnimatedBorder(*layout);
    TintHUDBases(*layout);
}
kmCall(0x8063dc4c, AnimateAndApplyHUDColors);

//every control goes through ControlLoader::Load; this colors a band or a row's line as soon as its layout is built, before it is first drawn
static void LoadMessagesAndApplyHUDColors(ControlLoader* loader, BRCTRVariant* variant) {
    loader->LoadMessages(variant); //the call this replaces
    ApplyHUDColors(loader->layoutUIControl->layout);
}
kmCall(0x805c2df8, LoadMessagesAndApplyHUDColors);

//LayoutUIControl::Update calls the control's OnUpdate every frame. The bands and the rows' lines follow the HUD color settings from
//there, so they change as soon as a color does, like the menu buttons (which ask for the HUD colors in their own Update every frame)
static void OnUpdateAndApplyHUDColors(LayoutUIControl* control) {
    control->OnUpdate(); //the virtual call this replaces
    ApplyHUDColors(control->layout);
}
kmCall(0x8063db20, OnUpdateAndApplyHUDColors);
}  // namespace UI
}  // namespace Pulsar