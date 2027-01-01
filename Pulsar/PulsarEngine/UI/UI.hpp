#ifndef _PULUI_
#define _PULUI_
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <MarioKartWii/UI/Ctrl/UIControl.hpp>
#include <UI/DisplayFC.hpp>
#include <MarioKartWii/File/BMG.hpp>

extern "C" u16 pulTextBoxBytes; //MiscUI.cpp: the text memory the next text boxes built get (the BMG size patch)

namespace Pulsar {
namespace UI {

/*
A text box the game builds gets room for 64 characters when its layout asks for 40 or fewer, for 147 when it asks for more (the BMG size
patch in MiscUI.cpp), so that the pack's longer texts fit. With 147 it costs about 3.8 KB of the menu's memory: 24 bytes a character for the
game's glyphs (Text::PaneHandler::Init) and the text itself. A page of the pack whose controls need less, or more, says so while it loads
them, with one of these in the scope of the Load:
    TextBoxChars chars(24); //names and numbers
    loader.Load(...);
A longer text is cut at that length, as at 147 (nw4r::lyt::TextBox::SetString). Only around the pack's own controls: a page's title, bottom
text and Back button are the game's and stay as they are
*/
class TextBoxChars {
public:
    static const u32 usual = 147;
    explicit TextBoxChars(u32 chars) : previous(pulTextBoxBytes) { pulTextBoxBytes = static_cast<u16>((chars + 1) * 2); }
    ~TextBoxChars();
private:
    u16 previous;
};

void ChangeImage(LayoutUIControl& control, const char* paneName, const char* tplName);
const wchar_t* GetCustomMsg(s32 bmgId);
const wchar_t* GetConfigMsg(s32 bmgId); //of Config.pul alone, on any thread; nullptr: it has no such text
void UnbindRLMC(lyt::Material* mat);
void ResetMatColor(lyt::Pane* pane, u32 color);
const wchar_t* GetCommonMsg(s32 bmgId, const LayoutUIControl* control);
/*Expanded pages: (do not necessitate a PulPageId)
-ExpGhostSelect
-ExpFroom
-ExpFroomMessages (only static variables)
-ExpOptions
-ExpSinglePlayer
-ExpWFCMain
-ExpVR
-ExpCharacterSelect
-ExpKartSelect
-ExpBattleKartSelect
-ExpMultiKartSelect

*/
enum PulPageId {

    PULPAGE_INITIAL = 0x100,
    PULPAGE_CHOOSENEXT = PULPAGE_INITIAL,
    PULPAGE_TEAMSELECT,
    PULPAGE_ROOMKICK,
    PULPAGE_KORACEEND,
    PULPAGE_KOWINNER,
    PULPAGE_SETTINGS,
    PULPAGE_NUMBERPAD,
    PULPAGE_VARIANTSELECT,
    PULPAGE_EXTENDEDTEAMSELECT,
    PULPAGE_EXTENDEDTEAMS_RESULT_TOTAL,
    PULPAGE_EXTENDEDTEAMS_RESULT_TOTAL_IRREGULAR,
    PULPAGE_CTORDER, //popup over the cup select (SlotExpansion/UI/CTOrderPopup)
    PULPAGE_EVENTTABLE, //the friend room GP's points, over the VR page (UI/EventTable)
    PULPAGE_CUPORGANIZER, //the player's own cups, from the cup select (SlotExpansion/UI/CupOrganizer)
    PULPAGE_UPDATE, //over the main menu or the license page: a newer beta, and its download (Update/UpdatePage)
    PULPAGE_KEYBOARD, //the names of the friend room's table, for its host (UI/EventTable/KeyboardPage)
    PULPAGE_TRACKFINDER, //the tracks by name, over the cup select (SlotExpansion/UI/TrackFinder)
    PULPAGE_MIICREATOR, //from the License Settings (UI/MiiCreator/MiiCreatorPage)
    PULPAGE_ROOMLIST, //the worldwide rooms, before the search for one (UI/RoomList)

    PULPAGE_MAX = PULPAGE_ROOMLIST - PULPAGE_INITIAL + 1
};

class ExpSection : public Section { //u32 id -> either a standard pageId but can also be a PulPageId
public:
    static ExpSection* GetSection() { return reinterpret_cast<ExpSection*>(SectionMgr::sInstance->curSection); }

    static void CreatePages(ExpSection& self, SectionId id);
    void CreatePulPages();
    static void CreateAndInitPage(ExpSection& self, u32 id);
    static void SetNextPage(u32 id, u32 animDirection);
    static void DisposePulPages(SectionPad& pad, bool enablePointer);
    static void AddPageLayer(ExpSection& self, u32 id);
    static Page* AddPageLayerAnimatedReturnTopLayer(ExpSection& self, u32 id, u32 animDirection);
    static bool IsTopLayer(const Page& page); //no other page is over it


    template<class T>
    inline T* GetPulPage() const {
        static_assert(is_base_of<Page, T>::value, "Not a Page");
        return static_cast<T*>(this->pulPages[T::id - PULPAGE_INITIAL]);
    }

    template<class T>
    inline T* GetPulPage(PulPageId id) const {
        static_assert(is_base_of<Page, T>::value, "Not a Page");
        return static_cast<T*>(this->pulPages[id - PULPAGE_INITIAL]);
    }
    inline void SetPulPage(Page* t, PulPageId id) { this->pulPages[id - PULPAGE_INITIAL] = t; }

    Page* pulPages[PULPAGE_MAX];
    bool hasAutoVote;
};

//Simple enum of BMGs, making any change much easier as everything is centralized here
enum BMG {
    //vanilla
    BMG_PLEASE_WAIT_A_MOMENT = 0x401,
    BMG_SAVED_GHOST = 0x45b,
    BMG_FINISH = 0x4b5,
    BMG_SCORE_PTS = 0x521,
    BMG_SCORE_POINTS = 0x523,
    BMG_DISPLAY_TIME = 0x578,
    BMG_FRIEND_CODE = 0x83e, //2110, three numbers
    BMG_YES = 0x7d2,
    BMG_NO = 0x7d3,
    BMG_LICENSE_TITLE = 0x838, //2104, the license page's
    BMG_TIME_TRIALS = 0xbb9,
    BMG_LICENSE_NEW = 0x1781, //6017
    BMG_LICENSE_SETTINGS = 0x1b58, //7000, its button to the settings

    BMG_GP_BOTTOM_TEXT = 0xd20,
    BMG_GP_GOLD_TROPHY = 0xd2a,
    BMG_GP_SILVER_TROPHY = 0xd2b,
    BMG_GP_BRONZE_TROPHY = 0xd2c,
    BMG_GP_RANK_3STARS = 0xd2d,
    BMG_GP_RANK_2STARS = 0xd2e,
    BMG_GP_RANK_1STAR = 0xd2f,
    BMG_GP_RANK_A = 0xd30,
    BMG_GP_RANK_B = 0xd31,
    BMG_GP_RANK_C = 0xd32,
    BMG_GP_RANK_D = 0xd33,
    BMG_GP_RANK_E = 0xd34,
    BMG_GP_RANK_F = 0xd35, //unused
    BMG_GP_BLANK = 0xd36,

    BMG_CHOOSE_GHOST_DATA = 0xd4f,
    BMG_DISCONNECTED_FROM_OTHER_PLAYERS = 0xfb2,
    BMG_BACK = 0x7d1, //the game's text for its Back button
    BMG_DIGIT = 0x13f1, //one digit: the game's number box (NumericEditBox) writes its digits with it, the pack's asset BMG has it too
    BMG_PLAY_GP = 0x100e,
    BMG_PLAY_TEAM_GP = 0x100f,
    BMG_RATING = 0x106a, //vr/br value + "rating" under
    BMG_RACE_WITH11P = 0x10da,
    BMG_BATTLE_WITH6P = 0x10db,
    BMG_READY_TO_RACE = 0x1105,
    BMG_CHALLENGE_GHOST = 0x177b,
    BMG_WATCH_REPLAY = 0x177c,
    BMG_NUMBER = 0x2044,
    BMG_PERCENT_MENU = 0x2048,
    BMG_KICK_BOTTOM = 0x2179,
    BMG_KICK_CONFIRM = 0x217A,
    BMG_REGCUPS = 0x23f0,
    BMG_BATTLE_CUPS = 0x2489, //+ cup: the battle cup select's cup names, the game's 2 and the assets' 2 more (ExpBattleCupSelect)
    BMG_REGS = 0x2454,
    BMG_BATTLE = 0x2498, //+ course id: the arenas' names (getArenaBmgId), for the 20 places of SlotExpansion/BattleArenas.hpp too
    BMG_MII_NAME = 0x251d,
    BMG_TIMER_DIFF_MINUS = 0x25b3,
    BMG_TIMER_DIFF_PLUS = 0x25b4,

    //race
    BMG_INFO_DISPLAY = 0x2700,
    BMG_TROPHY_EARNED = 0x2701,
    BMG_GP_RACE = 0x2702,
    BMG_CHOOSE_NEXT = 0x2703,
    BMG_RANDOM_TRACK = 0x2704,
    BMG_PERCENT_RACE = 0x2705,
    BMG_NUMBER_RACE = 0x2706,

    //Menu
    BMG_TT_MODE_BUTTONS = 0x2800,
    BMG_TT_MODE_BOTTOM_CUP = 0x2810,
    BMG_TT_MODE_BOTTOM_SINGLE = 0x2820,
    BMG_TT_BOTTOM_CUP_NOTROPHY = 0x282f,
    BMG_TT_BOTTOM_CUP = 0x2830,

    BMG_TT_BOTTOM_COURSE_NOTROPHY = 0x2831,
    BMG_TT_BOTTOM_COURSE = 0x2832,


    BMG_NO_TROPHY = 0x2833,
    BMG_TROPHY = 0x2834,

    BMG_FAV_GHOST = 0x2835,

    BMG_SELECT_GHOST = 0x2840,
    BMG_GHOST_SELECTED = 0x2841,
    BMG_GHOST_SELECTED_COUNTER = 0x2842,
    BMG_RANDOM_TROPHIES_MISSING = 0x2843,
    BMG_RANDOM_CUP = 0x2844,
    BMG_RANDOM_TROPHIES_MISSING_GCN = 0x2845,
    BMG_RANDOM_ALL_TROPHIES_GCN = 0x2846,
    BMG_DATE = 0x2847,
    BMG_NINTENDO = 0x2848,
    BMG_TEXT = 0x2849,
    BMG_TEAM_SELECT = 0x284a,
    BMG_ROOM_DENY = 0x284b,
    BMG_TOO_MANY_DENIES = 0x284c,
    BMG_RESULT_INFO = 0x284d,
    BMG_CT_ORDER_HINT = 0x284e, //cup select, under the character: "Press L+R for CT Layout", which opens the CT order popup (pack asset BMG)
    BMG_CT_ORDER_HINT_WIIMOTE = 0x284f, //the same with -, for a Wii Remote

    //OTT
    BMG_OTT_WW_BOTTOM = 0x2850,
    BMG_OTT_BUTTON = 0x2851,
    BMG_OTT_PLAYING = 0x2852,
    BMG_OTT_TITLE_TEXT = 0x2853,
    BMG_OTT_TIME_DIFF = 0x2854,

    //KO
    BMG_KO_OUT = 0x2860,
    BMG_KO_WINNER = 0x2861,
    //these 3 need to follow each other
    BMG_KO_AVERAGE_PERCENT_TITLE = 0x2862,
    BMG_KO_TIME_DANGER_TITLE = 0x2863,
    BMG_KO_ALMOST_OUT_TITLE = 0x2864,

    BMG_KO_ELIM_START_NONE = 0x2865,
    BMG_KO_ELIM_START_SINGLE = 0x2866,
    BMG_KO_ELIM_START_DOUBLE = 0x2867,
    BMG_KO_ELIM_START_TRIPLE = 0x2868,
    BMG_KO_ELIM_START_QUADRUPLE = 0x2869,
    BMG_KO_RACEEND_SPECTATE = 0x286a,
    BMG_KO_RACEEND_QUIT = 0x286b,
    BMG_KO_TIE = 0x286c,

    //Event Table (UI/EventTable), in the pack's asset BMG; {0} and {1} are intToPass[0] and [1]
    BMG_EVENT_TABLE_TITLE = 0x2870, //"Event Table"
    BMG_EVENT_TABLE_HINT = 0x2871, //"Press Z for Event Table": the VR page, a GameCube controller
    BMG_EVENT_TABLE_HINT_MINUS = 0x2872, //"Press - for Event Table": a Wii Remote or a Classic Controller
    BMG_EVENT_TABLE_AFTER_RACE = 0x2873, //"After race {0} of {1}"
    BMG_EVENT_TABLE_AFTER_RACE_ENDLESS = 0x2874, //"After race {0}": no set number of races (a KO room)
    BMG_EVENT_TABLE_NO_RACE = 0x2875, //"Before race 1 of {1}"
    BMG_EVENT_TABLE_NO_RACE_ENDLESS = 0x2876, //"Before race 1"
    BMG_EVENT_TABLE_TOTAL = 0x2877, //"Total": the header
    BMG_EVENT_TABLE_RACES = 0x2878, //"{0}-{1}": a column's races, in the header
    BMG_EVENT_TABLE_UNKNOWN = 0x2879, //"-": points this console didn't see
    BMG_EVENT_TABLE_RANK = 0x2880, //+0 to +11: "1st" to "12th"
    BMG_EVENT_TABLE_GP = 0x288c, //"GP {0}": the room table's columns (RoomTable)
    BMG_EVENT_TABLE_AFTER_GP = 0x288d, //"After GP {0} of {1}"
    BMG_EVENT_TABLE_AFTER_GP_PLUS = 0x288e, //"After GP {0} of {1}. Press + for the QR code": a Wii Remote or a Classic Controller
    BMG_EVENT_TABLE_AFTER_GP_Y = 0x288f, //"After GP {0} of {1}. Press Y for the QR code": a GameCube controller
    BMG_EVENT_TABLE_QR_CAPTION = 0x2890, //over the room table's QR code
    //the room's host can change the table: its three bottom texts then (as the ones from 0x288d), and what changes a name or points
    BMG_EVENT_TABLE_EDIT = 0x2891, //"Pick a name or score to change it": the host's bottom text
    BMG_EVENT_TABLE_EDIT_PLUS = 0x2892,
    BMG_EVENT_TABLE_EDIT_Y = 0x2893,
    BMG_EVENT_TABLE_NAME = 0x2894, //the keyboard's title
    BMG_EVENT_TABLE_POINTS = 0x2895, //the number pad's title
    BMG_EVENT_TABLE_POINTS_BOTTOM = 0x2896, //its bottom text: whose (strings[0]), the GP {1}, the highest value {0}
    //the keyboard (UI/EventTable/KeyboardPage)
    BMG_KEYBOARD_BOTTOM = 0x2897, //"-: Delete   +: OK"
    BMG_KEYBOARD_BOTTOM_GCN = 0x2898, //"X: Delete   START: OK"
    BMG_KEYBOARD_SPACE = 0x2899,
    BMG_KEYBOARD_TEXT = 0x289a, //the text in its box (strings[0]) with the caret
    BMG_KEYBOARD_TEXT_NO_CARET = 0x289b, //the same with a clear one, so that the text stays in its place while the caret blinks

    BMG_SETTINGSBUTTON_BOTTOM = 0x2901,
    BMG_TEAMS_BOTTOM = 0x2910,
    BMG_TEAMS_ENABLED = 0x2912,
    BMG_TEAMS_DISABLED = 0x2913,

    //froom
    BMG_PLAY_OTT = 0x2914,
    BMG_PLAY_KO = 0x2915,
    BMG_PLAY_OTTKO = 0x2916,
    BMG_PLAY_TEAM_OTT = 0x2917,
    BMG_PLAY_TEAM_KO = 0x2918,
    BMG_PLAY_TEAM_OTTKO = 0x2919,

    //the host's Game Mode, in a red bubble (ModeBubble) in the friend room's corner (ExpFroom), and under its start message (ExpGlobe, not
    //for Normal): "MODE: ONLINE TT", "MODE: KO", "MODE: MOGI", "MODE: NORMAL"
    BMG_ROOM_MODE_OTT = 0x2920,
    BMG_ROOM_MODE_KO = 0x2921,
    BMG_ROOM_MODE_MOGI = 0x2922,
    BMG_ROOM_MODE_NORMAL = 0x2923,
    BMG_ROOM_SERVER_CONNECTED = 0x2924, //a Direct Join room's room server bubble (ExpFroom), one per DirectJoin::TraversalStatus
    BMG_ROOM_SERVER_NO_ANSWER = 0x2925,
    BMG_ROOM_SERVER_NOT_FOUND = 0x2926,
    BMG_ROOM_SERVER_CODE_IN_USE = 0x2927,
    BMG_ROOM_SERVER_OFF = 0x2928,
    BMG_ROOM_MODE_BATTLE = 0x2929, //2026-12-14, Game Mode's new options: "MODE: BATTLE", "MODE: WORLDWIDE", "MODE: OTT WORLDWIDE"
    BMG_ROOM_MODE_WORLDWIDE = 0x292a,
    BMG_ROOM_MODE_OTTWORLDWIDE = 0x292b,

    //the custom battle arenas' authors (SlotExpansion/BattleArenas.hpp): 10, by place from the game's first arena id (0x20)
    BMG_ARENA_AUTHORS = 0x2940,
    BMG_ARENA_NONE = 0x295f, //nothing: a battle cup's place without an arena
    BMG_GHOST_FOLDERS = 0x720000, //+ (a track's place << 4) + a version's number, in Config.pul: the folder of its times and ghosts (CupsConfig::GetTrackGhostFolder)
    BMG_ARENA_TEXTS = 0x620000, //+ an arena's number in the pack's list (SlotExpansion/BattleArenas.hpp): its name, in Config.pul as the tracks'
    BMG_ARENA_TEXT_AUTHORS = 0x621000,
    BMG_BATTLE_CUP_TEXTS = 0x622000, //+ battle cup

    //Direct Join (DirectJoin/DirectJoinUI.cpp)
    BMG_DJ_ASK_ROLE = 0x2a00,
    BMG_DJ_HOST = 0x2a01,
    BMG_DJ_JOIN = 0x2a02,
    BMG_DJ_HOST_PREP = 0x2a03,
    //BMG_DJ_TYPO = 0x2a04,
    BMG_DJ_INVALID_CODE = 0x2a05,
    BMG_DJ_LOOKING = 0x2a06,
    BMG_DJ_COULDNT_OPEN = 0x2a07,
    //BMG_DJ_NEEDS_LICENSE = 0x2a08,
    //BMG_DJ_SHARE_CODE = 0x2a09,
    BMG_DJ_HOST_FAILED = 0x2a0a,
    BMG_DJ_HOST_CLOSED = 0x2a0b,
    BMG_DJ_HOST_UNREACHABLE = 0x2a0c,
    BMG_DJ_WAITING_HOST = 0x2a0d,
    BMG_DJ_DISCLAIMER_1 = 0x2a0e,
    BMG_DJ_DISCLAIMER_2 = 0x2a0f,
    //late join (DirectJoin/LateJoin.hpp)
    BMG_DJ_ROOM_RACING = 0x2a10, //the code's search: the room's races have started, waiting for a race to get into
    BMG_DJ_ROOM_BUSY = 0x2a11, //same, with races that can't be joined halfway: waiting for the room to be back in its lobby
    BMG_DJ_JOINING_RACE = 0x2a12, //the room's waiting page, while the race's settings come in
    BMG_DJ_WATCHING_KO = 0x2a13, //the live view of a console that came into a knockout: it plays the next one, not the next race
    BMG_DJ_OTHER_TRACKS = 0x2a14, //the host has another track update than this console, or none (Tracks/TrackUpdate.hpp)

    BMG_ONLINE_MODE_QUESTION = 0x2b20, //the main menu's question (OnlineModePopup)
    BMG_ONLINE_MODE_RWFC = 0x2b21,
    BMG_ONLINE_MODE_DIRECTJOIN = 0x2b22,
    BMG_ONLINE_MODE_FAILED = 0x2b23, //the mode picked couldn't be set: the game stays on the main menu

    //the Mii creator (UI/MiiCreator), texts: packconfig\mii_creator_texts.ps1
    BMG_MIICREATOR_TITLE = 0x2b24, //also its button in the License Settings
    BMG_MIICREATOR_BUTTON = 0x2b25, //that button's bottom text
    BMG_MIICREATOR_START = 0x2b26, //its questions, with their answers
    BMG_MIICREATOR_START_COPY = 0x2b27, //the license's Mii is another console's, or one of the game's own
    BMG_MIICREATOR_NEW = 0x2b28,
    BMG_MIICREATOR_EDIT = 0x2b29,
    BMG_MIICREATOR_EDIT_COPY = 0x2b2a,
    BMG_MIICREATOR_LEAVE = 0x2b2b,
    BMG_MIICREATOR_LEAVE_YES = 0x2b2c,
    BMG_MIICREATOR_LEAVE_NO = 0x2b2d,
    BMG_MIICREATOR_SAVING = 0x2b2e,
    BMG_MIICREATOR_USE = 0x2b2f, //the Mii's name (strings[0])
    BMG_MIICREATOR_YES = 0x2b30,
    BMG_MIICREATOR_NO = 0x2b31,
    BMG_MIICREATOR_OK = 0x2b32,
    BMG_MIICREATOR_SAVED = 0x2b33, //its name
    BMG_MIICREATOR_FAILED = 0x2b34,
    BMG_MIICREATOR_FULL = 0x2b35,
    BMG_MIICREATOR_BROKEN = 0x2b36,
    BMG_MIICREATOR_NAME = 0x2b37, //the keyboard's title, and the bottom text of the key with the name
    BMG_MIICREATOR_NONAME = 0x2b38, //that key while the Mii has none
    BMG_MIICREATOR_RANDOM = 0x2b39,
    BMG_MIICREATOR_SAVE = 0x2b3a,
    BMG_MIICREATOR_PAGE = 0x2b3b, //"{0} / {1}"
    BMG_MIICREATOR_LIGHT = 0x2b3c, //how the Mii races
    BMG_MIICREATOR_MEDIUM = 0x2b3d,
    BMG_MIICREATOR_HEAVY = 0x2b3e,
    BMG_MIICREATOR_TABS = 0x2b40, //+0 to +9, the bottom texts of the tabs and of their pictures
    BMG_MIICREATOR_FEATURES = 0x2b4a, //the second page of the face
    BMG_MIICREATOR_COLORS = 0x2b50, //+ the tab
    BMG_MIICREATOR_HIGHER = 0x2b60, //the bottom texts of what moves, sizes and turns a part
    BMG_MIICREATOR_LOWER = 0x2b61,
    BMG_MIICREATOR_CLOSER = 0x2b62,
    BMG_MIICREATOR_APART = 0x2b63,
    BMG_MIICREATOR_SMALLER = 0x2b64,
    BMG_MIICREATOR_BIGGER = 0x2b65,
    BMG_MIICREATOR_TURN = 0x2b66,
    BMG_MIICREATOR_FLIP = 0x2b67,
    BMG_MIICREATOR_LEFT = 0x2b68,
    BMG_MIICREATOR_RIGHT = 0x2b69,
    BMG_MIICREATOR_TALLER = 0x2b6a,
    BMG_MIICREATOR_SHORTER = 0x2b6b,
    BMG_MIICREATOR_THINNER = 0x2b6c,
    BMG_MIICREATOR_HEAVIER = 0x2b6d,
    BMG_MIICREATOR_MALE = 0x2b70,
    BMG_MIICREATOR_FEMALE = 0x2b71,
    BMG_MIICREATOR_MORE = 0x2b72, //the grid's arrows
    BMG_MIICREATOR_RANDOM_HELP = 0x2b73,
    BMG_MIICREATOR_SAVE_HELP = 0x2b74,
    BMG_MIICREATOR_TAB_HINT = 0x2b75, //a tab's text (strings[0]) and "L / R"
    BMG_MIICREATOR_TAB_HINT_WIIMOTE = 0x2b76, //"- / +"
    BMG_MIICREATOR_FULL_EMULATOR = 0x2b77, //the native version (WiiCompiled) has no Mii Channel, and Dolphin's often isn't there
    BMG_MIICREATOR_OLD_LAUNCHER = 0x2b78,

    //save states and the item wheel in time trials (Extensions/SP): the pause menu's buttons (RaceAssets' PauseMenuTimeAttackSP) and the
    //time trial's end when the run used them
    BMG_SAVESTATE_SAVE = 0x2c00,
    BMG_SAVESTATE_LOAD = 0x2c01,
    BMG_SAVESTATES_OFF = 0x2c02, //the pause menu's Save States & Item Wheel switch
    BMG_SAVESTATES_ON = 0x2c03,
    BMG_SAVESTATE_NO_GHOST = 0x2c04,
    BMG_ITEMWHEEL_HELP_GCN = 0x2c05, //the pause menu's line under the buttons while Save States & Item Wheel is selected: the button on that controller
    BMG_ITEMWHEEL_HELP_CLASSIC = 0x2c06,
    BMG_ITEMWHEEL_HELP_NUNCHUCK = 0x2c07,
    BMG_ITEMWHEEL_HELP_WHEEL = 0x2c08,

    //the cup organizer (SlotExpansion/UI/CupOrganizer), and what the CT Layout popup has for it
    BMG_ORGANIZER_TITLE = 0x2d00,
    BMG_ORGANIZER_COUNT = 0x2d01, //the tracks (intToPass[0]) and the cups ([1]) in use
    BMG_ORGANIZER_EMPTY = 0x2d02, //a place without a track
    BMG_ORGANIZER_EDIT = 0x2d03, //the popup's button that opens it, and its bottom text
    BMG_ORGANIZER_EDIT_BOTTOM = 0x2d04,
    BMG_ORGANIZER_NONE_BOTTOM = 0x2d05, //Custom's bottom text while the player has no cups, in the menus that have the organizer
    BMG_ORGANIZER_NONE_ONLINE_BOTTOM = 0x2d06, //and in the others
    BMG_ORGANIZER_COPY_TITLE = 0x2d07, //the popup in the organizer: the pack's layouts to start from, with one bottom text
    BMG_ORGANIZER_COPY_BOTTOM = 0x2d08,
    BMG_ORGANIZER_CLOSEGAPS = 0x2d09, //and its 2 other buttons
    BMG_ORGANIZER_CLOSEGAPS_BOTTOM = 0x2d0a,
    BMG_ORGANIZER_CLEAR = 0x2d0b,
    BMG_ORGANIZER_CLEAR_BOTTOM = 0x2d0c,
    //the buttons' help, 4 lines, with the cursor on the cup or in the list: A, X (a GameCube controller) or - (the others), left and right,
    //then START (a GameCube controller) or + (the others) on the cup, L and R or + (a Wii Remote) in the list
    BMG_ORGANIZER_HELP_CUP = 0x2d10,
    BMG_ORGANIZER_HELP_LIST = 0x2d18,
    //the track finder (SlotExpansion/UI/TrackFinder)
    BMG_FINDER_TITLE = 0x2d20,
    BMG_FINDER_BOTTOM = 0x2d21, //what goes to another letter: L and R
    BMG_FINDER_BOTTOM_WIIMOTE = 0x2d22, //+
    BMG_FINDER_OPEN = 0x2d23, //the CT Layout popup's button, and its bottom text
    BMG_FINDER_OPEN_BOTTOM = 0x2d24,
    BMG_FINDER_HINT = 0x2d25, //the cup select's line
    BMG_ORGANIZER_UP = 0x2d1e, //the list's arrows, on buttons like its tracks': a triangle up and down
    BMG_ORGANIZER_DOWN = 0x2d1f,

    //the window about a newer beta, over the main menu or the license page (Update/UpdatePage). Its texts get the newer beta's name, this one's, what changed and the
    //download's size
    BMG_UPDATE_NEWS = 0x2e00,
    BMG_UPDATE_PROGRESS = 0x2e01, //its own: the percent, how much is there, how much it is
    BMG_UPDATE_DONE = 0x2e02,
    BMG_UPDATE_NOANSWER = 0x2e03,
    BMG_UPDATE_NOSPACE = 0x2e04,
    BMG_UPDATE_NOSTART = 0x2e05,
    BMG_UPDATE_CHECKING = 0x2e06,
    BMG_UPDATE_NEWEST = 0x2e07,
    BMG_UPDATE_NOCHECK = 0x2e08,
    BMG_UPDATE_RESTARTIN = 0x2e09, //after a download: the game restarts by itself, in intToPass[0] seconds
    BMG_UPDATE_RESTARTING = 0x2e0b,
    BMG_UPDATE_RESTARTING_CONSOLE = 0x2e0c, //with what to do if the screen stays black
    BMG_UPDATE_DOWNLOAD = 0x2e10, //its buttons
    BMG_UPDATE_NOTNOW = 0x2e11,
    BMG_UPDATE_CANCEL = 0x2e12,
    BMG_UPDATE_OK = 0x2e13,
    BMG_UPDATE_TRYAGAIN = 0x2e14,
    BMG_UPDATE_CLOSE = 0x2e15,
    BMG_UPDATE_RESTARTNOW = 0x2e16,
    BMG_UPDATE_BUTTON = 0x2e18, //the license page's round button (Update/LicensePage), with this beta's name
    BMG_UPDATE_NEWS_PAGE = 0x2e19, //the news of a player who missed several betas: as BMG_UPDATE_NEWS, with the beta of the page (strings[4]), its number and how many (intToPass)
    //0x2e1a and 0x2e1b were My Stuff's restart window (until 2026-12-30, IO/StartFiles.cpp)
    //Beta 112: the QR code of a beta's link (strings[5]) where it can't be downloaded in the game
    BMG_UPDATE_QR_BUTTON = 0x2e21,
    BMG_UPDATE_QR = 0x2e22, //above and under the code
    BMG_UPDATE_BACK = 0x2e23,
    BMG_UPDATE_CHANGELOG = 0x2e24, //Beta 122: the window's button for the list of every beta's changes (Update/Changelog), the license page's round one, the list's title
    BMG_UPDATE_CHANGELOG_SMALL = 0x2e25, //the round button's on a 4:3 screen
    BMG_UPDATE_NOROOM = 0x2e26, //Beta 128: the SD card is too full for the download: what it takes (strings[0]) and what the card has (strings[1])
    BMG_UPDATE_INSTALLIN = 0x2e27, //as BMG_UPDATE_RESTARTIN, when the launcher installs the beta after the restart (Update/UpdateInstall.hpp)
    BMG_UPDATE_INSTALL_DAMAGED = 0x2e28, //what the launcher said about an install that didn't happen (strings[0]: that beta) or was undone (strings[1]: this one)
    BMG_UPDATE_INSTALL_CARD = 0x2e29,
    BMG_UPDATE_INSTALL_NOSTART = 0x2e2a,
    BMG_UPDATE_TRACKS_NEEDED = 0x2e2b, //Beta 159: new tracks are out (strings[0]: the track update), and the player wants to go online
    BMG_UPDATE_TRACKS_CHECKING = 0x2e2c,
    BMG_UPDATE_TRACKS_ELSEWHERE = 0x2e2e, //as BMG_UPDATE_TRACKS_NEEDED, where the game can't download them itself
    BMG_UPDATE_BUTTON_TRACKS = 0x2e2d, //the license page's round button once more, with this beta's name and the track update's
    BMG_LAUNCHER_OPEN = 0x2e2f, //Beta 167: "Open", on the main menu's Luminous Launcher button (UI/LauncherButton)

    //start ww
    BMG_OPTWW_START_MESSAGE = 0x6920,
    BMG_OTTWW_START_MESSAGE = 0x6921,

    //Extended teams (in the pack's asset BMG, message/Config.bmg in RaceAssets.szs)
    BMG_EXTENDEDTEAMS_EXPLANATION = 0x83337,
    BMG_EXTENDEDTEAMS_NONHOST_TITLE = 0x83338,
    BMG_EXTENDEDTEAMS_IRREGULAR_WARNING = 0x8333A,
    BMG_EXTENDEDTEAMS_TEAM_NAME = 0x83340,
    BMG_EXTENDEDTEAMS_WINNER = 0x83350,
    BMG_EXTENDEDTEAMS_PLAY = 0x83352,
    BMG_EXTENDEDTEAMS_START = 0x83353,
    BMG_EXTENDEDTEAMS_VOTE_HOST = 0x83354, //the vote after someone came in during the race (VoteTeams.hpp): the host's bottom bar with the cursor on OK or such
    BMG_EXTENDEDTEAMS_VOTE_GUEST = 0x83355, //and everybody else's
    BMG_EXTENDEDTEAMS_COLOR_LIST = 0x83356, //the bottom bar: "Pick a team color", while the list of them is open (TeamColorList)
    BMG_EXTENDEDTEAMS_COLOR_HINT = 0x83357, //with the cursor on a player's arrow: "Press A to bring up the color selector"
    BMG_EXTENDEDTEAMS_VOTE_COLOR_HINT = 0x83358, //the same at the vote: "New player! Press A..."
    BMG_EXTENDEDTEAMS_COLOR_NAME = 0x83360, //+ team: "Red", "Black"... on its keys

    BMG_CUPS = 0x10000,
    BMG_TRACKS = 0x20000,
    BMG_AUTHORS = 0x30000,

    //ADD 0x50000 to all of these for YOUR settings, 0x52f01 = the button text etc...
    BMG_SETTINGS_SAVE = 0x2f00, //the corner's Save: an arrow, the controller's B button and "Save", as the game's Back (0x7d1)
    BMG_SETTINGS_PAGE = 0x2f01, //+ page: a page's tab
    BMG_SETTINGS_BOTTOM = 0x2f10, //Save's description; + 1 + page: a tab's (and the first page's for the buttons that open the settings)
    BMG_SETTINGS_TITLE = 0x2f20,
    BMG_NUMBERPAD_BOTTOM = 0x2f30, //takes the highest value; 0x2f33 is its box's hidden dashes (UIAssets' NumberPad brctrs)
    BMG_NUMBERPAD_OK = 0x2f31, //the pad's keys, and the keyboard's
    BMG_NUMBERPAD_DELETE = 0x2f32,
    //the host settings check before a friend room start (SettingsPanel::BeginStartCheck): its title, its Start button, that button's bottom
    //text and its Back button's
    BMG_START_CHECK_TITLE = 0x2f40,
    BMG_START_CHECK_BUTTON = 0x2f41,
    BMG_START_CHECK_BOTTOM = 0x2f42,
    BMG_START_CHECK_BACK_BOTTOM = 0x2f43,
    BMG_SETTINGS_TAB_HINT = 0x2f50, //next to the tabs, the buttons that switch them: "L / R"
    BMG_SETTINGS_TAB_HINT_WIIMOTE = 0x2f51, //"- / +"
    BMG_LIVEGAP_PLUS = 0x2f60, //the live gap (UI/CtrlRaceBase/LiveGap.cpp), seconds and thousandths: "+0.123", behind the ghost
    BMG_LIVEGAP_MINUS = 0x2f61, //"-0.123", ahead of it
    BMG_LIVEGAP_AHEAD = 0x2f62, //an arrow up: to the racer ahead
    BMG_LIVEGAP_BEHIND = 0x2f63, //an arrow down
    BMG_REPLAY_SPEED = 0x2f64, //0.25x, then 0.5x, 1x and 2x (Ghost/ReplaySpeed.cpp)
    BMG_REPLAY_HINT = 0x2f6c, //a replay's pause menu: the speed's buttons, with a GameCube controller, a Classic one, a Nunchuk and a Wii Wheel
    BMG_RADIO_SETTINGS = 0x3000,
    BMG_SCROLLER_SETTINGS = 0x3700,
    BMG_USERSETTINGSOFFSET = 0x60000, //user settings therefore start at 0x53000 for radi osettings, 0x53700 for scrollers

};

extern const char controlFolder[]; //"control": in UI.cpp, not once in every file
extern const char buttonFolder[];
extern const char raceFolder[];
static const float itemFrameLeft = 24.8f; //where the frame of this pack's item pictures begins, left of their middle, before the item box's scale: what is under the box lines up with it
extern const char bgFolder[];

}//namespace UI
}//namespace Pulsar

#endif