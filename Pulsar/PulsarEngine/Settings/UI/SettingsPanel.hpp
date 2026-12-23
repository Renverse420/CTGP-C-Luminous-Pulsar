#ifndef _PUL_SETTINGSPAGE_
#define _PUL_SETTINGSPAGE_
#include <kamek.hpp>
#include <core/nw4r/ut/Misc.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <MarioKartWii/UI/Page/Menu/Menu.hpp>
#include <MarioKartWii/UI/Page/Menu/VSSettings.hpp>
#include <Settings/SettingsParam.hpp>
#include <MarioKartWii/UI/Ctrl/CountDown.hpp>
#include <UI/UI.hpp>

/*SettingsPanel, whose pages are tabs at its top (Settings::Params::pageOrder): Menu & Race, Other, HUD Colors. Another tab puts its settings
in the rows' place, without leaving the page (SwitchSheet). Its corner button, where other pages have Back, is Save
Inspired by VSRaceSettings but does not extend it as I wanted a custom amount of radioControls/scrollers depending on the page
*/

namespace Pulsar {
namespace UI {
/*
class TextUpDownValueControlwID: public TextUpDownValueControl {
public:
    TextUpDownValueControlwID() {};
    void SetMessage(u32 optionId) override; //this is needed because usually the bottom message does not vary while scrolling
    u32 id; //the onScroll handler doesn't pass the ID
};
*/

struct RowLayout; //SettingsPanel.cpp: one layout of a sheet's rows, by which groups of rows are open (PlaceSheetRows)

class SettingsPanel : public Pages::MenuInteractable {
public:
    static const PulPageId id = PULPAGE_SETTINGS;

    static inline void CreatePanels(Section* section);
    SettingsPanel(); //8 rows per page at full size (Settings::Params::maxRowCount), radios and scrollers in any mix; more are made smaller
    ~SettingsPanel() override;
    void OnInit() override; //To be defined
    void OnActivate() override; //TO BE DEFINED
    const ut::detail::RuntimeTypeInfo* GetRuntimeTypeInfo() const override; //80853bd8
    void OnExternalButtonSelect(PushButton& button, u32 r5) override;
    int GetActivePlayerBitfield() const override;
    int GetPlayerBitfield() const override;
    ManipulatorManager& GetManipulatorManager() override; //offset 0x70
    UIControl* CreateExternalControl(u32 id) override; //0x84
    UIControl* CreateControl(u32 id) override; //0x88
    void SetButtonHandlers(PushButton& pushButton) override; //80853aac 0x8C
    void OnBackPress(u32 hudSlotId);
    void BeforeControlUpdate() override;

    //on a voting screen (ExpVR's Settings button), the vote's timer has ended: this page and the number pad over it close, so the vote goes on
    static bool IsVoteTimeUp();

    //Opened by the host's start in a friend room (ExpFroom): the host page, without tabs. Its Start button starts the room; B and the
    //corner's Back go back to the room without starting. All of them save the settings, as usual
    void BeginStartCheck();

private:
    void CloseStartCheck(bool isStarting); //tells ExpFroom
    void EndStartCheck(); //back to the page it showed before, for the next time it opens
    bool isStartCheck;
    u32 sheetBeforeStartCheck;

    void UpdateText();
    void SaveSettings(bool writeFile);
    void OnStartButtonClick(PushButton& button, u32 hudSlotId); //the start check's Start
    void OnCornerButtonClick(PushButton& button, u32 hudSlotId); //Save, or the start check's Back
    static int CalcCursorDistance(const ControlManipulator& subject, const ControlManipulator& other, Directions direction);

    //the tabs: a row of 3 wide option buttons whose chosen one is the page shown
    void LoadTabs();
    void OnTabClick(RadioButtonControl& tabs, u32 hudSlotId, u32 tab);
    void OnTabChange(RadioButtonControl& tabs, u32 hudSlotId, u32 tab); //the cursor came to a tab
    void HandleTabButtons(); //L and R, or - and + on a Wii Remote: the tab before or after, from anywhere on the page
    void UpdateTabHint(); //which of them, next to the tabs
    void SwitchSheet(u32 sheetIdx);
    void OnRadioButtonClick(RadioButtonControl& radioButtonControl, u32 r5, u32 optionId);
    void OnRadioButtonChange(RadioButtonControl& radioButtonControl, u32 r5, u32 optionId);

    void OnScrollerPress(u32 hudSlotId, u32 childId);
    void OnUpDownClick(UpDownControl& upDownControl, u32 hudSlotId);
    void OnUpDownSelect(UpDownControl& upDownControl, u32 hudSlotId);
    void OpenNumberPad(const UpDownControl& scroller);
    void OnNumberPick(u32 value);
    void ApplyScrollerValue(u32 scrollerIdx);
    void UseCustomColor(u32 scrollerIdx);
    void SetScrollerText(LayoutUIControl& text, u32 scrollerIdx, u32 option) const;
    u32 GetScrollerBottomBmg(u32 scrollerIdx, u32 option) const;

    void OnTextChange(TextUpDownValueControl::TextControl& text, u32 optionId);
    void LoadPrevMenuAndSaveSettings(PushButton& button);
    void SetSheet(u32 sheetIdx); //the page the panel shows (FillRows fills its rows), and where its texts are
    void FillRows(); //the sheet's settings into the rows: names, options and values, and which rows show
    u32 GetRadioCount() const; //of the current sheet, capped to the radios that were created
    u32 GetScrollerCount() const;
    bool IsRadioOnPage(u32 rowIdx) const; //a row of the current sheet: not the hidden ones (Settings::Params::IsRadioHidden)
    bool IsRadioShown(u32 rowIdx) const; //on the page and not in a closed group of rows (Settings::Params::GetRowGroup)
    bool IsScrollerShown(u32 scrollerIdx) const; //the HUD color page only shows a color's Red, Green and Blue while its picker is on Custom
    bool IsCustomColor(u32 picker) const; //a HUD color picker is on Custom
    bool IsHUDColorOn() const; //the HUD color page's HUD Colors is on Enabled: its pickers show
    bool IsHUDColorOpen(u32 picker) const; //a picker's Red, Green and Blue rows open: HUD Colors on, its picker shown and on Custom
    bool IsGroupOpen(u32 page, u32 group) const; //the setting opening a group of rows is on an option that does (Settings::Params::GetGroupSetting)
    bool IsHUDColorSheet() const;
    void PlaceRows(); //spreads the current sheet's rows over the panel
    void PlaceSheetRows(); //the same for any sheet but the HUD color one, for how far its groups of rows are open (groupOpenFrames)
    //where the rows go with the groups in openGroups (bit = group) open and the others closed, and their scale
    void CalcRowLayout(u32 openGroups, float* radioY, float* scrollerY, float& scale) const;
    const RowLayout& GetRowLayout(u32 openGroups) const; //CalcRowLayout's, made once per PlaceSheetRows (a small cache)
    bool IsRowInLayout(bool isScroller, u32 idx, u32 openGroups) const; //a row CalcRowLayout gives a place
    u8 GetGroupRowOpacity(u32 group, u32 place) const; //a group's row fades in when the other rows have made room for it
    //places the HUD color page's rows for how far the pickers are shown (hudShownFrames) and each color's Red, Green and Blue rows are open
    //(hudOpenFrames)
    void PlaceHUDRows();
    //every frame: shows or hides the pickers when HUD Colors goes on or off, and opens or closes a color's Red, Green and Blue rows when its
    //picker goes to or leaves Custom
    void AnimateHUDRows();
    void AnimateRowGroups(); //every frame: opens or closes a group of rows when its radio goes on or off
    void AnimateSheet(); //every frame: the rows of a tab that was just opened fade in
    u8 GetSheetOpacity(u8 opacity) const;
    static u32 GetRadioOptionBmg(u32 rowIdx, u32 optionId); //a radio option's text, from the category's radio base
    static u32 GetRadioBottomBmg(u32 rowIdx, u32 optionId); //its description
    u32 GetTextId(const TextUpDownValueControl::TextControl& text) const {
        TextUpDownValueControl* valueControl = static_cast<TextUpDownValueControl*>(text.parentGroup->parentControl);
        return static_cast<int>(reinterpret_cast<u32>(valueControl) - reinterpret_cast<u32>(&this->textUpDown[0])) / sizeof(TextUpDownValueControl);
    }

    RadioButtonControl radioButtonControls[Settings::Params::maxRadioCount]; //0x6C4
    PtmfHolder_3A<SettingsPanel, void, RadioButtonControl&, u32, u32> onRadioButtonClickHandler;
    PtmfHolder_3A<SettingsPanel, void, RadioButtonControl&, u32, u32> onRadioButtonChangeHandler; //0x6c8
    //u32 radioCount; //0x6dc
    UpDownControl upDownControls[Settings::Params::maxScrollerCount]; //0x6e8
    TextUpDownValueControl textUpDown[Settings::Params::maxScrollerCount]; //0x6ec
    PtmfHolder_2A<SettingsPanel, void, UpDownControl&, u32> onUpDownClickHandler; //0x6f0
    PtmfHolder_2A<SettingsPanel, void, UpDownControl&, u32> onUpDownSelectHandler; //0x704
    PtmfHolder_2A<SettingsPanel, void, TextUpDownValueControl::TextControl&, u32> onTextChangeHandler; //0x718 when you scroll
    //u32 scrollersCount; //0x72c
    PtmfHolder_2A<MenuInteractable, void, PushButton&, u32> onCornerButtonClickHandler;
    PtmfHolder_3A<SettingsPanel, void, RadioButtonControl&, u32, u32> onTabClickHandler;
    PtmfHolder_3A<SettingsPanel, void, RadioButtonControl&, u32, u32> onTabChangeHandler;
    RadioButtonControl tabs; //hidden in the start check
    LayoutUIControl tabHint;
    u32 tabHintBmg; //the text it has
    PtmfHolder_2A<SettingsPanel, void, u32, u32> onScrollerPressHandler; //A on a scroller, in place of UpDownControl::HandleClick
    PtmfHolder_1A<SettingsPanel, void, u32> onNumberPickHandler; //the number pad's OK
    s32 numberPadScroller; //the scroller the number pad is editing, -1 when it isn't open

    u8 radioSettings[Settings::Params::pageCount][Settings::Params::maxRadioCount];
    u8 scrollerSettings[Settings::Params::pageCount][Settings::Params::maxScrollerCount];
    u8 radioControlCount; //radios and scrollers actually created: as many as the fullest sheet needs
    u8 scrollerControlCount;
    u8 optionButtonCount[Settings::Params::maxRadioCount]; //option buttons each radio row was created with: as many as its fullest sheet shows
    u8 hudOpenFrames[Settings::Params::maxScrollerCount]; //by HUD color picker: frames its Red, Green and Blue rows have been open, 0 when closed
    u8 hudShownFrames; //frames the HUD color pickers have been shown (HUD Colors on), 0 when hidden
    //the rows are the HUD color page's: PlaceRows laid them out for it. Not sheetIdx, which the start check's end sets to another sheet while
    //the host page's rows are still leaving
    bool areHUDRowsShown;
    s32 groupRowsSheet; //the same for a sheet with groups of rows: the sheet PlaceRows laid them out for, -1 for none
    u8 groupOpenFrames[Settings::Params::rowGroupCount]; //frames each group of rows has been open, 0 when closed
    u8 sheetFrames; //frames the rows have been fading in since another tab was opened (sheetFadeFrames: they are in)

    u32 bmgOffset;
public:
    u32 sheetIdx; //0x750
    u32 catIdx; //pulsarIdx or userIdx depending on the page

    CountDown* timer;  // Add this member
    s32 rouletteCounter;
    CountDownTimerControl countdownControl;
    bool ShouldHideScrollers() const;
    int frameCounter;
    CountDown countdown;
};

}//namespace UI
}//namespace Pulsar
#endif