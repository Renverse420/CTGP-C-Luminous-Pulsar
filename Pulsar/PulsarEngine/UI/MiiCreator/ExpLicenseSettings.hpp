#ifndef _PUL_EXPLICENSESETTINGS_
#define _PUL_EXPLICENSESETTINGS_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Other/LicenseSettings.hpp>

namespace Pulsar {
namespace UI {

//License Settings with a fourth button, which opens the Mii creator (MiiCreatorPage)
class ExpLicenseSettings : public Pages::LicenseSettings {
public:
    ExpLicenseSettings();
    void OnInit() override;

private:
    void OnCreatorClick(PushButton& button, u32 hudSlotId);
    void OnButtonSelect(PushButton& button, u32 hudSlotId);

    PushButton creatorButton;
    PtmfHolder_2A<Page, void, PushButton&, u32> onCreatorClickHandler;
    PtmfHolder_2A<Page, void, PushButton&, u32> onButtonSelectHandler;
};

}//namespace UI
}//namespace Pulsar
#endif
