#ifndef _SETTINGS_PARAMS_
#define _SETTINGS_PARAMS_
#include <kamek.hpp>
#include <PulsarSystem.hpp>
#include <Config.hpp>

namespace Pulsar {
namespace UI { class SettingsPanel; }
namespace Settings {

class Params {
public:
    static const int pulsarPageCount = 7;
    static const int userPageCount = 1; //Extended Teams' old page (UserType), after the Pulsar pages: the file keeps it, the panel doesn't show it
    static const int pageCount = pulsarPageCount + userPageCount;
    //the pages the panel's arrows go through, in that order, by page index (Pulsar pages, then user pages): the HUD colors come last. A page
    //keeps its index, which is where the file saves it and what its BMG ids follow; the page numbers in its texts follow this order. The
    //panel opens on the first one. Not shown: the menu and Online TT pages (their settings moved, see MenuSettings and OTTSettings), Extended
    //Teams' old page, and since 2026-12-14 the host page, which only the room's Close opens (the start check, SettingsPanel::BeginStartCheck).
    //The KO page, whose settings moved too, is the HUD & Sound page since 2026-12-27 (HUDSoundSettings)
    static const int shownPageCount = 4;
    static const u8 pageOrder[shownPageCount];

    //radios + scrollers per page at full size; the panel spreads a page's rows evenly, and makes more rows smaller (SettingsPanel::PlaceRows)
    static const int maxRowCount = 8;
    //per page. UIAssets' RadioBase.brctr has Row0-7: the 9th (2026-12-20, the host page's Smooth Netcode) is made from Row7 as well, as the panel gives
    //every row its place. Its texts and its byte in the file have places of their own (SettingsPanel::GetRadioOptionBmg, Mgr::GetSettingByte)
    static const int maxRadioCount = 9;
    static const int maxScrollerCount = 8; //per page, UIAssets' UpDownBase.brctr has UpDown0-7
    static const int maxButtonsPerRow = 5; //option buttons per radio row, UIAssets' RadioOption.brctr has Row%dOption0-4 for them
    //a scroller option's text is the BMG ((scroller + 1) << 4) + option, so 16 fit; a 17th takes the next scroller's first one, so a
    //scroller with 17 options is the last or comes before a number scroller, which has no option texts
    static const int maxNamedScrollerOptions = 16;

    //Pulsar and User
    static u8 radioCount[pageCount];
    static u8 scrollerCount[pageCount];
    static u8 buttonsPerPagePerRow[pageCount][maxRadioCount];
    static u16 optionsPerPagePerScroller[pageCount][maxScrollerCount]; //at most 256, as the values are saved in a u8
    static u8 numberScrollers[pageCount]; //bit i set: scroller i's options are the numbers 0 to its option count - 1

    //a number scroller shows its value as a number, has one description for every value, and clicking it opens a number pad
    static bool IsNumberScroller(u32 page, u32 scroller) { return (numberScrollers[page] >> scroller) & 1; }

    //HUD Color (Top) and (Bottom) are each a preset or Custom, the picker's last option, which takes the color's Red, Green and Blue
    static const int hudColorPresetCount = 16;
    static const u8 hudColorPresets[hudColorPresetCount][3];
    static s32 GetCustomColorPicker(u32 page, u32 scroller); //the picker of a Red, Green or Blue scroller, -1 for any other scroller

    //a radio row's buttons show its options in the order of their values, unless SettingsParam.cpp gives the row another order;
    //the value of the option is what gets saved, so reordering a row's buttons doesn't change what players had chosen
    static u8 GetRadioOption(u32 page, u32 row, u32 button); //value of the option a button shows
    static u8 GetRadioButton(u32 page, u32 row, u32 option); //button showing the option with that value
    //a saved value if one of the row's buttons shows it, else the first button's option (a value from options the row no longer has)
    static u8 GetValidRadioValue(u32 page, u32 row, u8 value);
    //the same for a scroller: a saved value it has no option for is its first option, as the settings page reads it (SettingsPanel::OnInit)
    static u8 GetValidScrollerValue(u32 page, u32 scroller, u8 value) { return value < optionsPerPagePerScroller[page][scroller] ? value : 0; }

    //a radio row the panel doesn't show: the menu page's (its settings moved; the CT order is changed by the cup select's popup, CTOrderPopup),
    //the Online TT and KO pages' (moved to the host page, or never shown), the race page's Speedometer, a scroller now, and Pack Music, always
    //on since Beta 99, and menu 2's BRSAR Patching, automatic since Beta 98. It keeps its place in the file, and the panel leaves its value as it is
    static bool IsRadioHidden(u32 page, u32 row);

    //Pages whose rows show in another order than the usual one (radios from the top by index, scrollers from the bottom, scroller 0
    //last), so a setting saved after others can show above them, and scrollers can be among the radios: how many rows the page lists
    //(0: the usual order), and the one at a place from the top, by setting (radio, or maxRadioCount + scroller). The cursor moves by
    //where rows are on screen, so it follows
    static u32 GetRowOrderCount(u32 page);
    static u8 GetRowAt(u32 page, u32 place);

    //Groups of rows that only show while a setting above them (a radio or a scroller) is on some of its options: going to one, the other
    //rows slide and shrink to make room, then the group's rows fade in one after another, like the HUD color page's Red, Green and Blue
    //(SettingsPanel::AnimateRowGroups). On the host page, by the Game Mode scroller (2026-12-14): Player and Position Sounds for Online TT
    //(group 0), Force 1v1 Final, Races between KOs and KO per Race for KO (group 1), Host Always Wins for every mode but Mogi and the
    //worldwide starts (group 2), Mii Heads for Normal, Online TT and KO (group 3), Battle's Balloon or Coin (group 4), Extended Teams,
    //Combo Change After Vote and Races Per GP for every mode but Worldwide (group 5), and Worldwide's Normal or Online TT (group 6). Smooth
    //Netcode is in no group, as every mode has it. The panel mixes the layouts of the groups that are sliding (SettingsPanel::PlaceSheetRows)
    static const int rowGroupCount = 7; //per page at most
    //the setting that opens a page's group (radio, or maxRadioCount + scroller), -1 if the page has no such group
    static s32 GetGroupSetting(u32 page, u32 group);
    static bool IsGroupOpenOption(u32 page, u32 group, u8 option); //the group shows while its setting is on this option
    static u32 GetGroupSize(u32 page, u32 group); //how many rows the group has
    //the group a row is in, -1 for none, and its place in the group (0: the first to fade in, right under its setting)
    static s32 GetRowGroup(u32 page, bool isScroller, u32 idx, u32& place);
};

//Contains all the settings. 
enum Type {
    SETTINGSTYPE_MENU,
    SETTINGSTYPE_RACE,
    SETTINGSTYPE_HOST,
    SETTINGSTYPE_OTT,
    SETTINGSTYPE_KO,
    SETTINGSTYPE_HUDSOUND = SETTINGSTYPE_KO, //the same place in the file, after its settings had moved to the host page (KOSettings)
    SETTINGSTYPE_MENU2,
    SETTINGSTYPE_HUDCOLOR,
};

//If you want to add settings to your packs, they go in this enum, and GetUserSettingValue should be used to obtain the value of a given setting
enum UserType {
    SETTINGSTYPE_EXTENDEDTEAMS, //Extended Teams' old page, see OldExtendedTeamsSettings
};

}//namespace Settings

//Extended Teams: the host's friend room splits players into up to 6 teams (UI/ExtendedTeamSelect) instead of red and blue. Turning it on
//is the host's choice, on the host page (SETTINGHOST_RADIO_EXTENDEDTEAMS), which the room follows. Name Line and Offline Team Size are each
//player's own, on menu 2 (SETTINGMENU2_RADIO_EXTENDEDTEAMSLINE, SETTINGMENU2_SCROLL_EXTENDEDTEAMSPLAYERS).
//They first had a page of their own, the user page SETTINGSTYPE_EXTENDEDTEAMS, which the file keeps: Mgr::MoveExtendedTeamsSettings
//gives the values players had picked there to the new places, once per file
enum OldExtendedTeamsSettings {
    OLDEXTENDEDTEAMS_RADIO_ENABLED = 0,
    OLDEXTENDEDTEAMS_RADIO_LINE = 1,
    OLDEXTENDEDTEAMS_RADIO_MOVED = 5, //not a setting, see OldExtendedTeamsMoved
    OLDEXTENDEDTEAMS_SCROLL_PLAYERS = 0 + Settings::Params::maxRadioCount
};

//the old page's OLDEXTENDEDTEAMS_RADIO_MOVED byte, which the panel never saved anything in, so it is 0 until the values have moved.
//Builds of 2026-12-10 moved them to other places first; the byte says which, so their values move on from there
enum OldExtendedTeamsMoved {
    OLDEXTENDEDTEAMS_NOT_MOVED,
    OLDEXTENDEDTEAMS_MOVED_SIZE_RADIO, //Offline Team Size as menu 2's radio 4, Name Line as the host page's radio 5
    OLDEXTENDEDTEAMS_MOVED_LINE_HOST, //Offline Team Size as menu 2's scroller, Name Line still the host page's radio 5
    OLDEXTENDEDTEAMS_MOVED //Name Line is menu 2's radio 4
};

//settings moved to another page, which take the value players had picked in the old place once per file (Mgr::MoveSettings): a bit
//each, set once it's done, in a byte of the file that belongs to no page
enum SettingsMove {
    SETTINGSMOVE_INPUTDISPLAY = 1 << 0, //from the menu page (SETTINGMENU_RADIO_OLDINPUT) to the race page (SETTINGRACE_RADIO_INPUT)
    SETTINGSMOVE_MISCPAGE = 1 << 1, //the rest of the menu page: Fast Menus and Disable Music to the race page, BRSAR Patching and Boot To Retro WFC to menu 2
    SETTINGSMOVE_OTTPAGE = 1 << 2, //the Online TT page's 3 shown settings to the host page (SETTINGHOST_RADIO_OTT*)
    SETTINGSMOVE_KOPAGE = 1 << 3, //the KO page's settings to the host page (Host KO, Force 1v1 Final, SETTINGHOST_SCROLL_KOPERRACE/RACESPERKO)
    SETTINGSMOVE_GAMEMODE = 1 << 4, //Host Online TT and Host KO fused into Game Mode, a radio then (SETTINGHOST_RADIO_OLDGAMEMODE)
    SETTINGSMOVE_GAMEMODESCROLLER = 1 << 5, //Game Mode from that radio to a scroller (SETTINGHOST_SCROLL_GAMEMODE)
    SETTINGSMOVE_SPEEDOMETER = 1 << 6, //Speedometer from its radio (SETTINGRACE_RADIO_OLDSOM) to a scroller (SETTINGRACE_SCROLL_SPEEDOMETER)
    //not a move: My Stuff's byte (SETTINGMENU2_SCROLL_MYSTUFF) cleared once, as a byte no page used can hold another page's value (seen in a test's
    //save). The byte's last bit: another move needs another byte
    SETTINGSMOVE_MYSTUFF = 1 << 7
};

//The same once-per-file changes in a second byte (SettingsMove's bits are all used): Mgr::MoveSettings
enum SettingsMove2 {
    SETTINGSMOVE2_PACKMUSIC = 1 << 0, //Pack Music (SETTINGRACE_RADIO_OLDBRSTM) turned on once in Beta 98, when it became on by default; no setting since Beta 99
    SETTINGSMOVE2_TROPHYFILES = 1 << 1, //the trophies written once into the ghost folders' Trophy.pul (Beta 100): Mgr::MoveTrophiesToFiles
    SETTINGSMOVE2_NINTHRADIOS = 1 << 2, //the bytes of the pages' 9th radios cleared once (Beta 131), as SETTINGSMOVE_MYSTUFF did with My Stuff's
    SETTINGSMOVE2_PAL60TRIED = 1 << 4, //no settings that moved, but notes about 60 Hz (IO/PAL60.cpp): the game started with it, and
    SETTINGSMOVE2_PAL60WORKS = 1 << 5, //a race was played then: the TV shows it
    SETTINGSMOVE2_HUDSOUND = 1 << 3 //the KO page's bytes given the HUD & Sound page's first values (2026-12-27), with Disable Music in its volume
};

enum ExtendedTeams {
    EXTENDEDTEAMS_DISABLED,
    EXTENDEDTEAMS_ENABLED
};

enum ExtendedTeamsLine {
    EXTENDEDTEAMS_LINE_TEAM,
    EXTENDEDTEAMS_LINE_REGION
};

//players per team when extended teams run offline
enum ExtendedTeamsPlayers {
    EXTENDEDTEAMS_PLAYERS_2,
    EXTENDEDTEAMS_PLAYERS_3,
    EXTENDEDTEAMS_PLAYERS_4,
    EXTENDEDTEAMS_PLAYERS_6
};

//SETTINGS ENUM, for the page, DO NOT FORGET THE + Settings::Params::maxRadioCount for scrollers (see menu settings for example)
//Use these 3 for "u32 setting" in GetSettingValue, the return will be the value of the other enums
//The menu page ("Misc Settings") is no longer shown (Params::pageOrder): its settings moved to the race page, shown as Menu & Race Settings,
//and menu 2, which took their values once (Mgr::MoveSettings). The file keeps the page: the old places keep the values they had, and the CT
//order is still saved here
enum MenuSettings {
    SETTINGMENU_RADIO_OLDFASTMENUS = 0, //now SETTINGRACE_RADIO_FASTMENUS
    SETTINGMENU_RADIO_LAYOUT = 1, //the CT order, which the cup select's popup changes (CTOrderPopup)
    SETTINGMENU_RADIO_OLDDISABLEMUSIC = 2, //now SETTINGRACE_RADIO_DISABLEMUSIC
    //SETTINGMENU_RADIO_MUSIC = 2,
    SETTINGMENU_RADIO_OLDINPUT = 3, //now SETTINGRACE_RADIO_INPUT
    SETTINGMENU_RADIO_OLDBRSAR = 4, //then SETTINGMENU2_RADIO_OLDBRSAR
    SETTINGMENU_SCROLL_OLDBOOT = 0 + Settings::Params::maxRadioCount //now SETTINGMENU2_SCROLL_BOOT
};

enum Menu2Settings {
    SETTINGMENU2_RADIO_FLICKER = 0,
    SETTINGMENU2_RADIO_BLUR = 1,
    SETTINGMENU2_RADIO_FPS = 2,
    SETTINGMENU2_RADIO_FOV = 3,
    //Name Line: ExtendedTeamsLine. A build of 2026-12-10 had Offline Team Size in this byte (Mgr::MoveExtendedTeamsSettings)
    SETTINGMENU2_RADIO_EXTENDEDTEAMSLINE = 4,
    //BRSAR Patching (MenuSettingBrsar), from the menu page (Mgr::MoveSettings): no setting since Beta 98, at the user's request. The patch is on
    //unless the sound archive is the player's own from My Stuff (Sound/BRSARPatches.cpp). Nothing reads the byte
    SETTINGMENU2_RADIO_OLDBRSAR = 5,
    //6: Save States in Beta 77 only (2026-12-15, taken out the same day): a save may still hold its 1 there, nothing reads it
    //7: the time trial pause menu's Item Wheel (Betas 79-82), then its Save States & Wheel switch (Betas 83-84): a save may still hold
    //its 1 there, nothing reads it (the switch is off at each game start since Beta 85, Extensions/SP)

    //Offline Team Size: ExtendedTeamsPlayers. It has the byte of HUD Color (Bottom)'s old picker, SETTINGMENU2_SCROLL_COLOR
    SETTINGMENU2_SCROLL_EXTENDEDTEAMSPLAYERS = 0 + Settings::Params::maxRadioCount,
    //Boot To Retro WFC: MenuSettingBoot, from the menu page (Mgr::MoveSettings). It has the byte of HUD Color (Top)'s old picker,
    //SETTINGMENU2_SCROLL_COLOR2; the panel shows it above Offline Team Size
    SETTINGMENU2_SCROLL_BOOT = 1 + Settings::Params::maxRadioCount,
    //My Stuff: MenuSetting2MyStuff, the Riivolution XML's option until Beta 97 (IO/MyStuff.cpp). Its byte had no setting before, and is
    //cleared once (SETTINGSMOVE_MYSTUFF); the panel shows it above Boot To Retro WFC
    SETTINGMENU2_SCROLL_MYSTUFF = 2 + Settings::Params::maxRadioCount,

    //no longer on the page: the HUD color presets players had picked here (HUD Color (Bottom), then (Top)) before the HUD color page,
    //which takes their colors once, when the file gets that page (Mgr::InitNewPages). Mgr::Init does that before Offline Team Size and
    //Boot To Retro WFC take their bytes (Mgr::MoveExtendedTeamsSettings, Mgr::MoveSettings)
    SETTINGMENU2_SCROLL_COLOR = 0 + Settings::Params::maxRadioCount,
    SETTINGMENU2_SCROLL_COLOR2 = 1 + Settings::Params::maxRadioCount
};

//HUD Colors (Enabled or Disabled, 2026-12-17) above HUD Color (Top) and (Bottom): each a preset (HUDColorPreset) or Custom, which takes
//the color's Red, Green and Blue (0 to 255). The panel lists the switch first, then the scrollers from 7 down to 0
//(SettingsPanel::PlaceHUDRows), so each color's picker is above its Red, Green and Blue, which only show while the picker is on Custom;
//while HUD Colors is Disabled only the switch shows
enum HUDColorSettings {
    SETTINGHUDCOLOR_RADIO_SWITCH = 0, //HUDColorSwitch. Its byte was 0 in every file until then: InitNewPages cleared the page, nothing wrote it
    SETTINGHUDCOLOR_SCROLL_BOTTOM_BLUE = 0 + Settings::Params::maxRadioCount,
    SETTINGHUDCOLOR_SCROLL_BOTTOM_GREEN = 1 + Settings::Params::maxRadioCount,
    SETTINGHUDCOLOR_SCROLL_BOTTOM_RED = 2 + Settings::Params::maxRadioCount,
    SETTINGHUDCOLOR_SCROLL_BOTTOM = 3 + Settings::Params::maxRadioCount,
    SETTINGHUDCOLOR_SCROLL_TOP_BLUE = 4 + Settings::Params::maxRadioCount,
    SETTINGHUDCOLOR_SCROLL_TOP_GREEN = 5 + Settings::Params::maxRadioCount,
    SETTINGHUDCOLOR_SCROLL_TOP_RED = 6 + Settings::Params::maxRadioCount,
    SETTINGHUDCOLOR_SCROLL_TOP = 7 + Settings::Params::maxRadioCount
};

//HUD Colors: Enabled is 0, so files from before keep their colors; Disabled leaves every color the HUD colors change as the game has it
//(UI/UIColor.cpp). The row shows Disabled first, as the pack's other rows do
enum HUDColorSwitch {
    HUDCOLORS_ENABLED,
    HUDCOLORS_DISABLED
};

//the options of the HUD color pickers: Settings::Params::hudColorPresets in this order, then Custom
enum HUDColorPreset {
    HUDCOLOR_WHITE,
    HUDCOLOR_BLACK,
    HUDCOLOR_RED,
    HUDCOLOR_ORANGE,
    HUDCOLOR_YELLOW,
    HUDCOLOR_GREEN,
    HUDCOLOR_BLUE,
    HUDCOLOR_PURPLE,
    HUDCOLOR_PINK,
    HUDCOLOR_MAGENTA,
    HUDCOLOR_CYAN,
    HUDCOLOR_LAVENDER,
    HUDCOLOR_GOLD,
    HUDCOLOR_DIAMOND,
    HUDCOLOR_EMERALD,
    HUDCOLOR_OPTPACK,
    HUDCOLOR_CUSTOM
};

//The race page, shown as Menu & Race Settings, its rows in the order Params::GetRowAt gives
enum RaceSettings {
    SETTINGRACE_RADIO_MII = 0,
    SETTINGRACE_RADIO_SPEEDUP = 1,
    //Pack Music (RaceSettingBRSTM): no setting since Beta 99, at the user's request: the pack's music always plays (SlotExpansion/BRSTMExpansion.cpp).
    //Its byte is still turned on once (SETTINGSMOVE2_PACKMUSIC, Beta 98), for an older build
    SETTINGRACE_RADIO_OLDBRSTM = 2,
    //Battle Glitch (RaceSettingBATTLE): names visible from very far (MiscRace.cpp). Hidden from 2026-12-10 to Beta 97, when the Misc page's
    //settings came here; back at the user's request, with the value players had picked before
    SETTINGRACE_RADIO_BATTLE = 3,
    SETTINGRACE_RADIO_OLDSOM = 4, //Speedometer until 2026-12-16, now SETTINGRACE_SCROLL_SPEEDOMETER
    SETTINGRACE_RADIO_INPUT = 5, //Input Display: MenuSettingInput, from the menu page (Mgr::MoveSettings)
    SETTINGRACE_RADIO_FASTMENUS = 6, //MenuSettingFastMenus, from the menu page
    //Disable Music (MenuSettingDisableMusic, from the menu page) until 2026-12-27: Music Volume does it now (SETTINGHUDSOUND_SCROLL_MUSIC), which took
    //its value once (SETTINGSMOVE2_HUDSOUND). The byte keeps it, for an older build
    SETTINGRACE_RADIO_OLDDISABLEMUSIC = 7,

    SETTINGRACE_SCROLL_SOM = 0 + Settings::Params::maxRadioCount, //Speedometer Decimals
    SETTINGRACE_SCROLL_SPEEDOMETER = 1 + Settings::Params::maxRadioCount //RaceSettingSOM: a radio with 6 buttons before the user asked for a scroller
};

//The host page: 9 radios and 4 scrollers, which the panel makes smaller to fit when more than 8 show (SettingsPanel.cpp's
//GetRowSlots), shown in the order Params::GetRowAt gives: the Game Mode scroller first, with the rows its options open
//(Params::GetRowGroup) under it
enum HostSettings {
    SETTINGHOST_RADIO_HOSTWINS = 0,
    //Host KO's place, from the KO page, until it was fused into Game Mode (Mgr::MoveSettings), which freed the byte (0 since then).
    //Before that it was the CC setting's (HostSettingHostCC), gone too: friend rooms are always 150cc
    SETTINGHOST_RADIO_OLDKO = 1,
    //Battle Type (2026-12-14, HostSettingBattle) in that byte: Balloon Battle or Coin Runners, under Game Mode's Battle. The room's Close
    //goes straight to the host settings, without the mode list whose buttons picked VS, Team VS (gone), Balloon Battle or Coin Runners
    SETTINGHOST_RADIO_BATTLE = 1,
    SETTINGHOST_ALLOW_MIIHEADS = 2,
    //Force 1v1 Final: KOSettingFINAL, from the KO page. The byte was Tracks' (HostSettingRegs), gone at the user's request: it did nothing
    SETTINGHOST_RADIO_KOFINAL = 3,
    SETTINGHOST_RADIO_EXTENDEDTEAMS = 4, //ExtendedTeams, also offline Team VS
    //Name Line's place in builds of 2026-12-10: Mgr::MoveExtendedTeamsSettings moves it to menu 2 and clears the byte, before Host
    //Online TT takes it (Mgr::Init runs it first)
    SETTINGHOST_RADIO_OLDEXTENDEDTEAMSLINE = 5,
    //Host Online TT's byte (from the Online TT page, Disabled or Enabled), which Mgr::MoveSettings turned into a Game Mode once with Host
    //KO's value, then moved to the Game Mode scroller (SETTINGHOST_SCROLL_GAMEMODE) and cleared (0 since then)
    SETTINGHOST_RADIO_OLDGAMEMODE = 5,
    //Worldwide Type (2026-12-14, HostSettingWorldwide) in that byte: under Game Mode's Worldwide, a Retro WFC worldwide with the usual
    //rules or Online TT's (the mode list's two worldwide starts, fused at the user's request)
    SETTINGHOST_RADIO_WORLDWIDE = 5,
    SETTINGHOST_RADIO_OTTCHANGECOMBO = 6, //Combo Change After Vote: OTTSettingCombo, from the Online TT page
    SETTINGHOST_RADIO_OTTSOUNDS = 7, //Player and Position Sounds, from the Online TT page: 0 mutes them in Online TT races
    SETTINGHOST_RADIO_NETCODE = 8, //Smooth Netcode's byte (Betas 131-141): the host page has 8 radios again, nothing reads it
    SETTINGHOST_SCROLL_GP_RACES = 0 + Settings::Params::maxRadioCount,
    //the KO page's scrollers, from the KO page (Mgr::MoveSettings): the panel shows them above Races Per GP
    SETTINGHOST_SCROLL_KOPERRACE = 1 + Settings::Params::maxRadioCount, //KO per Race: KOSettingKOPerRace
    SETTINGHOST_SCROLL_RACESPERKO = 2 + Settings::Params::maxRadioCount, //Races between KOs: KOSettingRacesPerKO
    //Game Mode: HostGameMode (Normal, Online TT, KO, Mogi, Battle, Worldwide, OTT Worldwide), a radio before the user asked for a scroller.
    //Read it with Mgr::GetHostGameMode
    SETTINGHOST_SCROLL_GAMEMODE = 3 + Settings::Params::maxRadioCount
};

//Battle Type (SETTINGHOST_RADIO_BATTLE), under Game Mode's Battle: Balloon Battle or Coin Runners (ExpFroom::SendHeldStart). Its two
//buttons show 1 and 2 (Params::GetRadioOption); 0, a new file's or Beta 53's Disabled, counts as Balloon
enum HostSettingBattle {
    HOSTBATTLE_UNSET = 0,
    HOSTBATTLE_BALLOON = 1,
    HOSTBATTLE_COIN = 2
};

//Worldwide Type (SETTINGHOST_RADIO_WORLDWIDE), under Game Mode's Worldwide: which of the mode list's worldwide starts Start sends
enum HostSettingWorldwide {
    HOSTWORLDWIDE_NORMAL = 0, //start message 4 (PULSAR_STARTOPTWW): "Let's play an Luminous Worldwide!"
    HOSTWORLDWIDE_OTT = 1 //start message 5 (PULSAR_STARTOTTWW)
};

//Smooth Netcode was a host setting from Beta 131 to Beta 142 (2026-12-20, the user: "make that new netcode change you made a host toggle thats in all
//the modes"). Since 2026-12-21 it is no setting again, as before (the user: "make smooth netcode no longer a toggle just like it was before ... and
//also make sure it works in worldwides"): the netcode (Network/RacePacing.cpp and RemoteKarts.cpp) is always on, in every room and worldwide. Its
//values stay for the settings file's sake
enum HostSettingNetcode {
    HOSTNETCODE_SMOOTH = 0, //Enabled
    HOSTNETCODE_GAME = 1 //Disabled
};

//Game Mode (SETTINGHOST_SCROLL_GAMEMODE): what the host's rooms play, one of these (read it with Mgr::GetHostGameMode). A Mogi is a normal
//GP without Host Always Wins and Mii Heads (Mgr::IsHostAlwaysWins, Mgr::AreHostMiiHeadsAllowed), whose rows the page hides then.
//When Game Mode was a radio, 3 meant OTT + KO, an option the user removed: the move to the scroller made it Normal, not Mogi.
//2026-12-14: Battle (Balloon Battle or Coin Runners, Battle Type; no Mii Heads, and since 2026-12-18 no Host Always Wins) and Worldwide (the mode list's two
//worldwide starts, Worldwide Type), which takes the room to a Retro WFC worldwide (only offered there: a Direct Join room has it as
//Normal) and shows no other setting but Smooth Netcode. Beta 54 had OTT Worldwide as a 7th option: a file with it reads Normal
enum HostGameMode {
    HOSTGAMEMODE_NORMAL = 0,
    HOSTGAMEMODE_OTT = 1,
    HOSTGAMEMODE_KO = 2,
    HOSTGAMEMODE_MOGI = 3,
    HOSTGAMEMODE_BATTLE = 4,
    HOSTGAMEMODE_WORLDWIDE = 5,
    HOSTGAMEMODE_COUNT,
    //not an option: the host's live mode (PulROOM::liveGameMode, the friend room's mode bubble) for Worldwide on Online TT's
    HOSTLIVEMODE_OTTWORLDWIDE = HOSTGAMEMODE_COUNT,
    HOSTLIVEMODE_COUNT
};

enum OTTSettings {
    //The Online TT page is no longer shown (Params::pageOrder): its 3 shown settings moved to the host page, which took their values
    //once (Mgr::MoveSettings). The old places keep the values they had
    SETTINGOTT_OLDONLINE = 0, //now part of SETTINGHOST_SCROLL_GAMEMODE
    SETTINGOTT_OLDALLOWCHANGECOMBO = 1, //now SETTINGHOST_RADIO_OTTCHANGECOMBO
    SETTINGOTT_OLDMUTEPTANDPLAYERS = 2, //now SETTINGHOST_RADIO_OTTSOUNDS
    //never on the page (it had 3 rows), still read here: offline Online TT and UMTs keep whatever the file has
    SETTINGOTT_OFFLINE = 3,
    SETTINGOTT_ALLOWUMTS = 4,
};

//HUD & Sound (2026-12-27), its rows in the order Params::GetRowAt gives. In the file it has the place of the KO page, whose settings had moved: each file's
//gets these settings' first values once (Mgr::MoveSettings)
enum HUDSoundSettings {
    SETTINGHUDSOUND_RADIO_GAP = 0, //Live Gap: LiveGap (UI/CtrlRaceBase/LiveGap.cpp)
    SETTINGHUDSOUND_RADIO_DRIFTMETER = 1, //Drift Meter: OnOff (UI/CtrlRaceBase/DriftMeter.cpp)
    SETTINGHUDSOUND_RADIO_WIDEHUD = 2, //HUD Position: WideHUD (UI/CtrlRaceBase/WideHUD.cpp), only the native version's picture can be wider or taller than the game's own
    SETTINGHUDSOUND_RADIO_HOLDRESTART = 3, //Hold to Restart: OnOff (Race/HoldRestart.cpp)
    SETTINGHUDSOUND_RADIO_PAL60 = 4, //60 Hz: OnOff, for a PAL console set to 50 Hz (IO/PAL60.cpp)
    SETTINGHUDSOUND_SCROLL_MUSIC = 0 + Settings::Params::maxRadioCount, //Music Volume, 0 to 10 (Sound/Volume.cpp)
    SETTINGHUDSOUND_SCROLL_SOUND = 1 + Settings::Params::maxRadioCount, //Volume, of everything, 0 to 10
    SETTINGHUDSOUND_SCROLL_NAMES = 2 + Settings::Params::maxRadioCount //Name Tags, 0 to 12: how many other racers' names a race shows at once (UI/CtrlRaceBase/NameTags.cpp)
};

enum OnOff {
    SETTING_OFF,
    SETTING_ON
};

enum LiveGap {
    LIVEGAP_DISABLED,
    LIVEGAP_GHOSTS, //in time trials, to the first ghost
    LIVEGAP_ALWAYS //in races too, to the racers ahead and behind
};

enum WideHUD {
    WIDEHUD_EDGES, //the HUD at the screen's edges
    WIDEHUD_MIDDLE //as on a 16:9 screen, in the middle
};

static const u8 maxVolume = 10;
static const u8 maxNameTags = 12;
static const u8 gameNameTags = 3; //what the game shows

//The KO page is no longer shown: its settings moved to the host page, which took their values once (Mgr::MoveSettings). Its bytes are the HUD & Sound page's now
enum KOSettings {
    SETTINGKO_OLDENABLED = 0, //now part of SETTINGHOST_SCROLL_GAMEMODE
    SETTINGKO_OLDFINAL = 1, //now SETTINGHOST_RADIO_KOFINAL
    SETTINGKO_OLDKOPERRACE = 0 + Settings::Params::maxRadioCount, //now SETTINGHOST_SCROLL_KOPERRACE
    SETTINGKO_OLDRACESPERKO = 1 + Settings::Params::maxRadioCount //now SETTINGHOST_SCROLL_RACESPERKO
};

//MENU SETTINGS
enum MenuSettingFastMenus {
    MENUSETTING_FASTMENUS_DISABLED = 0x0,
    MENUSETTING_FASTMENUS_ENABLED = 0x1
};

enum MenuSettingLayout {
    MENUSETTING_LAYOUT_ALPHABETICAL = 0x0,
    MENUSETTING_LAYOUT_DEFAULT = 0x1,
    MENUSETTING_LAYOUT_RETROS = 0x2, //Retros Only: the tracks named with a console first (NES, SNES...), alphabetically (CupsConfig::FindRetros)
    MENUSETTING_LAYOUT_CTS = 0x3, //CTs Only: all the other tracks, alphabetically
    MENUSETTING_LAYOUT_CUSTOM = 0x4 //Custom: the player's own cups (SlotExpansion/CustomLayout), made in the cup organizer
};

enum MenuSettingMusic {
    MENUSETTING_MUSIC_DEFAULT = 0x0,
    MENUSETTING_MUSIC_DISABLE_ALL = 0x1,
    MENUSETTING_MUSIC_DISABLE_RACE = 0x2
};

enum MenuSettingDisableMusic {
    MENUSETTING_DISABLEMUSIC_DISABLED = 0x0,
    MENUSETTING_DISABLEMUSIC_ENABLED = 0x1
};

//Input Display's options (SETTINGRACE_RADIO_INPUT, on the race page since it moved from the menu page)
enum MenuSettingInput {
    MENUSETTING_INPUT_DISABLED = 0x0,
    MENUSETTING_INPUT_ENABLED = 0x1,
    MENUSETTING_INPUT_FORCED = 0x2
};

enum MenuSettingBrsar {
    MENUSETTING_BRSAR_DISABLED = 0x0,
    MENUSETTING_BRSAR_ENABLED = 0x1
};

enum MenuSettingBoot {
    MENUSETTING_BOOT_DISABLED,
    MENUSETTING_BOOT_L1,
    MENUSETTING_BOOT_L2,
    MENUSETTING_BOOT_L3,
    MENUSETTING_BOOT_L4
};

//MENU2 SETTINGS
enum MenuSetting2Flicker {
    MENUSETTING2_FLICKER_DISABLED = 0x0,
    MENUSETTING2_FLICKER_ENABLED = 0x1
};

enum MenuSetting2Blur {
    MENUSETTING2_BLUR_DISABLED = 0x0,
    MENUSETTING2_BLUR_ENABLED = 0x1
};

enum MenuSetting2FPS {
    MENUSETTING2_FPS_DISABLED = 0x0,
    MENUSETTING2_FPS_ENABLED = 0x1
};

enum MenuSetting2FOV {
    MENUSETTING2_FOV_DEFAULT,
    MENUSETTING2_FOV_169,
    MENUSETTING2_FOV_43
};

//My Stuff (SETTINGMENU2_SCROLL_MYSTUFF): which of the player's folders the game takes files from, as the XML's choices were (IO/MyStuff.hpp)
enum MenuSetting2MyStuff {
    MENUSETTING2_MYSTUFF_DISABLED,
    MENUSETTING2_MYSTUFF_PACK, //From Pack: LumReduxBETA/My Stuff
    MENUSETTING2_MYSTUFF_CTGP, //ctgpr/My Stuff
    MENUSETTING2_MYSTUFF_CTGPMUSIC, //CTGP Music Only: its music and sound bank
    MENUSETTING2_MYSTUFF_COUNT
};
/*
enum MenuSetting2COLOR {
    MENUSETTING_COLOR_WHITE,
    MENUSETTING_COLOR_BLACK,
    MENUSETTING_COLOR_RED,
    MENUSETTING_COLOR_ORANGE,
    MENUSETTING_COLOR_YELLOW,
    MENUSETTING_COLOR_GREEN,
    MENUSETTING_COLOR_BLUE,
    MENUSETTING_COLOR_PURPLE,
    MENUSETTING_COLOR_PINK,
    MENUSETTING_COLOR_MAGENTA,
    MENUSETTING_COLOR_CYAN,
    MENUSETTING_COLOR_TEAL,
    MENUSETTING_COLOR_GOLD,
    MENUSETTING_COLOR_BROWN,
    MENUSETTING_COLOR_DIAMOND,
	MENUSETTING_COLOR_EMERALD,
    MENUSETTING_COLOR_LAVENDAR,
    MENUSETTING_COLOR_OPTPACK
};*/

//RACE SETTINGS
enum RaceSettingMII {
    RACESETTING_MII_DISABLED = 0x0,
    RACESETTING_MII_ENABLED = 0x1
};

enum RaceSettingSPEEDUP {
    RACESETTING_SPEEDUP_DISABLED = 0x0,
    RACESETTING_SPEEDUP_ENABLED = 0x1
};

//Pack Music (SETTINGRACE_RADIO_OLDBRSTM): on by default in Beta 98 (SETTINGSMOVE2_PACKMUSIC), always since Beta 99
enum RaceSettingBRSTM {
    RACESETTING_BRSTM_DISABLED = 0x0,
    RACESETTING_BRSTM_ENABLED = 0x1
};

//Battle Glitch (SETTINGRACE_RADIO_BATTLE)
enum RaceSettingBATTLE {
    RACESETTING_BATTLE_GLITCH_DISABLED = 0x0,
    RACESETTING_BATTLE_GLITCH_ENABLED = 0x1
};

enum RaceSettingBLUES {
    RACESETTING_DRAGGABLE_BLUES_DISABLED = 0x0,
    RACESETTING_DRAGGABLE_BLUES_ENABLED = 0x1
};

//Speedometer's options, in the order the scroller shows them; the values are what the settings file saves. The old radio had other values for them
//(Mgr::MoveSettings). A new file has Classic Right, the radio's 0
enum RaceSettingSOM {
    RACESETTING_SOM_DISABLED = 0x0,
    RACESETTING_SOM_CLASSIC_LEFT = 0x1,
    RACESETTING_SOM_CLASSIC_RIGHT = 0x2,
    RACESETTING_SOM_LEFT = 0x3, //Pulsar Left
    RACESETTING_SOM_RIGHT = 0x4, //Pulsar Right
    RACESETTING_SOM_SP = 0x5, //mkw-sp's place, under the timer (2026-12-16): the Pulsar Right look there
    RACESETTING_SOM_KAZUKI = 0x6, //Kazuki's speedometer (2026-12-21): bottom right, the game's 3D digits (CtrlRaceSpeedoKazuki)
    RACESETTING_SOM_COUNT
};

enum RaceSettingSOMDigits {
    HOSTSETTING_SOM_DIGITS_0,
    HOSTSETTING_SOM_DIGITS_1,
    HOSTSETTING_SOM_DIGITS_2,
    HOSTSETTING_SOM_DIGITS_3
};

//HOST SETTINGS
enum HostSettingHAW {
    HOSTSETTING_HOSTWINS_DISABLED,
    HOSTSETTING_HOSTWINS_ENABLED
};

//what the old CC setting saved in the host page's radio 1 (SETTINGHOST_RADIO_OLDKO), which nothing reads now
enum HostSettingHostCC {
    HOSTSETTING_CC_NORMAL,
    HOSTSETTING_CC_150,
    HOSTSETTING_CC_100,
    HOSTSETTING_CC_MIRROR
};

enum HostSettingMiiHeads {
    HOSTSETTING_ALLOW_MIIHEADS_DISABLED,
    HOSTSETTING_ALLOW_MIIHEADS_ENABLED
};

//what the old Tracks setting saved in the host page's radio 3, which Force 1v1 Final has now (SETTINGHOST_RADIO_KOFINAL)
enum HostSettingRegs {
    HOSTSETTING_ALLOW_REGS_DISABLED,
    HOSTSETTING_ALLOW_REGS_ENABLED,
    HOSTSETTING_ALLOW_REGONLY_ENABLED
};

enum HostSettingGPRACES {
    HOSTSETTING_GP_RACES_4,
    HOSTSETTING_GP_RACES_5,
    HOSTSETTING_GP_RACES_6,
    HOSTSETTING_GP_RACES_7,
    HOSTSETTING_GP_RACES_8,
    HOSTSETTING_GP_RACES_9,
    HOSTSETTING_GP_RACES_10,
    HOSTSETTING_GP_RACES_11,
    HOSTSETTING_GP_RACES_12,
    HOSTSETTING_GP_RACES_16,
    HOSTSETTING_GP_RACES_24,
    HOSTSETTING_GP_RACES_32,
    HOSTSETTING_GP_RACES_1,
    HOSTSETTING_GP_RACES_2,
    HOSTSETTING_GP_RACES_3,
    //space for a 7th setting is available
};

//OTTSETTINGS
enum OTTSettingOnline {
    OTTSETTING_ONLINE_DISABLED,
    OTTSETTING_ONLINE_NORMAL,
    OTTSETTING_ONLINE_FEATHER,
};

enum OTTSettingOffline {
    OTTSETTING_OFFLINE_DISABLED,
    OTTSETTING_OFFLINE_NORMAL,
    OTTSETTING_OFFLINE_FEATHER,
};

enum OTTSettingCombo {
    OTTSETTING_COMBO_DISABLED,
    OTTSETTING_COMBO_ENABLED
};

enum OTTSettingUMTs {
    OTTSETTING_UMTS_DISABLED,
    OTTSETTING_UMTS_ENABLED
};

//KOSETTINGS
enum KOSettingEnabled {
    KOSETTING_DISABLED,
    KOSETTING_ENABLED,
};
enum KOSettingFINAL {
    KOSETTING_FINAL_DISABLED,
    KOSETTING_FINAL_ALWAYS,
};
enum KOSettingKOPerRace {
    KOSETTING_KOPERRACE_1,
    KOSETTING_KOPERRACE_2,
    KOSETTING_KOPERRACE_3,
    KOSETTING_KOPERRACE_4
};

enum KOSettingRacesPerKO {
    KOSETTING_RACESPERKO_1,
    KOSETTING_RACESPERKO_2,
    KOSETTING_RACESPERKO_3,
    KOSETTING_RACESPERKO_4
};
//KOSETTINGS

}//namespace Pulsar



#endif