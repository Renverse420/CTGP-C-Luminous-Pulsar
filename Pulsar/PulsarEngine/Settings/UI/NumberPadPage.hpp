#ifndef _PUL_NUMBERPAD_
#define _PUL_NUMBERPAD_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/Menu.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <MarioKartWii/UI/Ctrl/NumericEditBox.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace UI {

/*A number pad for one value from 0 to a maximum of up to maxDigits digits, built like the game's Register Friend Code pad: UIAssets has
copies of its layouts (button/ctrl/NumberPadKeyboard, NumberPadEditBox and NumberPadEditBoxLetter), as only Globe.szs and Channel.szs have them.
The box first shows the value the pad was opened with, and the first digit typed replaces it. OK hands the typed value to the handler given
to Prepare, then the pad goes back to the page that opened it; Back and B go back without a value.*/
class NumberPad : public Pages::MenuInteractable {
public:
    static const PulPageId id = PULPAGE_NUMBERPAD;
    static const u32 maxDigits = 3;

    NumberPad();
    void OnActivate() override;
    void BeforeControlUpdate() override; //closes when the time of the vote it is open in ends
    int GetActivePlayerBitfield() const override;
    int GetPlayerBitfield() const override;
    ManipulatorManager& GetManipulatorManager() override;
    UIControl* CreateExternalControl(u32 id) override;
    UIControl* CreateControl(u32 id) override;
    void SetButtonHandlers(PushButton& button) override;

    //call before going to the pad: titleBmg is its title, value (0 to maxValue) what its box shows first, returnPageId (a PageId or
    //PulPageId) the page it goes back to; onPick gets the value OK confirms
    void Prepare(u32 titleBmg, u32 value, u32 maxValue, u32 returnPageId, const PtmfHolderBase_1A<void, u32>& onPick);
    //after Prepare, for the friend room's table (EventTablePage): a bottom text that also gets a name (strings[0], kept by the caller) and a
    //number ({1}). The pad then closes when the room goes on
    void SetTableBottom(u32 bmgId, const wchar_t* name, u32 number);

private:
    enum Key { //the external controls: keys 0 to 9 type their digit, which is also their buttonId
        KEY_BACKSPACE = 10,
        KEY_OK = 11,
        KEY_COUNT = 12
    };
    void OnKeyClick(PushButton& key, u32 hudSlotId);
    void OnBackButtonClick(PushButton& button, u32 hudSlotId);
    void OnButtonSelect(PushButton& button, u32 hudSlotId) {}
    void OnButtonDeselect(PushButton& button, u32 hudSlotId) {}
    void OnBackPress(u32 hudSlotId);
    void TypeDigit(u32 digit);
    void HandleTypedDigits();
    void UpdateOkKey();
    bool IsEmpty() const;
    u32 GetTypedValue() const;
    void GoBack(float delay);

    PushButton keys[KEY_COUNT];
    NumericEditBox valueBox;
    PtmfHolder_2A<NumberPad, void, PushButton&, u32> onBackButtonClickHandler;
    const PtmfHolderBase_1A<void, u32>* onPickHandler;
    u32 value; //what the box shows when the pad opens
    u32 maxValue;
    u32 returnPageId;
    u32 tableBottomBmg; //0: the usual bottom text
    const wchar_t* bottomName;
    u32 bottomNumber;
    bool isShowingOldValue; //the box still shows value: typing a digit replaces it
};

}//namespace UI
}//namespace Pulsar
#endif
