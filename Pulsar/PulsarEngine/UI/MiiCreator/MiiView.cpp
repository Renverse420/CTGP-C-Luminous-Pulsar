#include <kamek.hpp>
#include <core/rvl/OS/OS.hpp>
#include <core/rvl/OS/OSCache.hpp>
#include <core/egg/mem/Heap.hpp>
#include <core/nw4r/lyt/Material.hpp>
#include <core/nw4r/lyt/Pane.hpp>
#include <MarioKartWii/3D/Camera/Camera.hpp>
#include <MarioKartWii/3D/Scn/Light.hpp>
#include <MarioKartWii/3D/Scn/Renderer.hpp>
#include <MarioKartWii/3D/Scn/ScnMgr.hpp>
#include <UI/MiiCreator/MiiView.hpp>

//small rather than fast: the code counts against what the mod may take at startup; none of this is time critical
#pragma optimize_for_size on

struct MiiRenderMgr { //what is used of it
    u8 unknown_0x0[0x104];
    Renderer* renderer; //0x104, with a screen of its own
    u8 unknown_0x108[0x158 - 0x108];
    float zoom; //0x158
};

extern "C" {
extern MiiRenderMgr* miiRenderMgr; //809c2df0
void MiiRenderMgr_SetView(MiiRenderMgr* mgr, u32 view); //80780ab8: the camera and the zoom of a picture. 0, 1 and 2 are the left, the front and the right
void MiiRenderMgr_Request(MiiRenderMgr* mgr, GX::TexObj* texture, Mii* mii, u32 unused, bool* isDone, u32 view, u32 expression, u8 isCloser); //8078235c
void MiiRenderMgr_Cancel(MiiRenderMgr* mgr, Mii* mii); //80782498: the first request with it
void GXInitTexObj(GX::TexObj* texture, void* image, u16 width, u16 height, u32 format, u32 wrapS, u32 wrapT, u8 hasMipmaps); //801707f8
}

namespace Pulsar {
namespace UI {

//the game's own camera: at the height of the head's middle, so far in front of it, and so far from there to the side
static const float headY = 138.0f;
static const float cameraZ = 107.9f;
static const float cameraX = 75.5f;

//The view of one of these pictures is a pointer to its request
static void SetView(MiiRenderMgr* mgr, u32 view) {
    if(view < 0x80000000) { //the game's own
        MiiRenderMgr_SetView(mgr, view);
        return;
    }
    const MiiPicture::Request* request = reinterpret_cast<const MiiPicture::Request*>(view);
    mgr->zoom = request->zoom;
    MiiRenderMgr_SetView(mgr, 1);
    EGG::LookAtCamera* camera = mgr->renderer->screen.perspectiveCam;
    const MiiView& wanted = request->view;
    camera->position.x = wanted.x + cameraX * wanted.side;
    camera->position.y = headY + wanted.y;
    camera->position.z = cameraZ;
    camera->targetPosition.x = wanted.x;
    camera->targetPosition.y = headY + wanted.y;
    camera->targetPosition.z = 0.0f;
    camera->DoUpdateMatrix();
}
kmCall(0x8078137c, SetView);

void MiiPicture::Init(EGG::Heap* heap, u32 side, GX::TexFmt format) {
    this->side = side;
    this->format = format;
    const u32 size = side * side * (format == GX::GX_TF_RGBA8 ? 4 : 2);
    this->image = EGG::Heap::alloc(size, 0x20, heap);
    if(this->image == nullptr) return;
    memset(this->image, 0, size);
    OS::DCFlushRange(this->image, size);
    GXInitTexObj(&this->texture, this->image, side, side, format, GX::GX_CLAMP, GX::GX_CLAMP, 0);
}

void MiiPicture::Draw(Mii& mii, const MiiView& view) {
    this->request.view = view;
    this->request.zoom = view.size / (this->side * 2.0f); //it is drawn at twice its size and made smaller while it is copied
    this->isDrawn = false;
    this->hasRequest = true;
    MiiRenderMgr_Request(miiRenderMgr, &this->texture, &mii, 0, const_cast<bool*>(&this->isDrawn), reinterpret_cast<u32>(&this->request), 0, 0);
}

void MiiPicture::Cancel(Mii& mii) {
    if(this->hasRequest && !this->isDrawn) MiiRenderMgr_Cancel(miiRenderMgr, &mii);
    this->hasRequest = false;
    this->isDrawn = true;
}

GX::Color* GetMiiLight() {
    const ScnMgr* scnMgr = miiRenderMgr->renderer->scnMgr;
    if(scnMgr == nullptr || scnMgr->lightMgrHolder == nullptr) return nullptr;
    u8* const* lights = *reinterpret_cast<u8* const* const*>(reinterpret_cast<const u8*>(scnMgr->lightMgrHolder->lightMgr) + 0xc); //EGG::LightMgr::lightObjs
    return reinterpret_cast<GX::Color*>(lights[0] + 0x2c); //EGG::LightObject::color
}

void SetPaneTexture(LayoutUIControl& control, const char* paneName, void* image, u32 width, u32 height, GX::TexFmt format) {
    nw4r::lyt::Pane* pane = control.layout.GetPaneByName(paneName);
    nw4r::lyt::Material* material = pane != nullptr ? pane->GetMaterial() : static_cast<nw4r::lyt::Material*>(nullptr);
    if(material == nullptr || material->GXMemNum.texMap == 0) return;
    nw4r::lyt::TexMap& map = material->GetTexMapAry()[0];
    map.image = image;
    map.palette = nullptr;
    map.width = width;
    map.height = height;
    map.minLOD = 0.0f;
    map.maxLOD = 0.0f;
    map.LODBias = 0;
    map.paletteEntryNum = 0;
    map.bits.textureFormat = format;
    map.bits.mipmap = 0;
    map.bits.wrapS = 0; //clamp
    map.bits.wrapT = 0;
    map.bits.minFilter = 1; //linear
    map.bits.magFilter = 1;
    map.bits.biasClampEnable = 0;
    map.bits.edgeLODEnable = 0;
    map.bits.anisotropy = 0;
    map.bits.paletteFormat = 0;
}

void MiiPicture::ShowOn(LayoutUIControl& control, const char* const* panes, u32 count) const {
    for(u32 i = 0; i < count; ++i) SetPaneTexture(control, panes[i], this->image, this->side, this->side, this->format);
}

}//namespace UI
}//namespace Pulsar
