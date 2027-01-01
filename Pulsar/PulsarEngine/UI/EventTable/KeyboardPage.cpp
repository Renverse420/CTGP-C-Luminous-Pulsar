#include <UI/EventTable/KeyboardPage.hpp>
#include <UI/EventTable/EventTable.hpp>
#include <UI/EventTable/RoomTable.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <core/System/SystemManager.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <core/nw4r/lyt/TextBox.hpp>
#include <Dolphin/DolphinIOS.hpp>

//small rather than fast: the code counts against what the mod may take at startup (boot-memory note); none of this is time critical
#pragma optimize_for_size on

namespace Pulsar {
namespace UI {

static_assert(RoomTable::maxNameLength <= Keyboard::maxLength, "Keyboard: the table's names");

//the number pad's, for a digit and for Delete
static const SoundIDs SOUND_ID_KEYBOARD_LETTER = static_cast<SoundIDs>(0x17);
static const SoundIDs SOUND_ID_KEYBOARD_DELETE = static_cast<SoundIDs>(0x18);

/*The game draws a letter in the color whose number stands at its place in the text's list (Text::GlyphParams), but it writes that number only for letters of its plain fonts. A symbol of the
colored ones (0xF000 and up) kept what the letter before it at that place had. Where the caret had just been, blinked out (number 8, clear), the symbol wasn't drawn until something else stood there: "some dont show
on the ingame keyboard when you press them and only shows once you confirm the name" (2026-12-31). Now every letter gets its number; the colored fonts don't use it for anything but the clear one*/
kmWrite32(0x805d01c4, 0x60000000); //Text::GlobalHandler::SetCharacter: nop, was a branch around the line that writes it

//Every one of them is in the game's fonts and in the Korean game's. gb.hlorenzi.com reads names with the first three sets (the table's QR
//code); for the game's own symbols it gets plain signs (RoomTable's link). GetCharacter makes the capital letters
const u16 Keyboard::characters[SET_COUNT][characterCount] ={
    {
        '1', '2', '3', '4', '5', '6', '7', '8', '9', '0',
        'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p',
        'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', '-',
        'z', 'x', 'c', 'v', 'b', 'n', 'm', '.', '_', '\''
    },
    {
        '!', '?', '&', '@', '#', '%', '$', '*', '+', '=',
        '(', ')', '[', ']', '{', '}', '<', '>', '/', '\\',
        ':', ';', ',', '.', '"', '\'', '`', '^', '~', '|',
        '_', '-', 0x2605, 0x2606, 0x266A, 0x221E, 0x25C6, 0x25CF, 0x25B2, 0xB0 //black star, white star, note, infinity, diamond, circle, triangle, degree
    },
    {
        0xE0, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, //a, ae, c, e
        0xEA, 0xEB, 0xEC, 0xED, 0xEE, 0xEF, 0xF1, 0xF2, 0xF3, 0xF4, //e, i, n, o
        0xF5, 0xF6, 0xF8, 0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFF, 0x153, //o, u, y, oe
        0xDF, 0xA1, 0xBF, 0xAB, 0xBB, 0xBA, 0xAA, 0xB7, 0x2122, 0xA9 //sharp s, the Spanish marks, angle quotes, ordinals, middle dot, (tm), (c)
    },
    {
        0xE000, 0xE001, 0xE002, 0xE003, 0xE004, 0xE005, 0xE006, 0xE010, 0xE011, 0xE06B, //A, B, X, Y, L, R, D-pad, !, ?, item box
        0xE008, 0xE00B, 0xE00A, 0xE009, 0xE00C, 0xE00D, 0xE00E, 0xE00F, 0xE007, 0xE013, //four faces, sun, cloud, umbrella, snowman, clock, phone
        0xE017, 0xE016, 0xE015, 0xE018, 0xE01A, 0xE01B, 0xE01C, 0xE019, 0xE028, 0xE014, //heart, diamond, spade, club, four arrows, cross, plus
        0xF061, 0xF062, 0xF063, 0xF06D, 0xF06A, 0xF06B, 0xF06C, 0xE068, 0xE069, 0xE06A //one to three stars, crown, three trophies, er, re, e
    },
    {
        0xF064, 0xF065, 0xF066, 0xF067, 0xF074, 0xF075, 0xF076, 0xF077, 0xF068, 0xF069, //wheels without and with stars, twice, balloons
        0xF030, 0xF031, 0xF034, 0xF035, 0xF038, 0xF039, 0xF03C, 0xF03D, 0xF041, 0xF043, //the controllers' buttons, large and small
        0xF044, 0xF047, 0xF050, 0xF058, 0xF05E, 0xF05F, 0xF078, 0xF079, 0xF07A, 0xF07B, //more of them, A to E
        0xF07C, 0xF000, 0xF100, 0xF103, 0xE012, 0x30C4, 0x30B7, 0x2234, 0x3010, 0x3011 //?, ???, no light, letter, tsu, shi, therefore, black brackets
    },
    {
        0xF108, 0xF10C, 0xF110, 0xF114, 0xF118, 0xF11C, 0xF120, 0xF124, 0xF128, 0xF12C, //player 1: on a Wii Remote and at a GameCube port; orange, blue, pink, green, white
        0xF109, 0xF10D, 0xF111, 0xF115, 0xF119, 0xF11D, 0xF121, 0xF125, 0xF129, 0xF12D,
        0xF10A, 0xF10E, 0xF112, 0xF116, 0xF11A, 0xF11E, 0xF122, 0xF126, 0xF12A, 0xF12E,
        0xF10B, 0xF10F, 0xF113, 0xF117, 0xF11B, 0xF11F, 0xF123, 0xF127, 0xF12B, 0xF12F
    },
    {
        0x2461, 0x2462, 0x2463, 0x2464, 0x2465, 0x2466, 0x2467, 0x2468, 0x2469, 0x2460, //1 to 9, 0
        0x246E, 0x246D, 0x246A, 0x246B, 0x246C, 0x2190, 0x2191, 0x2193, 0x2192, 0x266D, //plus, minus, colon, comma, slash, arrows, flat
        0x25CB, 0x25CE, 0x25A1, 0x25A0, 0x25C7, 0x25B3, 0x25BD, 0x25BC, 0x203B, 0x2022, //circles, squares, diamond, triangles, reference mark, dot
        0x20AC, 0xA3, 0xA5, 0xA2, 0xA7, 0xAE, 0xD7, 0xF7, 0xB1, 0x2026 //euro, pound, yen, cent, section, (r), times, divided by, plus minus, dots
    }
};
//what the two switches show: what they lead to
static const wchar_t* const lettersLabels[2] ={ L"abc", L"ABC" };
static const wchar_t signsLabel[] = L"#+=";
static const u16 accentsLabels[2][4] ={ { 0xE0, 0xE9, 0xF1, 0 }, { 0xC0, 0xC9, 0xD1, 0 } }; //a, e and n with their accents, small and capital
static const u16 symbolsLabel[] ={ 0xE008, 0xE017, 0 }; //a face and a heart
static const u16 coloredLabel[] ={ 0xF064, 0xF078, 0 }; //a wheel and the A
static const u16 lightsLabel[] ={ 0xF108, 0xF114, 0 }; //a player's lights
static const u16 digitsLabel[] ={ 0x2461, 0x2462, 0x2463, 0 };

//Places and sizes on the screen's own scale (608 wide in 4:3, 832 in 16:9). A key is drawn at 0.9 of its size while the cursor isn't on it,
//which leaves keyGap between two; its touch pane has that scale always
static const float widePitch = 66.0f; //from key to key in 16:9
static const float narrowPitch = 54.0f; //in 4:3
static const float rowPitch = 50.0f;
static const float keyGap = 4.0f;
static const float freeScale = 0.9f;
static const float firstRowY = 84.0f;
static const float boxY = 141.0f;
static const float boxHeight = 45.0f;
static const float boxColumns = 8.0f; //its width, in keys
static const float letterFontX = 32.9f; //the game's font: 0.8225 as wide as it is tall
static const float letterFontY = 40.0f;
static const float labelFontX = 24.7f; //"Delete" and the other wide keys'
static const float labelFontY = 30.0f;
//the wide keys', from the left, in columns: their center, their width, the first column under which they lie
struct WideKey {
    float center;
    float width;
};
static const WideKey wideKeys[] ={ { 0.75f, 1.5f }, { 2.25f, 1.5f }, { 4.5f, 3.0f }, { 7.0f, 2.0f }, { 9.0f, 2.0f } };
static const u8 wideKeyOfColumn[] ={ 0, 0, 1, 2, 2, 2, 3, 3, 4, 4 };
static const u8 columnOfWideKey[] ={ 0, 2, 4, 6, 8 };

static const u32 blinkFrames = 30;

static bool IsWideScreen() {
    return SystemManager::sInstance->isWideScreen == 1;
}

static float GetPitch() {
    return IsWideScreen() ? widePitch : narrowPitch;
}

//---------------- the number pad's key in other sizes ----------------

//common_w044_id_key's panes around its middle, for a key 156 wide and 45 tall (its outline's size), and how much each moves and grows with
//every unit the key gets wider and taller. None of its animations touches a place or a size
struct KeyPane {
    const char* name;
    float x;
    float y;
    float width;
    float height;
    float moveX;
    float moveY;
    float growX;
    float growY;
};
static const float layoutWidth = 156.0f;
static const float layoutHeight = 45.0f;
static const KeyPane keyPanes[] ={
    { "shadow", 0.78f, -7.0f, 150.0f, 45.0f, 0.0f, 0.0f, 1.0f, 1.0f },
    { "fuchi_black", 0.0f, 0.0f, 156.0f, 45.0f, 0.0f, 0.0f, 1.0f, 1.0f },
    { "fuchi_pattern", 0.0f, 0.0f, 150.0f, 42.0f, 0.0f, 0.0f, 1.0f, 1.0f },
    { "black_base", 0.0f, -18.0f, 146.0f, 36.0f, 0.0f, -0.5f, 1.0f, 1.0f }, //from here on their edges: this one's bottom
    { "color_down", 0.0f, 0.0f, 156.0f, 45.0f, 0.0f, 0.0f, 1.0f, 1.0f },
    { "shadow_top", 0.0f, 19.5f, 150.0f, 10.0f, 0.0f, 0.5f, 1.0f, 0.0f },
    { "shadow_botom", 0.0f, -19.5f, 150.0f, 18.0f, 0.0f, -0.5f, 1.0f, 0.0f },
    { "hight_light", -75.0f, 0.0f, 2.0f, 20.0f, -0.5f, 0.0f, 0.0f, 0.5f },
    { "hight_light_00", 71.0f, 0.0f, 142.0f, 20.0f, 0.5f, 0.0f, 1.0f, 0.5f },
    { "hight_light_01", 75.0f, 0.0f, 2.0f, 20.0f, 0.5f, 0.0f, 0.0f, 0.5f }
};
static const char* const keyTexts[] ={ "text_shadow", "text", "text_light_01", "text_light_02" };
static const float layoutFontY = 51.0f;
static const float textY = 1.11f; //the text's middle, and its shadow's under it, for that font
static const float shadowY = -4.44f;
static const float textMargin = 6.0f; //left free on each side

//A key's texts for letters of that size. up: moved up by that much
static void ShapeText(LayoutUIControl& key, float width, float fontX, float fontY, float up) {
    const float textScale = fontY / layoutFontY;
    for(u32 i = 0; i < sizeof(keyTexts) / sizeof(keyTexts[0]); ++i) {
        nw4r::lyt::TextBox* text = static_cast<nw4r::lyt::TextBox*>(key.layout.GetPaneByName(keyTexts[i]));
        if(text == nullptr) continue;
        text->trans.y = (i == 0 ? shadowY : textY) * textScale + up;
        text->size.x = width - textMargin * 2.0f;
        text->size.z = fontY + 2.0f; //the game squeezes a line that is taller than its box
        text->fontSizeX = fontX;
        text->fontSizeY = fontY;
    }
}

//The players' lights and ??? are twice as wide as the other letters (the game's indicator font: 89 by 50), and in the lights' picture the upper third is empty. A text squeezes them to the width
//of a letter, but a key has room for their real shape
static bool IsWideSign(u16 character) { return character >= 0xF100 && character < 0xF200; }
static const float wideSignShape = 50.0f / 89.0f;
static const float lightsUp = 0.17f;

void Keyboard::ShapeKey(LayoutUIControl& key, float width, float height, float touchWidth, float touchHeight, float fontX, float fontY) {
    const float wider = width - layoutWidth;
    const float taller = height - layoutHeight;
    for(u32 i = 0; i < sizeof(keyPanes) / sizeof(keyPanes[0]); ++i) {
        const KeyPane& part = keyPanes[i];
        nw4r::lyt::Pane* pane = key.layout.GetPaneByName(part.name);
        if(pane == nullptr) continue;
        pane->trans.x = part.x + part.moveX * wider;
        pane->trans.y = part.y + part.moveY * taller;
        pane->size.x = part.width + part.growX * wider;
        pane->size.z = part.height + part.growY * taller; //VEC2's second member is z here
    }
    ShapeText(key, width, fontX, fontY, 0.0f);
    nw4r::lyt::Pane* touch = key.layout.GetPaneByName("touch");
    if(touch != nullptr) {
        touch->size.x = touchWidth / freeScale;
        touch->size.z = touchHeight / freeScale;
    }
}

void Keyboard::PlaceKey(UIControl& key, float x, float y) {
    PositionAndScale& place = key.positionAndscale[0];
    place.position.x = IsWideScreen() ? x * (608.0f / 832.0f) : x; //16:9 spreads the controls' places, not the controls
    place.position.y = y;
    place.position.z = 0.0f;
    place.scale.x = 1.0f;
    place.scale.z = 1.0f;
    key.CalcPositions();
}

bool Keyboard::IsRepeated(u32 pressTime, u32 slow, u32 fast) {
    const s32 held = static_cast<s32>(pressTime); //in frames, -1 while it isn't pressed
    if(held <= 0) return held == 0;
    if(held < 20) return false;
    return held < 90 ? (held - 20) % slow == 0 : held % fast == 0;
}

//---------------- the page ----------------

Keyboard::Keyboard() : onPickHandler(nullptr), returnPageId(PAGE_NONE), length(0), maxLetters(maxLength), set(SET_LETTERS), isUpper(true),
    isCaseAutomatic(true), column(0), isClosing(false), isCaretShown(true), framesToBlink(0) {
    externControlCount = KEY_COUNT;
    internControlCount = 1; //the box
    hasBackButton = true;
    extraControlNumber = 0;
    extraControlype = 0; //no models (Menu::OnInit)
    curMovieCount = 0; //no movies (Menu::OnActivate)
    controlSources = 2; //the title and the bottom bar
    titleBmg = 0;
    nextPageId = PAGE_NONE;
    prevPageId = PAGE_NONE;
    nextSection = SECTION_NONE;
    movieStartFrame = -1;
    isLocked = false;
    activePlayerBitfield = 1;
    controlCount = 0;
    text[0] = 0;
    for(u32 i = 0; i < characterCount; ++i) labels[i][0] = labels[i][1] = 0;

    onButtonClickHandler.subject = this;
    onButtonClickHandler.ptmf = &Keyboard::OnKeyClick;
    onButtonSelectHandler.subject = this;
    onButtonSelectHandler.ptmf = &Keyboard::OnButtonSelect;
    onButtonDeselectHandler.subject = this;
    onButtonDeselectHandler.ptmf = &Keyboard::OnButtonDeselect;
    onBackPressHandler.subject = this;
    onBackPressHandler.ptmf = &Keyboard::OnBackPress;
    onBackButtonClickHandler.subject = this;
    onBackButtonClickHandler.ptmf = &Keyboard::OnBackButtonClick;
    onStartPressHandler.subject = this;
    onStartPressHandler.ptmf = &Keyboard::OnStartPress;
    onHandledPressHandler.subject = this;
    onHandledPressHandler.ptmf = &Keyboard::OnHandledPress;

    this->controlsManipulatorManager.Init(1, false);
    this->SetManipulatorManager(this->controlsManipulatorManager);
    this->controlsManipulatorManager.SetGlobalHandler(BACK_PRESS, this->onBackPressHandler, false, false);
    this->controlsManipulatorManager.SetGlobalHandler(START_PRESS, this->onStartPressHandler, false, false);
    this->controlsManipulatorManager.SetGlobalHandler(SWITCH_PRESS, this->onHandledPressHandler, false, false);
    for(int action = UP_PRESS; action <= RIGHT_PRESS; ++action) { //with a handler for them, the game doesn't move the cursor itself
        this->controlsManipulatorManager.SetGlobalHandler(static_cast<Action>(action), this->onHandledPressHandler, false, false);
    }
}

void Keyboard::Prepare(u32 titleBmg, const wchar_t* text, u32 maxLetters, u32 returnPageId, const PtmfHolderBase_1A<void, const wchar_t*>& onPick) {
    this->titleBmg = titleBmg;
    this->maxLetters = maxLetters < maxLength ? maxLetters : maxLength;
    this->returnPageId = returnPageId;
    this->onPickHandler = &onPick;
    this->length = 0;
    while(this->length < this->maxLetters && text[this->length] != 0) {
        this->text[this->length] = text[this->length];
        ++this->length;
    }
    this->text[this->length] = 0;
}

UIControl* Keyboard::CreateExternalControl(u32 id) {
    TextBoxChars chars(8); //a character, "Delete": not the usual 147 a text box (UI.hpp)
    PushButton& key = this->keys[id];
    this->AddControl(this->controlCount++, key, 0);
    key.Load(UI::buttonFolder, "NumberPadKeyboard", "Key1", this->activePlayerBitfield, 0, false);
    const bool isWide = id >= characterCount;
    const float pitch = GetPitch();
    const float width = isWide ? wideKeys[id - characterCount].width * pitch : pitch;
    const float center = isWide ? wideKeys[id - characterCount].center : id % columnCount + 0.5f;
    ShapeKey(key, (width - keyGap) / freeScale, (rowPitch - keyGap) / freeScale, width, rowPitch, isWide ? labelFontX : letterFontX,
        isWide ? labelFontY : letterFontY);
    PlaceKey(key, (center - columnCount / 2.0f) * pitch, firstRowY - rowPitch * static_cast<float>(id / columnCount < characterRows ? id / columnCount : characterRows));
    if(id == KEY_SPACE) key.SetMessage(BMG_KEYBOARD_SPACE);
    else if(id == KEY_DELETE) key.SetMessage(BMG_NUMBERPAD_DELETE);
    else if(id == KEY_OK) key.SetMessage(BMG_NUMBERPAD_OK);
    return &key;
}

//The text's box: a key that isn't one, as bright as a key with the cursor on it
UIControl* Keyboard::CreateControl(u32 id) {
    if(id != 0) return nullptr;
    TextBoxChars chars(maxLength + 8); //the text and the caret
    static const char* noAnimGroups[2] ={ nullptr, nullptr };
    this->AddControl(this->controlCount++, this->box, 0);
    ControlLoader loader(&this->box);
    loader.Load(UI::buttonFolder, "NumberPadKeyboard", "Key1", noAnimGroups);
    ShapeKey(this->box, boxColumns * GetPitch(), boxHeight, 0.0f, 0.0f, letterFontX, letterFontY);
    PlaceKey(this->box, 0.0f, boxY);
    nw4r::lyt::Pane* whole = this->box.layout.GetPaneByName("pause_w_null");
    if(whole != nullptr) {
        whole->scale.x = 1.0f;
        whole->scale.z = 1.0f;
    }
    this->box.SetPaneVisibility("color_down", false); //what darkens a key without the cursor
    this->box.SetPaneVisibility("text_shadow", false); //it would lie over the box's lower edge
    this->box.SetPaneVisibility("text_light_01", false);
    this->box.SetPaneVisibility("text_light_02", false);
    nw4r::lyt::Pane* line = this->box.layout.GetPaneByName("text");
    nw4r::lyt::Material* material = line != nullptr ? line->GetMaterial() : static_cast<nw4r::lyt::Material*>(nullptr);
    if(material != nullptr) {
        material->tevColours[1].r = 255;
        material->tevColours[1].g = 255;
        material->tevColours[1].b = 255;
    }
    return &this->box;
}

void Keyboard::SetButtonHandlers(PushButton& button) {
    if(button.buttonId == -100) button.SetOnClickHandler(this->onBackButtonClickHandler, 0); //Menu's back button
    else button.SetOnClickHandler(this->onButtonClickHandler, 0);
    button.SetOnSelectHandler(this->onButtonSelectHandler);
    button.SetOnDeselectHandler(this->onButtonDeselectHandler);
}

int Keyboard::GetActivePlayerBitfield() const {
    return this->activePlayerBitfield;
}

int Keyboard::GetPlayerBitfield() const {
    return this->playerBitfield;
}

ManipulatorManager& Keyboard::GetManipulatorManager() {
    return this->controlsManipulatorManager;
}

void Keyboard::OnActivate() {
    this->isClosing = false;
    this->nextPageId = PAGE_NONE;
    this->set = SET_LETTERS;
    this->isUpper = this->length == 0;
    this->isCaseAutomatic = true;
    this->column = 0;
    this->isCaretShown = true;
    this->framesToBlink = blinkFrames;
    this->ShowKeys();
    this->ShowText();
    this->bottomText->SetMessage(EventTablePage::IsOnGameCube() ? BMG_KEYBOARD_BOTTOM_GCN : BMG_KEYBOARD_BOTTOM);
    MenuInteractable::OnActivate(); //shows titleBmg; can enable every key and select key 0 (Menu::OnControlsInitialized)
    this->keys[columnCount].SelectInitial(0); //Q
}

void Keyboard::BeforeControlUpdate() {
    if(this->currentState != STATE_ACTIVE || this->isClosing) return;
    if(EventTablePage::IsRoomClosing()) { //the room only goes on with its own page on top
        this->returnPageId = PAGE_NONE;
        this->GoBack(0.0f);
        return;
    }
    this->HandleTypedText();
    if(this->isClosing) return;
    this->HandleDirections();
    this->HandleDelete();
    if(--this->framesToBlink == 0) {
        this->framesToBlink = blinkFrames;
        this->isCaretShown = !this->isCaretShown;
        this->ShowText();
    }
}

//---------------- what it shows ----------------

wchar_t Keyboard::GetCharacter(u32 key) const {
    const u16 character = characters[this->set][key];
    if(!this->isUpper || (this->set != SET_LETTERS && this->set != SET_ACCENTS)) return character;
    if((character >= 'a' && character <= 'z') || (character >= 0xE0 && character <= 0xFE)) return character - 0x20;
    if(character == 0xFF) return 0x178; //y with two dots
    if(character == 0x153) return 0x152; //oe
    return character;
}

void Keyboard::ShowKeys() {
    Text::Info info;
    const float keyWidth = (GetPitch() - keyGap) / freeScale;
    for(u32 i = 0; i < characterCount; ++i) {
        const wchar_t character = this->GetCharacter(i);
        if(this->labels[i][0] == character) continue;
        const bool isWide = IsWideSign(character);
        if(isWide || IsWideSign(this->labels[i][0])) {
            const float fontX = isWide ? keyWidth - textMargin * 2.0f : letterFontX;
            const float fontY = isWide ? fontX * wideSignShape : letterFontY;
            ShapeText(this->keys[i], keyWidth, fontX, fontY, isWide && character != 0xF100 ? fontY * lightsUp : 0.0f);
        }
        this->labels[i][0] = character;
        info.strings[0] = this->labels[i];
        this->keys[i].SetMessage(BMG_TEXT, &info);
    }
    const wchar_t* letters = lettersLabels[this->isUpper ? 0 : 1];
    const wchar_t* accents = reinterpret_cast<const wchar_t*>(accentsLabels[this->isUpper ? 0 : 1]);
    const wchar_t* first = letters;
    const wchar_t* second = signsLabel;
    if(this->set == SET_SIGNS) {
        first = lettersLabels[0];
        second = reinterpret_cast<const wchar_t*>(accentsLabels[0]);
    }
    else if(this->set == SET_ACCENTS) {
        first = accents;
        second = reinterpret_cast<const wchar_t*>(symbolsLabel);
    }
    else if(this->set != SET_LETTERS) { //the game's symbols: back to the letters, or on
        first = lettersLabels[0];
        second = this->set == SET_SYMBOLS ? reinterpret_cast<const wchar_t*>(coloredLabel)
            : this->set == SET_COLORED ? reinterpret_cast<const wchar_t*>(lightsLabel)
            : this->set == SET_LIGHTS ? reinterpret_cast<const wchar_t*>(digitsLabel) : lettersLabels[0];
    }
    info.strings[0] = const_cast<wchar_t*>(first);
    this->keys[KEY_CASE].SetMessage(BMG_TEXT, &info);
    info.strings[0] = const_cast<wchar_t*>(second);
    const float setWidth = (wideKeys[KEY_SET - characterCount].width * GetPitch() - keyGap) / freeScale;
    if(this->set == SET_COLORED) { //two lights
        const float fontX = (setWidth - textMargin * 2.0f) / 2.0f;
        ShapeText(this->keys[KEY_SET], setWidth, fontX, fontX * wideSignShape, fontX * wideSignShape * lightsUp);
    }
    else ShapeText(this->keys[KEY_SET], setWidth, labelFontX, labelFontY, 0.0f);
    this->keys[KEY_SET].SetMessage(BMG_TEXT, &info);
}

void Keyboard::ShowText() {
    Text::Info info;
    info.strings[0] = this->text;
    this->box.SetMessage(this->isCaretShown ? BMG_KEYBOARD_TEXT : BMG_KEYBOARD_TEXT_NO_CARET, &info);
}

//---------------- the cursor ----------------

void Keyboard::HandleDirections() {
    static const u32 wideRow = characterRows;
    static const u32 backRow = characterRows + 1;
    const ControlManipulatorHolder& holder = this->controlsManipulatorManager.holders[0];
    const u32* const held = holder.info.pressTimes;
    s32 x = 0;
    s32 y = 0;
    if(IsRepeated(held[UP_PRESS], 7, 4)) y = -1;
    else if(IsRepeated(held[DOWN_PRESS], 7, 4)) y = 1;
    else if(IsRepeated(held[LEFT_PRESS], 7, 4)) x = -1;
    else if(IsRepeated(held[RIGHT_PRESS], 7, 4)) x = 1;
    else return;

    u32 key = KEY_COUNT; //Back
    for(u32 i = 0; i < KEY_COUNT; ++i) if(holder.curManipulator == &this->keys[i].manipulator) key = i;
    u32 row = key == KEY_COUNT ? backRow : key < characterCount ? key / columnCount : wideRow;
    if(row < wideRow) this->column = key % columnCount;
    else if(row == wideRow && wideKeyOfColumn[this->column] != key - characterCount) this->column = columnOfWideKey[key - characterCount];

    if(x != 0) {
        if(row == backRow) return;
        if(row == wideRow) this->column = columnOfWideKey[(key - characterCount + wideKeyCount + x) % wideKeyCount];
        else this->column = (this->column + columnCount + x) % columnCount;
    }
    else if(y < 0) row = row == 0 || row == backRow ? wideRow : row - 1;
    else row = row == backRow ? 0 : row + 1;

    if(row == backRow) this->backButton.Select(0);
    else this->keys[row == wideRow ? characterCount + wideKeyOfColumn[this->column] : row * columnCount + this->column].Select(0);
}

void Keyboard::HandleDelete() {
    if(IsRepeated(this->controlsManipulatorManager.holders[0].info.pressTimes[SWITCH_PRESS], 5, 3)) this->Delete();
}

//---------------- the computer's own keyboard ----------------

//A letter of its keys, small or capital, or a space. Nothing else: the other fonts of the game and the table's page may not have it
bool Keyboard::IsOnAKey(u16 character) {
    if(character == ' ') return true;
    for(u32 set = 0; set < SET_COUNT; ++set) for(u32 i = 0; i < characterCount; ++i) {
        const u16 small = characters[set][i];
        if(character == small) return true;
        if(set != SET_LETTERS && set != SET_ACCENTS) continue;
        if(((small >= 'a' && small <= 'z') || (small >= 0xE0 && small <= 0xFE)) && character == small - 0x20) return true;
        if((small == 0xFF && character == 0x178) || (small == 0x153 && character == 0x152)) return true; //as GetCharacter
    }
    return false;
}

//In the PC version the player can just type, whatever controller they have (the user, 2027-01-01: "can you make the keyboard work on wiicompiled whenever the ingame keyboard shows up
//regardless of the controller type"). Everywhere else there is never anything
void Keyboard::HandleTypedText() {
    u16 typed[32];
    if(!Dolphin::TakeTypedText(Dolphin::TYPED_TEXT, typed, sizeof(typed) / sizeof(typed[0]))) return;
    for(const u16* at = typed; *at != 0 && !this->isClosing; ++at) {
        if(*at == Dolphin::TYPED_DELETE) this->Delete();
        else if(*at == Dolphin::TYPED_OK) this->Confirm(0.0f);
        else if(*at == Dolphin::TYPED_BACK) this->GoBack(0.0f);
        else if(IsOnAKey(*at)) this->Type(*at);
    }
}

//---------------- the text ----------------

void Keyboard::OnTextChanged() {
    if(this->isCaseAutomatic && this->isUpper != (this->length == 0)) {
        this->isUpper = this->length == 0;
        this->ShowKeys();
    }
    this->isCaretShown = true;
    this->framesToBlink = blinkFrames;
    this->ShowText();
}

void Keyboard::Type(wchar_t character) {
    if(this->length >= this->maxLetters) return;
    this->text[this->length++] = character;
    this->text[this->length] = 0;
    this->PlaySound(SOUND_ID_KEYBOARD_LETTER, -1);
    this->OnTextChanged();
}

void Keyboard::Delete() {
    if(this->length == 0) return;
    this->text[--this->length] = 0;
    this->PlaySound(SOUND_ID_KEYBOARD_DELETE, -1);
    this->OnTextChanged();
}

//without the spaces before and after it; an empty box has nothing to confirm
void Keyboard::Confirm(float delay) {
    if(this->isClosing) return;
    u32 first = 0;
    u32 end = this->length;
    while(end > 0 && this->text[end - 1] == ' ') --end;
    while(first < end && this->text[first] == ' ') ++first;
    if(first == end) return;
    wchar_t taken[maxLength + 1];
    for(u32 i = first; i < end; ++i) taken[i - first] = this->text[i];
    taken[end - first] = 0;
    if(this->onPickHandler != nullptr) (*this->onPickHandler)(taken);
    this->GoBack(delay);
}

void Keyboard::OnKeyClick(PushButton& key, u32 hudSlotId) {
    if(this->isClosing) return;
    const s32 id = key.buttonId;
    switch(id) {
        case KEY_CASE:
            if(this->set != SET_LETTERS && this->set != SET_ACCENTS) this->set = SET_LETTERS;
            else {
                this->isUpper = !this->isUpper;
                this->isCaseAutomatic = false;
            }
            this->ShowKeys();
            break;
        case KEY_SET:
            this->set = (this->set + 1) % SET_COUNT;
            this->ShowKeys();
            break;
        case KEY_SPACE:
            this->Type(' ');
            break;
        case KEY_DELETE:
            this->Delete();
            break;
        case KEY_OK:
            this->Confirm(key.GetAnimationFrameSize());
            break;
        default:
            if(id >= 0 && id < static_cast<s32>(characterCount)) this->Type(this->GetCharacter(id));
    }
}

void Keyboard::OnStartPress(u32 hudSlotId) {
    this->Confirm(0.0f);
}

void Keyboard::OnBackButtonClick(PushButton& button, u32 hudSlotId) {
    this->GoBack(button.GetAnimationFrameSize());
}

void Keyboard::OnBackPress(u32 hudSlotId) {
    this->GoBack(0.0f);
}

void Keyboard::GoBack(float delay) {
    if(this->isClosing) return;
    this->isClosing = true;
    this->nextPageId = static_cast<PageId>(this->returnPageId);
    this->EndStateAnimated(1, delay);
}

}//namespace UI
}//namespace Pulsar
