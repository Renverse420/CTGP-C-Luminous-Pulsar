#include <MarioKartWii/UI/Layout/ControlLoader.hpp>
#include <Settings/SettingsParam.hpp>
#include <Settings/UI/ModeBubble.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace UI {
namespace ModeBubble {

static const float capWidth = 37.0f; //window_l and window_r, the pill's round ends
static const int flashFrames = 40; //bright red to dark red and back, 1.5 times a second

void Load(LayoutUIControl& bubble) {
    //The group list can't be nullptr, unlike for a brctr without groups: the loader looks each of the brctr's groups (fade_in, meet...) up
    //in it, and reading a nullptr list crashed going online. A list without groups leaves them all out, as the game does for the globe's
    //Mii name
    static const char* noAnimGroups[2] = { nullptr, nullptr };
    ControlLoader loader(&bubble);
    loader.Load(UI::controlFolder, "PULModeBubble", "Comment", noAnimGroups);
    bubble.SetPaneVisibility("window_c", false);
    bubble.isHidden = true;
}

u32 GetBmg(u8 hostGameMode) {
    switch(hostGameMode) {
        case HOSTGAMEMODE_OTT: return BMG_ROOM_MODE_OTT;
        case HOSTGAMEMODE_KO: return BMG_ROOM_MODE_KO;
        case HOSTGAMEMODE_MOGI: return BMG_ROOM_MODE_MOGI;
        case HOSTGAMEMODE_BATTLE: return BMG_ROOM_MODE_BATTLE;
        case HOSTGAMEMODE_WORLDWIDE: return BMG_ROOM_MODE_WORLDWIDE;
        case HOSTLIVEMODE_OTTWORLDWIDE: return BMG_ROOM_MODE_OTTWORLDWIDE; //Worldwide on Online TT (Mgr::GetHostLiveMode)
        default: return BMG_ROOM_MODE_NORMAL;
    }
}

//half the pill's middle: half the text's width in kart_kanji_font (the texts' font attribute 1) at the layout's font size (38.7), and 12
static float GetHalfWidth(u32 bmgId) {
    switch(bmgId) {
        case BMG_ROOM_MODE_OTT: return 157.0f; //"MODE: ONLINE TT", 289 wide
        case BMG_ROOM_MODE_KO: return 96.0f; //"MODE: KO", 167
        case BMG_ROOM_MODE_MOGI: return 113.0f; //"MODE: MOGI", 203
        //2026-12-14, from kart_kanji_font's CWDH widths scaled as the ones above (about 0.72 to 0.79 of the raw sums), a little generous
        case BMG_ROOM_MODE_BATTLE: return 136.0f; //"MODE: BATTLE", about 245
        case BMG_ROOM_MODE_WORLDWIDE: return 178.0f; //"MODE: WORLDWIDE", about 330
        case BMG_ROOM_MODE_OTTWORLDWIDE: return 210.0f; //"MODE: OTT WORLDWIDE", about 395
        case BMG_ROOM_SERVER_CONNECTED: return 188.0f; //"SERVER: CONNECTED", 352
        case BMG_ROOM_SERVER_NO_ANSWER: return 189.0f; //"SERVER: NO ANSWER", 353
        case BMG_ROOM_SERVER_NOT_FOUND: return 184.0f; //"SERVER: NOT FOUND", 344
        case BMG_ROOM_SERVER_CODE_IN_USE: return 192.0f; //"SERVER: CODE IN USE", 359
        case BMG_ROOM_SERVER_OFF: return 119.0f; //"SERVER: OFF", 214
        default: return 142.0f; //"MODE: NORMAL", 259
    }
}

float Shape(LayoutUIControl& bubble, u32 bmgId) {
    bubble.SetMessage(bmgId);
    const float half = GetHalfWidth(bmgId);
    lyt::Pane* left = bubble.layout.GetPaneByName("window_normal_l"); //its right side is its place
    lyt::Pane* right = bubble.layout.GetPaneByName("window_normal_r"); //its left side is
    left->trans.x = 0.0f;
    left->size.x = half;
    right->trans.x = 0.0f;
    right->size.x = half;
    bubble.layout.GetPaneByName("window_l")->trans.x = -(half + capWidth / 2);
    bubble.layout.GetPaneByName("window_r")->trans.x = half + capWidth / 2;
    return 2.0f * (half + capWidth);
}

//the fill is material C1 (the game's own "meet" message makes the bubble red the same way)
void Flash(LayoutUIControl& bubble, u32 frame) {
    const int halfFlash = flashFrames / 2;
    const int phase = frame % flashFrames;
    const int dark = phase < halfFlash ? phase : flashFrames - phase; //0 (bright) to halfFlash (dark)
    const s16 red = 255 - (255 - 140) * dark / halfFlash;
    const s16 green = 40 - 40 * dark / halfFlash;
    static const char* pieces[4] = { "window_normal_l", "window_normal_r", "window_l", "window_r" };
    for(int i = 0; i < 4; ++i) {
        lyt::Material* material = bubble.layout.GetPaneByName(pieces[i])->GetMaterial();
        material->tevColours[1].r = red;
        material->tevColours[1].g = green;
        material->tevColours[1].b = green;
    }
}

}//namespace ModeBubble
}//namespace UI
}//namespace Pulsar
