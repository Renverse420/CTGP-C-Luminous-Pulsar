#include <kamek.hpp>
#include <MarioKartWii/UI/Page/Other/GlobeSearch.hpp>
#include <PulsarSystem.hpp>
#include <UI/UI.hpp>
#include <Network/WorldwideRooms.hpp>

kmWrite32(0x80609268, 0x7f63db78);
namespace Pulsar {
namespace UI {

//On the way to the room the player has picked (UI/RoomList): what it waits for, in place of the game's "looking for opponents". One line: two come out flat in this window
static void ShowWayToRoom(Pages::GlobeSearch& page) {
    static u32 shown = Network::WorldwideRooms::WAY_ANY;
    const Network::WorldwideRooms::Way way = Network::WorldwideRooms::GetWay();
    const u32 phase = *reinterpret_cast<const u32*>(&page.unknown_0x44); //0 and 1: until the room is there
    if(page.currentState != STATE_ACTIVE || phase > 1) {
        shown = Network::WorldwideRooms::WAY_ANY;
        return;
    }
    static u32 frames = 0; //the page writes its own text again now and then
    if(way == shown && ++frames % 20 != 0) return;
    shown = way;
    const bool isBattle = Network::WorldwideRooms::GetMode() == Network::WorldwideRooms::KIND_BATTLE;
    wchar_t text[80];
    Network::WorldwideRooms::Room room;
    switch(way) {
        case Network::WorldwideRooms::WAY_GOING:
            if(Network::WorldwideRooms::GetPicked(room) && room.name[0] != 0) swprintf(text, 80, L"Joining %ls's room...", room.name);
            else swprintf(text, 80, L"Joining the room...");
            break;
        case Network::WorldwideRooms::WAY_CLOSED:
            swprintf(text, 80, L"Waiting for their %ls to start...", isBattle ? L"battle" : L"race"); //they vote
            break;
        case Network::WorldwideRooms::WAY_FULL:
            swprintf(text, 80, L"Waiting for a free place...");
            break;
        case Network::WorldwideRooms::WAY_GONE:
            swprintf(text, 80, L"Room gone. Looking for another...");
            break;
        case Network::WorldwideRooms::WAY_UNREACHABLE:
            swprintf(text, 80, L"Can't get in. Looking for another...");
            break;
        default:
            return;
    }
    Text::Info info;
    info.strings[0] = text;
    page.messageWindow.LayoutUIControl::SetMessage(BMG_TEXT, &info);
}

void PatchGlobeSearchBMG(Pages::GlobeSearch* globeSearch) {
    globeSearch->countdown.Update();
    ShowWayToRoom(*globeSearch);
    if(System::sInstance->netMgr.deniesCount >= 3) globeSearch->messageWindow.LayoutUIControl::SetMessage(UI::BMG_TOO_MANY_DENIES);
}
kmCall(0x8060926c, PatchGlobeSearchBMG);

}//namespace UI
}//namespace Pulsar