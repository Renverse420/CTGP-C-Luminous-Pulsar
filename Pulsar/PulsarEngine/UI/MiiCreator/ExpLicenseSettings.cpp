#include <kamek.hpp>
#include <UI/UI.hpp>
#include <UI/MiiCreator/ExpLicenseSettings.hpp>
#include <UI/MiiCreator/MiiCreatorPage.hpp>

namespace Pulsar {
namespace UI {

kmWrite32(0x805ed86c, 0x60000000); //Pages::LicenseSettings::OnInit makes room for its 7 controls: ExpLicenseSettings does it, for one more

static const u32 ownControls = 7;

ExpLicenseSettings::ExpLicenseSettings() {
    this->onCreatorClickHandler.subject = this;
    this->onCreatorClickHandler.ptmf = &ExpLicenseSettings::OnCreatorClick;
    this->onButtonSelectHandler.subject = this;
    this->onButtonSelectHandler.ptmf = &ExpLicenseSettings::OnButtonSelect;
}

void ExpLicenseSettings::OnInit() {
    const bool hasCreator = MiiCreator::HasFiles();
    this->InitControlGroup(ownControls + (hasCreator ? 1 : 0));
    LicenseSettings::OnInit();
    if(!hasCreator) return;
    PushButton& button = this->creatorButton;
    this->AddControl(ownControls, button, 0);
    button.Load(buttonFolder, "LicenseManagementButton", "DriftMode", 1, 0, false); //a fourth one that the game's own page never had
    button.buttonId = ownControls;
    button.SetMessage(BMG_MIICREATOR_TITLE);
    button.SetOnClickHandler(this->onCreatorClickHandler, 0);
    button.SetOnSelectHandler(this->onButtonSelectHandler);
    PushButton* const buttons[4] = { &this->recordsButton, &this->changeMiiButton, &button, &this->eraseLicenseButton }; //from the top
    for(u32 i = 0; i < 4; ++i) {
        PositionAndScale& place = buttons[i]->positionAndscale[0];
        place.position.x = this->recordsButton.positionAndscale[0].position.x;
        place.position.y = 112.0f - i * 67.0f;
        buttons[i]->CalcPositions();
    }
}

void ExpLicenseSettings::OnCreatorClick(PushButton& button, u32 hudSlotId) {
    this->nextPageId = static_cast<PageId>(MiiCreator::id);
    this->EndStateAnimated(0, button.GetAnimationFrameSize());
}

void ExpLicenseSettings::OnButtonSelect(PushButton& button, u32 hudSlotId) { this->bottomText.SetMessage(BMG_MIICREATOR_BUTTON); }

}//namespace UI
}//namespace Pulsar
