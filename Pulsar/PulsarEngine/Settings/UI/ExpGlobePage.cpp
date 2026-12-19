#include <core/System/SystemManager.hpp>
#include <Settings/UI/ExpGlobePage.hpp>
#include <Settings/UI/ModeBubble.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace UI {

//Globe::OnInit makes room for 3 controls and not 2: its message window (0), the Mii's name (1) and ExpGlobe's mode bubble (2)
kmWrite32(0x805e4468, 0x38800003); //li r4, 3 for InitControlGroup

u32 ExpGlobe::startModeBmg = 0;

ExpGlobe::ExpGlobe() : modeBubbleBmg(0), modeBubbleFrame(0) {}

void ExpGlobe::OnInit() {
    Globe::OnInit();
    this->AddControl(2, this->modeBubble, 0);
    ModeBubble::Load(this->modeBubble);
    this->modeBubbleBmg = 0;
    startModeBmg = 0;
}

void ExpGlobe::OnActivate() {
    startModeBmg = 0; //the globe comes up without a start message
    this->modeBubble.isHidden = true;
    Globe::OnActivate();
}

void ExpGlobe::AfterControlUpdate() {
    Globe::AfterControlUpdate(); //shows the messages, the start message's sets startModeBmg
    this->UpdateModeBubble();
}

//The start message's mode bubble sits under the message bubble's right half, its top just under the bubble (whose bottom is at y -55),
//its left side at x 34 on the screen, clear of the bubble's tail (19 on each side of x 0) and of the speaker's name below (from y -108).
//It pops in and out with the message bubble: their fade animations scale and fade fukidashi_null
static const float modeBubbleScale = 0.55f;
static const float modeBubbleLeftX = 34.0f;
static const float modeBubbleY = -75.0f;

void ExpGlobe::UpdateModeBubble() {
    LayoutUIControl& bubble = this->modeBubble;
    //the message is hidden while ExpFroom's settings, teams or kick page is up
    const bool isShown = startModeBmg != 0 && !this->message.isHidden;
    bubble.isHidden = !isShown;
    if(!isShown) {
        this->modeBubbleFrame = 0; //each time it shows, it starts bright
        return;
    }
    if(this->modeBubbleBmg != startModeBmg) {
        this->modeBubbleBmg = startModeBmg;
        const float width = ModeBubble::Shape(bubble, startModeBmg);
        //control positions are spread over the 832 wide screen in 16:9, while the control is drawn at its own size (608 units = the screen)
        const float spread = SystemManager::sInstance->isWideScreen == 1 ? 832.0f / 608.0f : 1.0f;
        PositionAndScale& place = bubble.positionAndscale[0];
        place.position.x = (modeBubbleLeftX + width / 2 * modeBubbleScale) / spread;
        place.position.y = modeBubbleY;
        place.scale.x = modeBubbleScale;
        place.scale.z = modeBubbleScale;
        bubble.CalcPositions();
    }
    lyt::Pane* source = this->message.layout.GetPaneByName("fukidashi_null");
    lyt::Pane* own = bubble.layout.GetPaneByName("fukidashi_null");
    own->scale = source->scale;
    own->alpha = source->alpha;
    ModeBubble::Flash(bubble, this->modeBubbleFrame++);
}

}//namespace UI
}//namespace Pulsar
