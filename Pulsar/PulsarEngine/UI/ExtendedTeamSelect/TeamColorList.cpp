#include <UI/ExtendedTeamSelect/TeamColorList.hpp>
#include <UI/ExtendedTeamSelect/ExtendedTeamSelect.hpp>
#include <UI/EventTable/KeyboardPage.hpp>
#include <core/System/SystemManager.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <core/nw4r/lyt/Pane.hpp>

//small rather than fast: the code counts against what the mod may take at startup; none of this is time critical
#pragma optimize_for_size on

namespace Pulsar {
namespace UI {

//the keys' colors, row by row: a color next to the ones like it
static const u32 columnCount = 5;
static const u8 order[TeamColorList::keyCount] ={
    TEAM_RED, TEAM_ORANGE, TEAM_GOLD, TEAM_YELLOW, TEAM_OLIVE,
    TEAM_GREEN, TEAM_EMERALD, TEAM_CYAN, TEAM_DIAMOND, TEAM_BLUE,
    TEAM_PURPLE, TEAM_LAVENDER, TEAM_PINK, TEAM_WHITE, TEAM_BLACK
};

//Places and sizes on the screen's own scale (608 wide in 4:3, 832 in 16:9)
static const float widePitch = 150.0f; //from key to key
static const float narrowPitch = 115.0f; //in 4:3
static const float rowPitch = 74.0f;
static const float keyGap = 6.0f;
static const float firstRowY = 52.0f;
static const float freeScale = 0.9f; //of a key without the cursor
static const float wideFontX = 28.0f;
static const float narrowFontX = 21.5f;
static const float fontShape = 40.0f / 32.9f; //the game's font: that much taller than wide
static const float listedRowY = 122.0f; //the player's row

static const u32 fadeFrames = 8;
static const u32 lightFrames = 6;
static const u32 darkest = 176; //of 256: a face without the cursor on it

TeamColorList::TeamColorList() : team(TEAM_COUNT), isOpen(false), framesOpen(0) {
    for(u32 i = 0; i < keyCount; ++i) this->light[i] = 0;
}

ExtendedTeamID TeamColorList::GetTeam(const PushButton& key) {
    const u32 idx = key.buttonId;
    return idx < keyCount ? static_cast<ExtendedTeamID>(order[idx]) : TEAM_COUNT;
}

//Its Init, which runs after the page's OnActivate, gives the manipulator the button's own bitfield again: both of them
void TeamColorList::SetReachable(PushButton& button, bool isReachable) {
    button.manipulator.inaccessible = !isReachable;
    button.SetPlayerBitfield(isReachable ? 1 : 0);
}

bool TeamColorList::IsOnArrow(const ControlsManipulatorManager& manager, const PushButton* arrows) {
    for(u32 i = 0; i < 12; ++i) if(manager.holders[0].curManipulator == &arrows[i].manipulator) return true;
    return false;
}

void TeamColorList::PlaceRow(LayoutUIControl& row, const Vec3& home, bool isAboveKeys) {
    Vec3& place = row.positionAndscale[0].position;
    const float x = isAboveKeys ? 0.0f : home.x;
    const float y = isAboveKeys ? listedRowY : home.y;
    if(place.x == x && place.y == y) return;
    place.x = x;
    place.y = y;
    row.CalcPositions();
}

UIControl* TeamColorList::LoadKey(Page& page, u32 controlId, u32 idx, const PtmfHolder_2A<Page, void, PushButton&, u32>& onPick) {
    TextBoxChars chars(16); //the longest name is "Lavender": not the usual 147 characters a text box (UI.hpp)
    PushButton& key = this->keys[idx];
    page.AddControl(controlId, key, 0);
    key.Load(UI::buttonFolder, "NumberPadKeyboard", "Key1", 1, 0, false);
    key.buttonId = idx;
    key.SetOnClickHandler(onPick, 0);
    const bool isWide = SystemManager::sInstance->isWideScreen == 1;
    const float pitch = isWide ? widePitch : narrowPitch;
    const float fontX = isWide ? wideFontX : narrowFontX;
    Keyboard::ShapeKey(key, (pitch - keyGap) / freeScale, (rowPitch - keyGap) / freeScale, pitch, rowPitch, fontX, fontX * fontShape);
    Keyboard::PlaceKey(key, (static_cast<float>(idx % columnCount) - (columnCount - 1) / 2.0f) * pitch,
        firstRowY - rowPitch * static_cast<float>(idx / columnCount));
    key.SetMessage(BMG_EXTENDEDTEAMS_COLOR_NAME + order[idx]);
    //White letters with a black edge on every color. The key's animations give them other colors; they find the text's material by its name
    nw4r::lyt::Pane* text = key.layout.GetPaneByName("text");
    nw4r::lyt::Material* material = text != nullptr ? text->GetMaterial() : static_cast<nw4r::lyt::Material*>(nullptr);
    if(material != nullptr) {
        material->UnbindAllAnimation();
        material->name[0] = 'n';
        material->tevColours[0].r = material->tevColours[0].g = material->tevColours[0].b = 0;
        material->tevColours[1].r = material->tevColours[1].g = material->tevColours[1].b = 255;
    }
    this->ColorKey(idx);
    key.isHidden = true;
    SetReachable(key, false);
    return &key;
}

void TeamColorList::ColorKey(u32 idx) {
    nw4r::lyt::Pane* face = this->keys[idx].layout.GetPaneByName("black_base");
    if(face == nullptr) return;
    u8 r, g, b;
    ExtendedTeamSelect::GetTeamColor(static_cast<ExtendedTeamID>(order[idx]), r, g, b);
    const u32 shade = darkest + (256 - darkest) * this->light[idx] / lightFrames;
    nw4r::lyt::Material* material = face->GetMaterial();
    for(u32 i = 0; i < 2; ++i) {
        material->tevColours[i].r = r * shade >> 8;
        material->tevColours[i].g = g * shade >> 8;
        material->tevColours[i].b = b * shade >> 8;
    }
}

void TeamColorList::Open(ExtendedTeamID team) {
    this->team = team;
    this->isOpen = true;
    this->framesOpen = 0;
    u32 first = 0;
    for(u32 i = 0; i < keyCount; ++i) {
        if(order[i] == team) first = i;
        this->keys[i].isHidden = false;
        SetReachable(this->keys[i], true);
    }
    this->keys[first].Select(0);
    this->Update();
}

void TeamColorList::Close() {
    this->isOpen = false;
    for(u32 i = 0; i < keyCount; ++i) {
        this->keys[i].isHidden = true;
        SetReachable(this->keys[i], false);
    }
}

void TeamColorList::Update() {
    if(!this->isOpen) return;
    if(this->framesOpen <= fadeFrames) {
        const u8 opacity = static_cast<u8>(255 * this->framesOpen / fadeFrames);
        for(u32 i = 0; i < keyCount; ++i) {
            this->keys[i].positionAndscale[0].opacity = opacity;
            this->keys[i].CalcPositions();
        }
        ++this->framesOpen;
    }
    for(u32 i = 0; i < keyCount; ++i) {
        const bool isSelected = this->keys[i].IsSelected();
        if(isSelected && this->light[i] < lightFrames) ++this->light[i];
        else if(!isSelected && this->light[i] > 0) --this->light[i];
        else continue;
        this->ColorKey(i);
    }
}

ExtendedTeamID TeamColorList::GetShownTeam() const {
    for(u32 i = 0; i < keyCount; ++i) if(this->keys[i].IsSelected()) return static_cast<ExtendedTeamID>(order[i]);
    return this->team;
}

}//namespace UI
}//namespace Pulsar
