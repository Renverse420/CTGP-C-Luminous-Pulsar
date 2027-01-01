#include <kamek.hpp>
#include <PulsarSystem.hpp>
#include <Config.hpp>
#include <Settings/SettingsParam.hpp>
#include <IO/PAL60.hpp>
#include <UI/CtrlRaceBase/WideHUD.hpp>

namespace Pulsar {

namespace Settings {

//the shown pages, from Page 1: Menu & Race (the race page) first, the HUD colors last. Not shown: the menu page, whose settings moved to the
//race page and menu 2, the Online TT page, whose settings moved to the host page, Extended Teams' old page (the user page,
//index 7), whose settings moved to the host page and menu 2, and the host page itself (2026-12-14, the user's request): only the
//room's Close opens it, with its Start
const u8 Params::pageOrder[Params::shownPageCount] ={
    SETTINGSTYPE_RACE, SETTINGSTYPE_HUDSOUND, SETTINGSTYPE_MENU2, SETTINGSTYPE_HUDCOLOR
};

//A page shows maxRowCount (8) rows at full size, radios and scrollers in any mix (8 radios, 8 scrollers, 5 + 3...); more rows are made
//smaller. Radios fill the rows from the top, scrollers sit under them with scroller 0 at the bottom; hidden radios
//leave no gap (IsRadioHidden)
u8 Params::radioCount[Params::pageCount] ={
    0, 8, 9, 0, 5, 6, 1, //menu (not shown), race (Pack Music, Disable Music and the old Speedometer hidden), host, OTT (not shown), HUD & Sound, menu 2 (BRSAR Patching hidden), HUD colors (HUD Colors)
    0 //user pages: Extended Teams' old page
};
u8 Params::scrollerCount[Params::pageCount] ={ 0, 2, 4, 0, 3, 3, 8, 0 }; //menu, race, host, OTT, HUD & Sound, menu 2, HUD colors, Extended Teams' old page

u8 Params::buttonsPerPagePerRow[Params::pageCount][Params::maxRadioCount] = //first row is PulsarSettingsType, 2nd is rowIdx of radio, at most maxButtonsPerRow (5)
{
    //Menu, not shown: only the CT order is still used here, by its popup (Alphabetical, the pack's, Retros Only, CTs Only, Custom)
    { 0, 5, 0, 0, 0, 0, 0, 0, 0 },
    //Race: Mii Heads, Music SpeedUp, Pack Music (always on), Battle Glitch, Speedometer (a scroller now), Input Display (Disabled, Enabled,
    //Standard Only), Fast Menus, Disable Music (Music Volume does it now)
    { 2, 2, 0, 2, 0, 3, 2, 0, 0 },
    //Host: Host Always Wins, Battle Type (Balloon, Coin; in Host KO's old place), Mii Heads, Force 1v1 Final (in the old Tracks setting's
    //byte), Extended Teams, Worldwide Type (Normal, Online TT; in Game Mode's old radio), the Online TT page's Combo Change After Vote
    //and Player and Position Sounds, Find a Room (Shown, Hidden; the place was Smooth Netcode's, Betas 131-141)
    { 2, 2, 2, 2, 2, 2, 2, 2, 2 },
    { 0, 0, 0, 0, 0, 0, 0, 0, 0 }, //OTT, not shown
    { 3, 2, 2, 2, 2, 0, 0, 0, 0 }, //HUD & Sound: Live Gap (Disabled, Time Trials, Always), Drift Meter, Wide HUD (Edges, Middle), Hold to Restart, 60 Hz
    { 2, 2, 2, 3, 2, 0, 0, 0, 0 }, //Menu2, then Name Line (team or region color); BRSAR Patching is automatic since Beta 98
    { 2, 0, 0, 0, 0, 0, 0, 0, 0 }, //HUD colors: HUD Colors (Enabled, Disabled)
    { 0, 0, 0, 0, 0, 0, 0, 0, 0 }, //Extended Teams' old page
};

//rows whose buttons show the options in another order than their values', left to right (see Params::GetRadioOption)
struct RadioOrder {
    u8 page;
    u8 row;
    u8 options[Params::maxButtonsPerRow];
};
static const RadioOrder radioOrders[] ={
    //CT Order: the pack's own order ("Random") after the sorted ones, then the player's
    { SETTINGSTYPE_MENU, SETTINGMENU_RADIO_LAYOUT,
      { MENUSETTING_LAYOUT_ALPHABETICAL, MENUSETTING_LAYOUT_RETROS, MENUSETTING_LAYOUT_CTS, MENUSETTING_LAYOUT_DEFAULT, MENUSETTING_LAYOUT_CUSTOM } },
    //Battle Type: Balloon and Coin keep the values Beta 53's Battle row gave them (0, its Disabled, shows as Balloon)
    { SETTINGSTYPE_HOST, SETTINGHOST_RADIO_BATTLE, { HOSTBATTLE_BALLOON, HOSTBATTLE_COIN } },
    //HUD Colors: Disabled then Enabled, as the other on/off rows, while Enabled keeps the 0 that files from before have
    { SETTINGSTYPE_HUDCOLOR, SETTINGHUDCOLOR_RADIO_SWITCH, { HUDCOLORS_DISABLED, HUDCOLORS_ENABLED } },
};

static const u8* GetRadioOrder(u32 page, u32 row) {
    for(u32 i = 0; i < sizeof(radioOrders) / sizeof(radioOrders[0]); ++i) {
        if(radioOrders[i].page == page && radioOrders[i].row == row) return radioOrders[i].options;
    }
    return nullptr;
}

u8 Params::GetRadioOption(u32 page, u32 row, u32 button) {
    const u8* order = GetRadioOrder(page, row);
    if(order == nullptr || button >= buttonsPerPagePerRow[page][row]) return button;
    return order[button];
}

bool Params::IsRadioHidden(u32 page, u32 row) {
    return page == SETTINGSTYPE_MENU || page == SETTINGSTYPE_OTT
        || (page == SETTINGSTYPE_RACE && (row == SETTINGRACE_RADIO_OLDSOM || row == SETTINGRACE_RADIO_OLDBRSTM || row == SETTINGRACE_RADIO_OLDDISABLEMUSIC))
        || (page == SETTINGSTYPE_MENU2 && row == SETTINGMENU2_RADIO_OLDBRSAR)
        || (page == SETTINGSTYPE_HUDSOUND && (row == SETTINGHUDSOUND_RADIO_WIDEHUD && UI::GetScreenWidthFactor() <= 1.0f && UI::GetScreenHeightFactor() <= 1.0f //only where they do something
            || row == SETTINGHUDSOUND_RADIO_PAL60 && !IsPAL50Console()));
}

//pages whose rows show in another order than the usual one (see Params::GetRowOrderCount): every row the page shows, from the top, by
//setting (radio, or maxRadioCount + scroller); hidden rows (IsRadioHidden) are left out
struct RowOrder {
    u8 page;
    u8 count;
    u8 settings[Params::maxRadioCount + Params::maxScrollerCount];
};
static const RowOrder rowOrders[] ={
    //Menu & Race: the menu settings first, then the race ones (Battle Glitch where it was before it was hidden), the speedometer's two
    //scrollers last
    { SETTINGSTYPE_RACE, 7, { SETTINGRACE_RADIO_FASTMENUS, SETTINGRACE_RADIO_MII, SETTINGRACE_RADIO_SPEEDUP,
      SETTINGRACE_RADIO_BATTLE, SETTINGRACE_RADIO_INPUT, SETTINGRACE_SCROLL_SPEEDOMETER, SETTINGRACE_SCROLL_SOM } },
    //HUD & Sound: what is heard, what a race shows, then the rest
    { SETTINGSTYPE_HUDSOUND, 8, { SETTINGHUDSOUND_SCROLL_MUSIC, SETTINGHUDSOUND_SCROLL_SOUND, SETTINGHUDSOUND_SCROLL_NAMES, SETTINGHUDSOUND_RADIO_GAP,
      SETTINGHUDSOUND_RADIO_DRIFTMETER, SETTINGHUDSOUND_RADIO_WIDEHUD, SETTINGHUDSOUND_RADIO_HOLDRESTART, SETTINGHUDSOUND_RADIO_PAL60 } },
    //Host: the Game Mode scroller first, at the user's request, with the rows its options open right under it (Player and Position Sounds
    //and Combo Change After Vote for Online TT, Force 1v1 Final, Races between KOs and KO per Race for KO, Battle Type for Battle, Worldwide
    //Type for Worldwide), then the others, Races Per GP last
    { SETTINGSTYPE_HOST, 13, { SETTINGHOST_SCROLL_GAMEMODE, SETTINGHOST_RADIO_OTTSOUNDS, SETTINGHOST_RADIO_OTTCHANGECOMBO, SETTINGHOST_RADIO_KOFINAL,
      SETTINGHOST_SCROLL_RACESPERKO, SETTINGHOST_SCROLL_KOPERRACE, SETTINGHOST_RADIO_BATTLE, SETTINGHOST_RADIO_WORLDWIDE,
      SETTINGHOST_RADIO_HOSTWINS, SETTINGHOST_ALLOW_MIIHEADS, SETTINGHOST_RADIO_EXTENDEDTEAMS, SETTINGHOST_SCROLL_GP_RACES, SETTINGHOST_RADIO_LISTED } },
};

u32 Params::GetRowOrderCount(u32 page) {
    for(u32 i = 0; i < sizeof(rowOrders) / sizeof(rowOrders[0]); ++i) {
        if(rowOrders[i].page == page) return rowOrders[i].count;
    }
    return 0;
}

u8 Params::GetRowAt(u32 page, u32 place) {
    for(u32 i = 0; i < sizeof(rowOrders) / sizeof(rowOrders[0]); ++i) {
        if(rowOrders[i].page == page) return rowOrders[i].settings[place];
    }
    return 0;
}

//the settings that open a group of rows under them (Params::rowGroupCount per page at most) and the options that do (bit = option value),
//and the groups' rows, all by setting (radio, or maxRadioCount + scroller), the rows in the order they fade in
struct GroupSwitch {
    u8 page;
    u8 group;
    u8 setting;
    u8 openOptions;
};
static const u8 everyRoomMode = 1 << HOSTGAMEMODE_NORMAL | 1 << HOSTGAMEMODE_OTT | 1 << HOSTGAMEMODE_KO | 1 << HOSTGAMEMODE_MOGI
    | 1 << HOSTGAMEMODE_BATTLE; //not the worldwide starts, which leave the room: only Worldwide Type and Smooth Netcode show under Game Mode for them
static const GroupSwitch groupSwitches[] ={
    { SETTINGSTYPE_HOST, 0, SETTINGHOST_SCROLL_GAMEMODE, 1 << HOSTGAMEMODE_OTT },
    { SETTINGSTYPE_HOST, 1, SETTINGHOST_SCROLL_GAMEMODE, 1 << HOSTGAMEMODE_KO },
    //a Mogi and a battle turn Host Always Wins off (Mgr::IsHostAlwaysWins), so its row hides then (a battle's since 2026-12-18)
    { SETTINGSTYPE_HOST, 2, SETTINGHOST_SCROLL_GAMEMODE, 1 << HOSTGAMEMODE_NORMAL | 1 << HOSTGAMEMODE_OTT | 1 << HOSTGAMEMODE_KO },
    //a Mogi and a battle turn Mii Heads off (Mgr::AreHostMiiHeadsAllowed)
    { SETTINGSTYPE_HOST, 3, SETTINGHOST_SCROLL_GAMEMODE, 1 << HOSTGAMEMODE_NORMAL | 1 << HOSTGAMEMODE_OTT | 1 << HOSTGAMEMODE_KO },
    { SETTINGSTYPE_HOST, 4, SETTINGHOST_SCROLL_GAMEMODE, 1 << HOSTGAMEMODE_BATTLE },
    //Extended Teams and Races Per GP (Battle's too: hidden there for a moment on 2026-12-14, then back at the user's request). Combo Change
    //After Vote was in this group too until 2026-12-21; it is Online TT's (group 0) since (the user: "make change combo after vote only show
    //up for online tt")
    { SETTINGSTYPE_HOST, 5, SETTINGHOST_SCROLL_GAMEMODE, everyRoomMode },
    //Worldwide's Normal or Online TT
    { SETTINGSTYPE_HOST, 6, SETTINGHOST_SCROLL_GAMEMODE, 1 << HOSTGAMEMODE_WORLDWIDE },
};
struct GroupRow {
    u8 page;
    u8 group;
    u8 setting;
};
static const GroupRow groupRows[] ={
    { SETTINGSTYPE_HOST, 0, SETTINGHOST_RADIO_OTTSOUNDS },
    { SETTINGSTYPE_HOST, 0, SETTINGHOST_RADIO_OTTCHANGECOMBO },
    { SETTINGSTYPE_HOST, 1, SETTINGHOST_RADIO_KOFINAL },
    { SETTINGSTYPE_HOST, 1, SETTINGHOST_SCROLL_RACESPERKO },
    { SETTINGSTYPE_HOST, 1, SETTINGHOST_SCROLL_KOPERRACE },
    { SETTINGSTYPE_HOST, 2, SETTINGHOST_RADIO_HOSTWINS },
    { SETTINGSTYPE_HOST, 3, SETTINGHOST_ALLOW_MIIHEADS },
    { SETTINGSTYPE_HOST, 4, SETTINGHOST_RADIO_BATTLE },
    { SETTINGSTYPE_HOST, 5, SETTINGHOST_RADIO_EXTENDEDTEAMS },
    { SETTINGSTYPE_HOST, 5, SETTINGHOST_SCROLL_GP_RACES },
    { SETTINGSTYPE_HOST, 5, SETTINGHOST_RADIO_LISTED },
    { SETTINGSTYPE_HOST, 6, SETTINGHOST_RADIO_WORLDWIDE },
};

s32 Params::GetGroupSetting(u32 page, u32 group) {
    for(u32 i = 0; i < sizeof(groupSwitches) / sizeof(groupSwitches[0]); ++i) {
        if(groupSwitches[i].page == page && groupSwitches[i].group == group) return groupSwitches[i].setting;
    }
    return -1;
}

bool Params::IsGroupOpenOption(u32 page, u32 group, u8 option) {
    for(u32 i = 0; i < sizeof(groupSwitches) / sizeof(groupSwitches[0]); ++i) {
        if(groupSwitches[i].page == page && groupSwitches[i].group == group) return option < 8 && (groupSwitches[i].openOptions >> option & 1);
    }
    return false;
}

u32 Params::GetGroupSize(u32 page, u32 group) {
    u32 size = 0;
    for(u32 i = 0; i < sizeof(groupRows) / sizeof(groupRows[0]); ++i) {
        if(groupRows[i].page == page && groupRows[i].group == group) ++size;
    }
    return size;
}

s32 Params::GetRowGroup(u32 page, bool isScroller, u32 idx, u32& place) {
    const u32 setting = isScroller ? idx + maxRadioCount : idx;
    u32 counts[rowGroupCount] ={ 0 };
    for(u32 i = 0; i < sizeof(groupRows) / sizeof(groupRows[0]); ++i) {
        const GroupRow& row = groupRows[i];
        if(row.page != page) continue;
        if(row.setting == setting) {
            place = counts[row.group];
            return row.group;
        }
        ++counts[row.group];
    }
    place = 0;
    return -1;
}

u8 Params::GetValidRadioValue(u32 page, u32 row, u8 value) {
    for(u32 button = 0; button < buttonsPerPagePerRow[page][row]; ++button) {
        if(GetRadioOption(page, row, button) == value) return value;
    }
    return GetRadioOption(page, row, 0);
}

u8 Params::GetRadioButton(u32 page, u32 row, u32 option) {
    const u8* order = GetRadioOrder(page, row);
    if(order == nullptr) return option;
    for(u32 button = 0; button < buttonsPerPagePerRow[page][row]; ++button) {
        if(order[button] == option) return button;
    }
    return 0;
}

u16 Params::optionsPerPagePerScroller[Params::pageCount][Params::maxScrollerCount] =
{
    { 0, 0, 0, 0, 0, 0, 0, 0 }, //Menu, not shown (Boot To Retro WFC moved to menu 2)
    { 4, RACESETTING_SOM_COUNT, 0, 0, 0, 0, 0, 0 }, //Race: Speedometer Decimals, Speedometer
    //Host: Races Per GP, KO per Race (1-4), Races between KOs (1-4), Game Mode (Normal, Online TT, KO, Mogi, Battle, Worldwide; a Direct
    //Join room's page stops at Battle, SettingsPanel::OnActivate)
    { 15, 4, 4, HOSTGAMEMODE_COUNT, 0, 0, 0, 0 },
    { 0, 0, 0, 0, 0, 0, 0, 0 }, //OTT
    { maxVolume + 1, maxVolume + 1, maxNameTags + 1, 0, 0, 0, 0, 0 }, //HUD & Sound: Music Volume, Volume, Name Tags
    //Menu2: Offline Team Size (2, 3, 4, 6 players per team), Boot To Retro WFC (Disabled, License 1-4), My Stuff (Disabled, From Pack, CTGP,
    //CTGP Music Only)
    { 4, 5, MENUSETTING2_MYSTUFF_COUNT, 0, 0, 0, 0, 0 },
    //HUD colors: Bottom Blue, Green, Red (0 to 255), Bottom's picker (the presets and Custom), then the same for Top
    { 256, 256, 256, Params::hudColorPresetCount + 1, 256, 256, 256, Params::hudColorPresetCount + 1 },
    { 0, 0, 0, 0, 0, 0, 0, 0 }, //Extended Teams' old page
};

u8 Params::numberScrollers[Params::pageCount] ={ 0, 0, 0, 0, 0x7, 0, 0x77, 0 }; //HUD & Sound: all 3; HUD colors: all but the pickers (scrollers 3 and 7)

//HUD Color (Top) and (Bottom)'s presets, in the order of HUDColorPreset
const u8 Params::hudColorPresets[Params::hudColorPresetCount][3] ={
    {255, 255, 255},  // White
    {20, 20, 20},  // Black
    {255, 0, 0},  // Red
    {255, 154, 46},  // Orange
    {233, 212, 0},  // Yellow
    {7, 255, 0},  // Green
    {8, 39, 245},  // Blue
    {144, 0, 255},  // Purple
    {255, 201, 237},  // Pink
    {255, 0, 255},  // Magenta
    {36, 224, 255},  // Cyan
    {202, 155, 255}, // Lavender
    {212, 175, 55}, // Gold
    {185, 242, 255}, // Diamond
    {80, 200, 120}, // Emerald
    {48, 170, 170},  // OptPack
};

s32 Params::GetCustomColorPicker(u32 page, u32 scroller) {
    if(page != SETTINGSTYPE_HUDCOLOR) return -1;
    const u32 setting = scroller + maxRadioCount;
    if(setting >= SETTINGHUDCOLOR_SCROLL_BOTTOM_BLUE && setting <= SETTINGHUDCOLOR_SCROLL_BOTTOM_RED) return SETTINGHUDCOLOR_SCROLL_BOTTOM - maxRadioCount;
    if(setting >= SETTINGHUDCOLOR_SCROLL_TOP_BLUE && setting <= SETTINGHUDCOLOR_SCROLL_TOP_RED) return SETTINGHUDCOLOR_SCROLL_TOP - maxRadioCount;
    return -1;
}

}//namespace Settings
}//namespace Pulsar