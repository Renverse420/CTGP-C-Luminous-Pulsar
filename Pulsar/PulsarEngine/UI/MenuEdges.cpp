#include <core/rvl/gx/GX.hpp>
#include <core/rvl/gx/GXTransform.hpp>
#include <core/System/SystemManager.hpp>
#include <MarioKartWii/3D/GlobeMgr.hpp>
#include <MarioKartWii/Scene/GameScene.hpp>
#include <MarioKartWii/UI/Ctrl/UIControl.hpp>
#include <MarioKartWii/UI/Page/Page.hpp>
#include <MarioKartWii/UI/Page/Other/TTSplits.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <PulsarSystem.hpp>
#include <UI/CtrlRaceBase/WideHUD.hpp>

/*HUD Position (UI/CtrlRaceBase/WideHUD.cpp) in the menus, on the title, the globe's pages and at the end of a time trial (2026-12-29, the user, with pictures of a 21:9
screen: "can you make these at the edges as well when the option is enabled", "globe as well"). The native version (WiiCompiled) shows more at the sides of a wider screen, more
above and below on a taller one, and what the game draws for a whole 16:9 screen ends there.
Every control goes through LayoutUIControl::Draw, which first works out where its panes are on the screen. For that moment only, what is known here gets another place or size:
backgrounds fill the screen, whatever the setting; with the setting on Edges the bands at the top and bottom reach the edges, and what stands in a corner goes out with it.
Nothing is kept, so the player can change the window's shape at any time. On a console and in Dolphin both factors are 1 and nothing here does anything*/
namespace Pulsar {
namespace UI {

enum EdgeWay {
    EDGE_BACKGROUND, //fills the screen
    EDGE_PICTURE, //fills it too, in its own proportions
    EDGE_TITLE, //as high as the screen; on a wider one it goes on at the sides (DrawTitleSides), so that nothing of its logo is lost
    EDGE_BAND_TOP, //goes on to the sides; its stars and texts keep their proportions
    EDGE_BAND_BOTTOM,
    EDGE_CORNER, //goes out with the corner that it stands in
    EDGE_SIDE, //goes out to its side, as high as it was
    EDGE_HINT //a line of text: goes out where it stands in a corner (IsHintInCorner)
};
struct EdgeLayout {
    const char* name;
    EdgeWay way;
};
static const EdgeLayout edgeLayouts[] = {
    { "bg", EDGE_BACKGROUND }, { "option_bg", EDGE_BACKGROUND }, { "bg_ranking", EDGE_BACKGROUND }, { "black_down", EDGE_PICTURE }, { "black_down_race", EDGE_PICTURE },
    { "title", EDGE_TITLE }, { "title_boke", EDGE_TITLE }, { "title_movie", EDGE_TITLE }, { "ending_photo_snap_bg", EDGE_PICTURE },
    { "obi_top", EDGE_BAND_TOP }, { "option_obi_top", EDGE_BAND_TOP }, { "obi_top_go", EDGE_BAND_TOP }, { "present_obi_top_driver", EDGE_BAND_TOP }, { "present_obi_top_gp", EDGE_BAND_TOP },
    { "gr_obi_top", EDGE_BAND_TOP }, { "obi_bottom", EDGE_BAND_BOTTOM }, { "obi_bottom_message", EDGE_BAND_BOTTOM }, { "obi_bottom_go", EDGE_BAND_BOTTOM },
    { "present_obi_bottom_driver", EDGE_BAND_BOTTOM }, { "present_obi_bottom_gp", EDGE_BAND_BOTTOM }, { "gr_obi_bottom", EDGE_BAND_BOTTOM },
    { "obi_top_text", EDGE_CORNER }, { "option_obi_top_text", EDGE_CORNER }, { "present_obi_top_text_driver", EDGE_CORNER }, { "present_obi_top_text_gp", EDGE_CORNER },
    { "common_w008_back", EDGE_CORNER }, { "SettingsRoundWrench", EDGE_CORNER }, { "SettingsBinder", EDGE_CORNER }, { "SettingsUpdate", EDGE_CORNER },
    { "open_icon_option", EDGE_CORNER }, { "open_icon_lisence", EDGE_CORNER }, { "open_icon_rule", EDGE_CORNER }, { "common_w105_close_text", EDGE_HINT }, { "wifi_timer", EDGE_CORNER },
    { "PULLicense", EDGE_SIDE }, { "PULLicenseBtn", EDGE_SIDE }, { "PULLicense43", EDGE_SIDE }, { "PULLicenseBtn43", EDGE_SIDE }, //the license page's two columns
};

static const EdgeLayout* FindEdgeLayout(const char* name) {
    for(u32 i = 0; i < sizeof(edgeLayouts) / sizeof(edgeLayouts[0]); ++i) if(strcmp(name, edgeLayouts[i].name) == 0) return &edgeLayouts[i];
    return nullptr;
}

static bool IsRaceScene() { return GameScene::GetCurrent()->id == SCENE_ID_RACE; }

//The section's screen size: how far the pointer of a Wii Remote goes, how far a page slides in and out, and where the finish time of a time trial comes to rest.
//The menus are laid out for 608 on a 16:9 screen too, the races for 832
static void SetScreenSize(Section& section, float widthFactor, float heightFactor) {
    static bool isChanged = false;
    if(widthFactor == 1.0f && heightFactor == 1.0f && !isChanged) return;
    const bool isAtEdges = IsHUDAtEdges();
    isChanged = isAtEdges && (widthFactor != 1.0f || heightFactor != 1.0f);
    section.pointerTranslationBoxSize.x = (IsRaceScene() && SystemManager::sInstance->isWideScreen == 1 ? 832.0f : 608.0f) * (isAtEdges ? widthFactor : 1.0f);
    section.pointerTranslationBoxSize.z = 456.0f * (isAtEdges ? heightFactor : 1.0f);
}

static const u32 drawInfoAdjusts = 0x20000000; //nw4r::lyt::DrawInfo::flag: the panes marked for it are drawn with DrawInfo::scale

static LayoutUIControl& GetControl(MainLayout* layout) { return *reinterpret_cast<LayoutUIControl*>(reinterpret_cast<u8*>(layout) - offsetof(LayoutUIControl, layout)); }

static float GetSide(float at, float middle) { return at > middle ? 1.0f : at < -middle ? -1.0f : 0.0f; } //which side of the screen, 0: in the middle

//In a corner: the course select's lines at the top left with several players, the class page's at the top right and the points' in the tab at the bottom left of a vote.
//Not: the lines under the kart of the cup select, the title over the Wii Remotes of the controllers' page (at 180, 120)
static bool IsHintInCorner(const Vec3& at) { return at.y > 150.0f || at.y < -150.0f || at.x < 0.0f && at.y > 60.0f; }

static void UpdateAtEdges(MainLayout* layout, bool isPicturePane) {
    const float widthFactor = GetScreenWidthFactor(), heightFactor = GetScreenHeightFactor();
    Section& section = *SectionMgr::sInstance->curSection;
    SetScreenSize(section, widthFactor, heightFactor);
    if(widthFactor == 1.0f && heightFactor == 1.0f) {
        layout->Update(isPicturePane); //the call this replaces
        return;
    }
    nw4r::lyt::Pane& root = *layout->layout.rootPane;
    nw4r::math::VEC2& adjust = section.drawInfo.scale; //what keeps a pane's proportions when the menus are stretched from 4:3 to 16:9
    const nw4r::math::VEC3 place = root.trans;
    const nw4r::math::VEC2 scale = root.scale, oldAdjust = adjust;
    const u32 oldFlag = section.drawInfo.flag;
    const LayoutUIControl& control = GetControl(layout);
    const Vec3& own = control.positionAndscale[0].position; //without a page's way in or out
    const Page* page = control.parentGroup->parentPage;
    const EdgeLayout* edge = FindEdgeLayout(layout->lytName);
    if(page != nullptr && page->pageId == PAGE_TT_SPLITS && IsHUDAtEdges()) { //the end of a time trial. NEW RECORD! stays in the middle
        const Pages::TTSplits& splits = *static_cast<const Pages::TTSplits*>(page);
        const float halfWidth = SystemManager::sInstance->isWideScreen == 1 ? 416.0f : 304.0f;
        const float extraX = halfWidth * (widthFactor - 1.0f), edgeX = GetHUDShiftX(halfWidth);
        if(&control == &splits.savedGhostMessage) { //to the left; its text is close to the bottom already
            root.trans.x -= edgeX;
            root.trans.y -= 228.0f * (heightFactor - 1.0f);
        }
        else if(&control == splits.ctrlRaceTimeArray[0]) { //slides from the race HUD's place to the left, to the edge of the section's screen size (SetScreenSize)
            float way = control.positionAndscale[2].position.x / (-0.524f * section.pointerTranslationBoxSize.x);
            way = way < 0.0f ? 0.0f : way > 1.0f ? 1.0f : way;
            root.trans.x += edgeX * (1.0f - way) - (edgeX - extraX) * way;
            root.trans.y += GetHUDShiftY(own.y);
        }
        else if(&control != &splits.ctrlRaceCount) { //the laps stay together: from the fourth on they stand in the screen's middle
            root.trans.x += edgeX;
            root.trans.y += GetHUDShiftY(228.0f);
        }
    }
    else if(edge != nullptr) {
        const bool isBackground = edge->way == EDGE_BACKGROUND || edge->way == EDGE_PICTURE || edge->way == EDGE_TITLE;
        if(isBackground || IsHUDAtEdges()) {
            const float extraX = 304.0f * (widthFactor - 1.0f), extraY = 228.0f * (heightFactor - 1.0f);
            if(edge->way == EDGE_TITLE) {
                const float height = heightFactor * 456.0f / layout->layout.height;
                if(height > 1.0f) {
                    root.trans.x *= height;
                    root.trans.y *= height;
                    root.scale.x *= height;
                    root.scale.z *= height;
                }
            }
            else if(isBackground) { //a layout says how large it is: one made for wider screens already isn't stretched before it has to be
                float x = widthFactor * 608.0f / layout->layout.width, y = heightFactor * 456.0f / layout->layout.height;
                if(x < 1.0f) x = 1.0f;
                if(y < 1.0f) y = 1.0f;
                if(edge->way == EDGE_PICTURE) x = y = x > y ? x : y;
                root.trans.x *= x;
                root.trans.y *= y;
                root.scale.x *= x;
                root.scale.z *= y;
            }
            else if(edge->way == EDGE_SIDE) root.trans.x += GetSide(own.x, 20.0f) * extraX;
            else if(edge->way == EDGE_CORNER || edge->way == EDGE_HINT) {
                if(edge->way == EDGE_CORNER || IsHintInCorner(own)) {
                    root.trans.x += GetSide(own.x, 20.0f) * extraX;
                    root.trans.y += GetSide(own.y, 60.0f) * extraY;
                }
            }
            else {
                root.trans.x *= widthFactor;
                root.scale.x *= widthFactor;
                if((oldFlag & drawInfoAdjusts) == 0) adjust.x = adjust.z = 1.0f; //the 4:3 menus, whose panes need no correction otherwise
                adjust.x /= widthFactor;
                section.drawInfo.flag |= drawInfoAdjusts;
                root.trans.y += edge->way == EDGE_BAND_TOP ? extraY : -extraY;
            }
        }
    }
    layout->Update(isPicturePane);
    root.trans = place;
    root.scale = scale;
    adjust = oldAdjust;
    section.drawInfo.flag = oldFlag;
}
kmCall(0x8063dc64, UpdateAtEdges); //in LayoutUIControl::Draw

//The title beside its 16:9 picture: the outermost strip of the picture, only background, as in a mirror and stretched as far as the screen goes
static void DrawTitleSides(MainLayout* layout, float widthFactor) {
    const float width = layout->layout.width, extra = (widthFactor * 608.0f - width) / 2.0f, strip = 64.0f;
    if(extra <= 0.0f) return;
    nw4r::lyt::Pane& root = *layout->layout.rootPane;
    const float x = root.trans.x, scaleX = root.scale.x, stretch = extra > strip ? extra / strip : 1.0f;
    u32 left, top, w, h;
    GX::GetScissor(&left, &top, &w, &h);
    GX::SetCullMode(GX::GX_CULL_NONE); //in the mirror a picture shows its back, which Section::Draw leaves out
    for(int side = -1; side < 2; side += 2) {
        const float seam = side * width / 2.0f;
        root.trans.x = seam * (1.0f + stretch) - x * stretch;
        root.scale.x = -scaleX * stretch;
        layout->Update(GetControl(layout).rootPane != nullptr);
        const u32 cut = static_cast<u32>(w * (0.5f + seam / (widthFactor * 608.0f)) + 0.5f);
        if(side < 0) GX::SetScissor(left, top, cut, h);
        else GX::SetScissor(left + cut, top, w - cut, h);
        layout->Draw();
    }
    GX::SetScissor(left, top, w, h);
    GX::SetCullMode(GX::GX_CULL_BACK);
    root.trans.x = x;
    root.scale.x = scaleX;
}

static void DrawAtEdges(MainLayout* layout) {
    layout->Draw(); //the call this replaces
    const float widthFactor = GetScreenWidthFactor();
    if(widthFactor == 1.0f) return;
    const EdgeLayout* edge = FindEdgeLayout(layout->lytName);
    if(edge != nullptr && edge->way == EDGE_TITLE) DrawTitleSides(layout, widthFactor);
}
kmCall(0x8063dc6c, DrawAtEdges);

//the globe's sky is a model around it, which ends beside the globe on a wider screen
static void UpdateGlobe(GlobeMgr* globe) {
    globe->Update(); //the call this replaces
    if(globe->earthmodel == nullptr) return;
    ModelDirector* sky = globe->earthmodel->ef_galaxy;
    if(sky == nullptr) return;
    const float widthFactor = GetScreenWidthFactor(), heightFactor = GetScreenHeightFactor();
    Vec3 size;
    sky->GetScale(size);
    if(size.x == widthFactor && size.y == heightFactor) return;
    size.x = widthFactor;
    size.y = heightFactor;
    sky->SetScale(size);
}
kmCall(0x80553b3c, UpdateGlobe);

}//namespace UI
}//namespace Pulsar
