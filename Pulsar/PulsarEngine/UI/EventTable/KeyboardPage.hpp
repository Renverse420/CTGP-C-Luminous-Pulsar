#ifndef _PUL_KEYBOARD_
#define _PUL_KEYBOARD_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/Menu.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace UI {

/*
    A keyboard for one line of text: the names of the friend room's table (EventTablePage; asked 2026-12-23: "with an ingame keyboard for the
    names and numpad for the scores"). Used as the number pad (Settings/UI/NumberPadPage): Prepare, then the page goes to it; OK hands the
    text to Prepare's handler and goes back there, Back and B go back without it.

    The rows are 1 to 0, QWERTYUIOP, ASDFGHJKL-, ZXCVBNM._' and [abc] [#+=] [Space] [Delete] [OK]. The upper 40 keys have seven sets of
    characters: the letters, signs, accented letters, and the game's own symbols (since 2026-12-31: "can you add the game symbols on the
    ingame keyboard, the extra symbols are also in the pc launchers creator"); the first two wide keys switch between them and between small
    and capital letters.
    With an empty box the letters are capital by themselves. - or X deletes and goes on while it is held, + or START is OK.

    The cursor is moved here and not by the game (as in CupOrganizer), because the wide keys lie under several others: up and down come back to
    the column they came from. The pointer is the game's own.

    No layout of its own: the keys and the box with the text are the number pad's key (NumberPadKeyboard) in other sizes (ShapeKey), so they
    have its colors, animations and sounds
*/
class Keyboard : public Pages::MenuInteractable {
public:
    static const PulPageId id = PULPAGE_KEYBOARD;
    static const u32 maxLength = 16; //the longest text it can take
    static const u32 memoryNeeded = 700 * 1024; //of the section's heap (599 KB in a room, 2026-12-23)

    Keyboard();
    void OnActivate() override;
    void BeforeControlUpdate() override;
    int GetActivePlayerBitfield() const override;
    int GetPlayerBitfield() const override;
    ManipulatorManager& GetManipulatorManager() override;
    UIControl* CreateExternalControl(u32 id) override;
    UIControl* CreateControl(u32 id) override;
    void SetButtonHandlers(PushButton& button) override;

    //call before going to it: its title, the text to start with, the most letters it takes (up to maxLength), the page it goes back to (a
    //PageId or PulPageId); onPick gets the text OK confirms, which is never empty
    void Prepare(u32 titleBmg, const wchar_t* text, u32 maxLetters, u32 returnPageId, const PtmfHolderBase_1A<void, const wchar_t*>& onPick);

    //The number pad's key, also as the table's cursor (EventTablePage): its outer size, the area that takes the pointer, its text's size
    static void ShapeKey(LayoutUIControl& key, float width, float height, float touchWidth, float touchHeight, float fontX, float fontY);
    static void PlaceKey(UIControl& key, float x, float y); //x on the screen's own scale, 608 wide in 4:3 and 832 in 16:9
    //a held direction or button (ControlButtonInfo::pressTimes): at once, again after a third of a second, then every slow frames, and after a
    //second and a half every fast ones
    static bool IsRepeated(u32 pressTime, u32 slow, u32 fast);

private:
    static const u32 columnCount = 10;
    static const u32 characterRows = 4;
    static const u32 characterCount = columnCount * characterRows;
    enum Key { //the external controls and their buttonIds: the characters first
        KEY_CASE = characterCount, //small and capital letters; from the signs back to the letters
        KEY_SET, //the next set of characters
        KEY_SPACE,
        KEY_DELETE,
        KEY_OK,
        KEY_COUNT
    };
    enum CharacterSet {
        SET_LETTERS,
        SET_SIGNS,
        SET_ACCENTS,
        SET_SYMBOLS, //the game's: buttons, faces, hearts, stars, trophies
        SET_COLORED, //its wheels, balloons and colored buttons
        SET_LIGHTS, //the players' lights: a row for each player, two columns for each color
        SET_DIGITS, //its silver digits, and more signs
        SET_COUNT
    };
    static const u32 wideKeyCount = KEY_COUNT - characterCount;
    static const u16 characters[SET_COUNT][characterCount];

    void OnKeyClick(PushButton& key, u32 hudSlotId);
    void OnBackButtonClick(PushButton& button, u32 hudSlotId);
    void OnButtonSelect(PushButton& button, u32 hudSlotId) {}
    void OnButtonDeselect(PushButton& button, u32 hudSlotId) {}
    void OnBackPress(u32 hudSlotId);
    void OnStartPress(u32 hudSlotId);
    void OnHandledPress(u32 hudSlotId) {} //the directions and - / X: HandleDirections and HandleDelete read them, held ones too

    wchar_t GetCharacter(u32 key) const;
    void Type(wchar_t character);
    void Delete();
    void Confirm(float delay);
    void OnTextChanged();
    void HandleDirections();
    void HandleDelete();
    void HandleTypedText();
    static bool IsOnAKey(u16 character);
    void ShowKeys();
    void ShowText();
    void GoBack(float delay);

    PushButton keys[KEY_COUNT];
    LayoutUIControl box;
    PtmfHolder_2A<Keyboard, void, PushButton&, u32> onBackButtonClickHandler;
    PtmfHolder_1A<Keyboard, void, u32> onHandledPressHandler;
    const PtmfHolderBase_1A<void, const wchar_t*>* onPickHandler;
    u32 returnPageId;
    wchar_t text[maxLength + 1];
    u32 length;
    u32 maxLetters;
    u8 set; //CharacterSet
    bool isUpper;
    bool isCaseAutomatic; //capital letters while the box is empty, small ones after; not anymore once the player switches
    u8 column; //the cursor's, kept while it is on a wide key or on Back
    bool isClosing;
    bool isCaretShown;
    u8 framesToBlink;
    wchar_t labels[characterCount][2]; //what the keys show
};

}//namespace UI
}//namespace Pulsar
#endif
