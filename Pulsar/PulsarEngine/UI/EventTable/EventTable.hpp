#ifndef _PUL_EVENTTABLE_
#define _PUL_EVENTTABLE_
#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Menu/Menu.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <MarioKartWii/Race/RaceData.hpp>
#include <MarioKartWii/Mii/MiiGroup.hpp>
#include <core/nw4r/ut/Font.hpp>
#include <core/nw4r/lyt/TexMap.hpp>
#include <UI/UI.hpp>

namespace Pulsar {
namespace UI {

/*
    The Event Table: everyone's points in the friend room GP so far, opened from the room's member list before each race (the VR page,
    "Check Members": ExpVR) with Z on a GameCube controller or - on a Wii Remote or Classic Controller, as another pack has it. A row per
    player, best first: the place, the Mii's face, the name, the points of each block of 4 races (1-4, 5-8...: the one being played so
    far) and the total; this console's players' rows are orange. Up to 10 players the rows are the race results' height, more make them
    smaller. With Extended Teams, each player's row takes their team's color (this console's keep their checker and border, in the team's
    colors), and a section under the players gives each team's place, name, block points and total (its members' sums; a block is "-"
    when a member's is), best first.
    With more blocks than columns the first column takes the oldest ones. B, Back, Z or - close it, and it closes itself just before the
    vote's timer ends, which the VR page below handles.

    The totals are the ones the game sends with each player's SELECT packet (sumPoints), the same on every console. The blocks come from
    what this console saw: after each race, every player's points before and after it (RecordRace, from the GP leaderboards, where the
    game adds the race's points); a block this console didn't see (it joined the room mid GP) shows "-".

    The room mode (2026-12-15): made in a friend room's section, the page shows the room's table of whole GPs instead (RoomTable.hpp):
    a column per GP ("GP 1" to "GP 3"), opened by the room itself after each GP and with - / L / Z there (ExpFroom). There, + (Y on a
    GameCube controller) shows the table's QR code instead of the rows, with where its picture was saved; + or B again goes back.

    There the host can change the names and the points (asked 2026-12-23): Up from Back goes into the table, and a button in the number pad's
    look (cell) lies over the chosen name or score; the pointer brings it to where it points. A on a name opens the keyboard (Keyboard), on a
    score the number pad. RoomTable keeps the changes and gives them to the other consoles; every console's page shows them as they come,
    in its QR code too. With more players than rows (those who left are in the table too) the cursor scrolls it.

    The header and the rows are UIAssets' control/ctrl/EventTableRow.brctr and control/blyt/EventTableRow.brlyt, made for this page (no
    animations) in the race results' style (Race.szs' position_12players.brlyt): everything in et_null, location adjusted (flags 0x07)
    so that in 16:9 the row keeps its 4:3 shape. Pictures: plate_top and plate_bot (a white glass, ht_squareWhite_00.tpl tinted by
    their vertex colors), local (this console's orange plate: tt_pattern_chek_bokashi_32x32.tpl, C0 255,100,0 and C1 255,180,0, as
    the race's select_base) and border (black, around it), hilite (the white line along the top), shade (the shadow below), and in
    icon_null the Mii's face chara_icon and its black silhouette chara_icon_sha (SetMiiPane). Text boxes rank, name (left in the file, centered by LoadRow),
    b0-b3 and total, in kart_kanji_font (the font outlines them in black; their color fills them). The page places, sizes, colors and
    shows them; its texts are the asset BMG's BMG_EVENT_TABLE_* (UI.hpp). The QR code is a row's plate_top with the code's texture.
*/
class EventTablePage : public Pages::MenuInteractable {
public:
    static const PulPageId id = PULPAGE_EVENTTABLE;
    static const u32 maxPlayers = 12;
    static const u32 maxColumns = 4; //blocks of races shown; more are merged into the first column
    static const u32 maxTeams = 6; //rows for Extended Teams' teams: the best 6 of the teams in play (TEAM_COUNT is 15 since 2026-12-14)
    static const u32 qrTextureSide = 192; //texels: the biggest code (177 modules) with its light border, in IA4's 8 texel tiles
    static const u8 noPlayer = 0xFF;
    static void CreateRecords(); //the players' points of every race; once, by System::Init

    EventTablePage();
    ~EventTablePage() override;
    void OnInit() override;
    void OnActivate() override;
    void OnDeactivate() override;
    void BeforeControlUpdate() override;
    int GetActivePlayerBitfield() const override;
    int GetPlayerBitfield() const override;
    ManipulatorManager& GetManipulatorManager() override;
    UIControl* CreateExternalControl(u32 id) override;
    UIControl* CreateControl(u32 id) override;
    void SetButtonHandlers(PushButton& button) override;

    static bool IsAvailable(); //a friend room's vote, with this page and the SELECT data
    static bool IsTogglePressed(); //Z (GameCube controller) or - (Wii Remote, Classic Controller), just pressed by a local player
    static bool IsQRPressed(); //Y (GameCube controller) or + (Wii Remote, Classic Controller)
    static u32 GetHintBmg(); //"Press Z/- for Event Table", for player 1's controller
    static bool IsClosingSoon(); //the vote's timer is about to end: the table doesn't open, or closes
    static bool IsRoomClosing(); //the friend room is going on to a GP (or ending): it only does once its own page is on top again

    //The game's points: RecordRace after RacedataScenario::UpdatePoints (the GP leaderboards, Race/CommonRace.cpp), OnRaceSetUp when the
    //vote sets up the next race (SELECTStageMgr::PrepareRace's hook). The GP's last race also gives the room's table its next GP
    static void RecordRace(const RacedataScenario& scenario);
    static void OnRaceSetUp();

    static bool IsRoomHost(); //this console is the friend room's host: it can change the room's table
    static bool IsOnGameCube(); //player 1's controller

    static bool isNextInRoom; //set while the friend room's section makes its page (ExpSection::CreatePulPages): its room mode
    //the room's page for its table: its rows and team rows, and about how much memory it takes (ExpSection::CreatePulPages makes it if
    //the section has that much left)
    static void GetRoomControls(u8& rows, u8& teams);
    static u32 GetRoomPageSize();
    static bool isRoomTeamSectionDropped; //the room's page leaves its teams' section out: the section's heap hasn't the memory for all of it

    struct View; //what Show draws: the vote's GP (Fill) or the room's table (FillRoom)

private:
    void OnBackPress(u32 hudSlotId);
    void OnBackButtonClick(PushButton& button, u32 hudSlotId);
    void OnButtonClick(PushButton& button, u32 hudSlotId); //the cell
    void OnButtonSelect(PushButton& button, u32 hudSlotId) {}
    void OnButtonDeselect(PushButton& button, u32 hudSlotId) {}
    void Close(u32 animDirection, float delay);
    void Fill();
    void FillRoom();
    void Show(const View& view);
    void LoadRow(LayoutUIControl& row); //an EventTableRow control
    void LoadRoomMiis(); //the faces of the players in rowPlayers
    void CheckQR(); //can the table have a code
    void MakeQR();
    void ShowQRView();
    void RestoreHeader(); //its plate_top's own texture again, after the QR view
    void SetQRShown(bool isShown);
    void UpdateQRStatus();
    void SetRoomBottomText();
    void OnTableChanged();

    //the host's cursor over the room's table: its columns are the name (0) and the GPs (1 on)
    void OnDirectionPress(u32 hudSlotId) {} //HandleCursor reads them, held ones too
    void OnNamePick(const wchar_t* name);
    void OnPointsPick(u32 points);
    void HandleCursor();
    bool GetPointedCell(const Vec2& pointer, u32& row, u32& column);
    u32 GetFirstColumn() const; //0, or 1 without a keyboard page
    void MoveCell(u32 player, u32 column, bool isByPointer);
    void LeaveCells(); //to the back button
    void ShowCell(); //over its row's text, or hidden

    struct Grid { //where Show put the rows and the cells, in the rows' units
        float firstRowY;
        float pitch;
        float rowHeight;
        float x[1 + maxColumns]; //the middle of each column
        float width[1 + maxColumns];
    };

    LayoutUIControl header; //the blocks' races and "Total"
    LayoutUIControl rows[maxPlayers];
    LayoutUIControl teamHeader; //Extended Teams: the teams' section under the players, its header as the top one
    LayoutUIControl teamRows[maxTeams];
    PtmfHolder_2A<EventTablePage, void, PushButton&, u32> onBackButtonClickHandler;
    bool isClosing;
    bool isRoomPage; //made in a friend room's section: the room's table
    u8 rowControls; //the rows made (the vote's: all; the room's: its table's players, as many as it shows): each costs about 25 KB, and
    u8 teamControls; //the room after a GP has some 630 KB free. Team rows, the teams' header with them (none if 0)
    bool isQRShown;
    bool hasQR;
    u32 framesToRefresh; //the SELECT packets keep coming: the table is filled again now and then
    u32 shownPictureState; //the picture's state the status line was made for
    MiiGroup* roomMiis; //the room mode's faces, as many as rows; only the room's page has one (a MiiGroup never Init'ed crashes in its destructor)
    u8 roomMiiPlayers[maxPlayers]; //the table's player each holds, noPlayer for none: a face stays where it is when the order changes
    u8* qrTexture; //IA4, qrSide x qrSide, with room for the biggest code: the page's memory only comes while its section loads
    u8* qrWork; //the encoder's
    u32 qrSide; //0: no code was made yet
    u32 qrChanges; //the table's changeCount the code was made for
    nw4r::lyt::TexMap headerTexMap; //the header's plate_top as the layout has it: the QR view shows the code there
    GX::ColorS10 headerColors[2];
    wchar_t statusText[96];

    bool canEdit; //the room's page on the host's console
    bool isCellUp; //the cursor is in the table
    bool isComingBack; //from the keyboard or the number pad
    u8 cursorPlayer; //the table's player, whatever their place
    u8 cursorColumn;
    u8 topRow; //the place in the first row, from 0
    u8 rowPlayers[maxPlayers]; //the table's player each row shows, noPlayer for none
    u32 shownChanges; //the table's changeCount the rows show
    Grid grid;
    PushButton* cell; //only made with canEdit
    PtmfHolder_1A<EventTablePage, void, u32> onDirectionPressHandler;
    PtmfHolder_1A<EventTablePage, void, const wchar_t*> onNamePickHandler;
    PtmfHolder_1A<EventTablePage, void, u32> onPointsPickHandler;
};

}//namespace UI
}//namespace Pulsar
#endif
