#ifndef _PUL_MIICREATOR_
#define _PUL_MIICREATOR_
#include <kamek.hpp>
#include <core/rvl/RFL/RFL.hpp>
#include <MarioKartWii/Mii/MiiGroup.hpp>
#include <MarioKartWii/UI/Page/Menu/Menu.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <UI/UI.hpp>
#include <UI/MiiCreator/MiiParts.hpp>
#include <UI/MiiCreator/MiiView.hpp>

namespace Pulsar {
namespace UI {

/*
The Mii creator (asked 2026-12-30: "do you think adding a mii creator ingame is possible and if it is make it a option in the license settings screen"): the License Settings' fourth button opens it (ExpLicenseSettings).

First it asks: a new Mii, or the license's own. Then the Mii is on the left, large, its name, Random and Save under it; on the right ten tabs (L and R, - and + on a Wii Remote, or the pointer), a grid of 12 pictures, more of them
with the arrows at its sides, the colors under it, and what moves, turns and sizes the part next to it. Each picture is the Mii itself with that part, drawn by the game (MiiView), one a frame: the large one first, always.
Save writes the console's own list of Miis (MiiList), then asks whether the license takes the Mii.

No layouts of its own: the Mii select page's buttons (MenuOther.szs), the number pad's key and the team select's picture (UIAssets.szs), the game's message window. The small pictures are in Binaries\MiiCreator.pul. The cursor is
moved here and not by the game (as in the keyboard and the cup organizer): the keys of the tabs lie differently.
*/
class MiiCreator : public Pages::MenuInteractable {
public:
    static const PulPageId id = PULPAGE_MIICREATOR;
    static const u32 maxName = 10; //letters
    static bool HasFiles(); //what it needs is there: its pictures, layouts and texts. Not with a player's own older files (My Stuff)

    MiiCreator();
    ~MiiCreator() override;
    void OnInit() override;
    int IsHomeMenuWorking() const override;
    void OnActivate() override;
    void OnDeactivate() override;
    void BeforeControlUpdate() override;
    int GetActivePlayerBitfield() const override { return this->activePlayerBitfield; }
    int GetPlayerBitfield() const override { return this->playerBitfield; }
    ManipulatorManager& GetManipulatorManager() override { return this->controlsManipulatorManager; }
    UIControl* CreateExternalControl(u32 id) override;
    UIControl* CreateControl(u32 id) override;
    void SetButtonHandlers(PushButton& button) override;

private:
    enum Tab {
        TAB_FACE, TAB_HAIR, TAB_BROWS, TAB_EYES, TAB_NOSE, TAB_MOUTH, TAB_BEARD, TAB_GLASSES, TAB_MOLE, TAB_BODY,
        TAB_COUNT
    };
    static const u32 cellCount = 12; //4 across, 3 down
    static const u32 colorCount = 12;
    static const u32 adjustCount = 8; //2 across, 4 down
    enum Key { //the external controls and their buttonIds
        KEY_TAB = 0,
        KEY_CELL = KEY_TAB + TAB_COUNT,
        KEY_COLOR = KEY_CELL + cellCount,
        KEY_ADJUST = KEY_COLOR + colorCount,
        KEY_PREV = KEY_ADJUST + adjustCount, //the grid's arrows
        KEY_NEXT,
        KEY_NAME,
        KEY_RANDOM,
        KEY_SAVE,
        KEY_ANSWER, //two, to its questions
        KEY_COUNT = KEY_ANSWER + 2
    };
    enum View {
        VIEW_START, //a new Mii, or the license's?
        VIEW_EDIT,
        VIEW_LEAVE, //without saving?
        VIEW_SAVING,
        VIEW_USE, //saved: should the license take it?
        VIEW_NOTE //something went wrong, or it is saved: only OK
    };
    enum Icon { //in MiiCreator.pul: the tabs' first
        ICON_MALE = TAB_COUNT, ICON_FEMALE, ICON_UP, ICON_DOWN, ICON_CLOSER, ICON_APART, ICON_SMALLER, ICON_BIGGER, ICON_TURN_LEFT, ICON_TURN_RIGHT, ICON_FLIP, ICON_LEFT, ICON_RIGHT, ICON_TALLER, ICON_SHORTER, ICON_THINNER,
        ICON_HEAVIER, ICON_PREV, ICON_NEXT, ICON_RING, ICON_BACKDROP,
        ICON_COUNT
    };
    struct Adjust { //one of the eight
        MiiParts::Value value;
        s8 step;
        u8 icon;
        u16 bmgId; //the bottom text
    };
    struct Choice { //one picture of the grid
        MiiParts::Value value;
        u8 number;
    };
    struct TabInfo;
    static const TabInfo tabInfos[TAB_COUNT];
    struct Place { float x, y, width, height; };

    void ShowView(View view);
    void ShowQuestion(u32 bmgId, u32 firstBmg, u32 secondBmg, const Text::Info* info = nullptr); //secondBmg 0: one answer
    void ShowNote(u32 bmgId, bool isBackToMii, const Text::Info* info = nullptr);
    void ShowTab(Tab tab, u32 page);
    void ShowChosen(); //which of the pictures and colors is the Mii's
    void ShowName();
    void ShowHelp(); //the bottom text for the key with the cursor
    void SetShown(u32 key, bool isShown);
    void SetIcon(LayoutUIControl& control, const char* pane, u32 icon);
    void SetKeyIcon(u32 key, u32 icon);
    void PlaceKeys();
    Place GetPlace(u32 key) const;

    u32 GetPageCount() const;
    u32 GetChosenPage(Tab tab) const; //with the Mii's own part on it
    void SelectChosen(); //the cursor to it
    bool GetChoice(u32 cell, Choice& choice) const;
    void Start(bool isNew);
    void OnChange(bool isWholeGrid); //the Mii is another one: draw it anew, and the grid's pictures if they show the change
    void DrawPictures();
    void StopPictures();
    void SetLight(bool isSoft);

    void HandleDirections();
    void HandleShoulders();
    void HandleHeld();
    u32 GetSelected() const; //KEY_COUNT: Back; KEY_COUNT + 1: nothing
    void SelectKey(u32 key);

    void OnKeyClick(PushButton& button, u32 hudSlotId);
    void OnBackButtonClick(PushButton& button, u32 hudSlotId);
    void OnButtonSelect(PushButton& button, u32 hudSlotId) {}
    void OnButtonDeselect(PushButton& button, u32 hudSlotId) {}
    void OnBackPress(u32 hudSlotId);
    void OnHandledPress(u32 hudSlotId) {} //the directions: HandleDirections reads them, held ones too
    void OnName(const wchar_t* name);
    void Answer(bool isFirst, float delay);
    void DoAdjust(u32 idx);
    void OpenKeyboard(float delay);
    void Save(float delay);
    void OnSaving(u32 result); //MiiList::Result
    void UseForLicense();
    void Leave(float delay);

    PushButton keys[KEY_COUNT];
    LayoutUIControl frame; //behind the large picture
    LayoutUIControl portrait;
    LayoutUIControl info; //under the grid: the page, or the weight
    LayoutUIControl window; //its questions
    PtmfHolder_2A<MiiCreator, void, PushButton&, u32> onBackButtonClickHandler;
    PtmfHolder_1A<MiiCreator, void, u32> onHandledPressHandler;
    PtmfHolder_1A<MiiCreator, void, const wchar_t*> onNameHandler;

    MiiGroup heads; //0: the large one, then the grid's
    MiiPicture pictures[1 + cellCount];
    void* icons; //the file
    const struct Look* look; //its colors
    RFL::StoreData mii;
    RFL::StoreData before; //as it was when the player began, or last saved it
    GX::Color usualLight;
    bool isLightSoft;
    u32 toDraw; //a bit for each of the pictures
    s32 drawing; //-1: none
    u32 keyBefore; //where the cursor was before a question
    View view;
    Tab tab;
    u8 pages[TAB_COUNT]; //the grid's page of each
    bool isShown[KEY_COUNT];
    bool isNew; //it takes a place of its own in the list
    bool isOnKeyboard;
    bool isSaveWanted; //once it has a name
    bool isBackToMii; //where a note's OK goes
    bool isClosing;
    bool isReloadWanted; //the license's card shows the Mii: the page that has it is made anew
    bool isTabHelp;
    u32 lastHelp; //the bottom text
};

}//namespace UI
}//namespace Pulsar
#endif
