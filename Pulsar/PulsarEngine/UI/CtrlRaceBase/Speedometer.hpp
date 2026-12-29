#ifndef _PULSOM_
#define _PULSOM_
#include <kamek.hpp>
#include <UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>

//Simple speedometer that uses TPLs instead of text because the default font numbers have a very ugly black outline
namespace Pulsar {
namespace UI {
class CtrlRaceSpeedo : public CtrlRaceBase {
public:
    void Init() override;
    void OnUpdate() override;
    static u32 Count();
    static void Create(Page& page, u32 index, u32 count);
private:
    struct SpeedArg {
        SpeedArg() {}
        SpeedArg(u32 hundreds, u32 tens, u32 units, u32 dot, u32 tenths, u32 hundredths, u32 thousandths) :
            hundreds(hundreds), tens(tens), units(units), dot(dot), tenths(tenths), hundredths(hundredths), thousandths(thousandths) {}
        union {
            u32 values[7];
            struct {
                u32 hundreds;
                u32 tens;
                u32 units;
                u32 dot;
                u32 tenths;
                u32 hundredths;
                u32 thousandths;
            };
        };
    };
    void Load(const char* variant, u8 id);
    enum SomLayout {
        SOM_LAYOUT_SLOTS, //characters in the layout's slots, left to right
        SOM_LAYOUT_CLASSIC, //classic speedometer
        SOM_LAYOUT_LEFT, //left speedometer
        SOM_LAYOUT_RIGHT, //right speedometer
        SOM_LAYOUT_CLASSIC_LEFT, //left classic speedometer: the classic one mirrored, then moved right of the race position if it has one
        SOM_LAYOUT_SP //mkw-sp's place and label, under the timer: "SPEED 123.45" (PULSpeedoSP), the number ending where mkw-sp's does
    };
    void Animate(const SpeedArg* args = nullptr);

    //shared by the speedometers whose characters are placed every frame, touching each other: classic, left and right
    bool InitCharLayout();
    void GetCharOffsets(const u32* chars, u32 count, float* offsets) const;
    //shared by the left and right speedometers, which both show "123.45 km/h"
    void InitKmhSpacing();
    float ScreenToDigitX(float screenX) const;
    float GetReadoutWidth(const u32* chars, u32 count) const;
    //classic speedometer
    void SetupClassicSpeedo();
    void PlaceClassicSpeedo(const u32* chars, u32 count);
    void SetupClassicLeftSpeedo();
    void PlaceClassicLeftSpeedo(const u32* chars, u32 count, u32 decimals);
    //left speedometer
    void SetupLeftSpeedo();
    void PlaceLeftSpeedo(const u32* chars, u32 count, const u32* refChars, u32 refCount);
    //right speedometer
    void SetupRightSpeedo();
    void PlaceRightSpeedo(const u32* chars, u32 count, const u32* refChars, u32 refCount);
    //mkw-sp's place and label; the lap counter moves down a line for it, as in mkw-sp, and in battles the red and blue teams' score
    void SetupSPSpeedo();
    void PlaceSPSpeedo(const u32* chars, u32 count, u32 decimals);
    void MoveHudForSP();
    enum SPMoved { SP_MOVED_LAP, SP_MOVED_SCORE, SP_MOVED_COUNT };
    bool hasSPBaseY[SP_MOVED_COUNT]; //spBaseY read: the race HUD runs Init twice, and by the second run they have moved
    float spBaseY[SP_MOVED_COUNT]; //the first player's lap counter's and the teams' score's y as their brctr places them

    u8 somLayout;
    bool centerOnInputDisplay; //centered under the input display (left) or its mirrored spot (right), against the edge of the screen when there is none
    //classic, left and right speedometers: the digit panes are placed every frame, and km/h too on the left and right ones
    float edgeX; //against the edge of the screen; left: leftmost the first digit's glyph may start, right: rightmost km/h may end
    float centerX; //left: middle of the input display, right: the same mirrored to the right side of the screen
    float digitTexel; //width of one texel of the digit textures
    float digitAdvance; //distance between the centers of two digits
    float dotLeadAdvance; //digit to dot
    float dotTrailAdvance; //dot to digit
    float kmhOffset; //km/h center minus the right edge of the number's glyphs
    float kmhTail; //right edge of km/h's glyphs minus the right edge of the number's glyphs
    //left classic speedometer
    float layoutKmhX; //km/h's x in PULSpeedo.brlyt, read in Load: the race HUD runs Init twice (Page::Init, then Page::Activate both call
                      //ControlGroup::InitControls) and by the second run km/h has been moved
    float mirroredKmhX; //km/h's x mirrored from the classic one's
    float rankEdgeX; //leftmost the readout's glyphs may start: right of the race position
    float kmhHalfWidth; //half the width of km/h's glyphs
    nw4r::lyt::Pane* kmhPane;
    nw4r::lyt::Pane* digitPanes[7];
};

//Kazuki's speedometer (the Speedometer setting's Kazuki, 2026-12-21): his layout and control as another pack's RaceAssets.szs has them
//(game_image/blyt/speedometer_layout.brlyt, ctrl/speedometer.brctr, timg/speedometer_kmh.tpl) and his way of showing the speed: one line of
//text in the layout's text pane, its digits written as the circled numbers U+2460-U+2469 and the dot as U+246B, which the game's
//kart_kanji_font draws as 3D digits
class CtrlRaceSpeedoKazuki : public CtrlRaceBase {
public:
    void Init() override;
    void OnUpdate() override;
    static u32 Count();
    static void Create(Page& page, u32 index, u32 count);
private:
    void Load(u8 id);
    //the number centered over km/h every frame, as the classic speedometer's (2026-12-21)
    void PlaceNumber(const u32* chars, u32 count, u32 decimals);
    nw4r::lyt::Pane* textPane; //speedometer_spd: its text right-aligned on its right edge
    nw4r::lyt::Pane* kmhPane; //speedometer_kmh
    float layoutKmhCenterX; //km/h's middle as the brlyt places it, read in Load: the race HUD runs Init twice, and km/h may have moved by then
    float edgeX; //rightmost the number's glyphs may end: the right edge of the screen, less a margin
};

//the MKW-SP speedometer is on this race's HUD (one speedometer, the MKW-SP option): its SPEED line is under the timer, where the game's
//team score is (which it moves down, MoveHudForSP), and the Extended Teams battles' team totals (ExtendedTeamTotals.cpp)
bool IsSPSpeedometerShown();
//for where they go on a screen that isn't 16:9 (WideHUD.cpp)
bool IsClassicLeftSpeedometerShown();
bool IsPulsarLeftSpeedometerShown();

}//namespace UI
}//namespace Pulsar

#endif