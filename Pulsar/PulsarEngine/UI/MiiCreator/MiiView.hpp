#ifndef _PUL_MIIVIEW_
#define _PUL_MIIVIEW_
#include <kamek.hpp>
#include <core/rvl/gx/GX.hpp>
#include <MarioKartWii/Mii/Mii.hpp>
#include <MarioKartWii/UI/Ctrl/UIControl.hpp>

namespace Pulsar {
namespace UI {

struct MiiView { //what is seen, in the head's own units: a head with its hair is about 70 high
    float x; //the middle: how far to the right of the head's
    float y; //and above it
    float size; //how high and wide
    float side; //from where: 0 the front, 1 and -1 as far from the side as the game's own pictures
};

/*
A picture of a Mii's head for the Mii creator. The game's menus make theirs the same way (MiiRenderMgr: one a frame, drawn before the menu and copied into a texture), but those are 96, 48 or 32
pixels wide and always show the whole head. These can be of any size and show any part of it.
*/
class MiiPicture {
public:
    MiiPicture() : image(nullptr), hasRequest(false), isDrawn(true) {}
    void Init(EGG::Heap* heap, u32 side, GX::TexFmt format); //side: a multiple of 16
    bool IsReady() const { return this->image != nullptr; }
    void Draw(Mii& mii, const MiiView& view); //this frame, or later if there are others: over the last one. The Mii has to stay until then
    void Cancel(Mii& mii); //before it goes
    bool IsDrawn() const { return this->isDrawn; } //the last Draw is done
    void ShowOn(LayoutUIControl& control, const char* const* panes, u32 count) const; //as the texture of those of its panes that are there

    struct Request { //what the hook gets
        MiiView view;
        float zoom; //head units a pixel
    };
private:
    GX::TexObj texture;
    void* image;
    Request request;
    u32 side;
    GX::TexFmt format;
    bool hasRequest;
    volatile bool isDrawn; //the game sets it
};

GX::Color* GetMiiLight(); //the color of the first of the lights on the game's Mii pictures; nullptr: there is none

//A texture for a pane: linear filter, no repeats
void SetPaneTexture(LayoutUIControl& control, const char* pane, void* image, u32 width, u32 height, GX::TexFmt format);

}//namespace UI
}//namespace Pulsar
#endif
