#include <kamek.hpp>
#include <Network/ServerList.hpp>
#include <DirectJoin/DirectJoin.hpp>
#include <core/rvl/DWC/DWCMatch.hpp>
#include <core/rvl/OS/OS.hpp>
#include <include/c_string.h>

// See ServerList.hpp

extern "C" {
void* ServerBrowserNewA(const char* queryForGame, const char* queryFromGame, const char* key, int version, int maxUpdates, int queryVersion, int isLan, void* callback, void* instance);
void ServerBrowserFree(void* browser);
int ServerBrowserBeginUpdate2(void* browser, int isAsync, int isDisconnecting, const u8* fields, int fieldCount, const char* filter, int options, int maxServers);
int ServerBrowserThink(void* browser);
int ServerBrowserCount(void* browser);
void* ServerBrowserGetServer(void* browser, int index);
int SBServerGetIntValueA(void* server, const char* key, int fallback);
const char* SBServerGetStringValueA(void* server, const char* key, const char* fallback);
void qr2_register_keyA(int id, const char* name);
void DWC_ShutdownFriendsMatch();
void* gethostbyname(const char* name);  // GameSpy's (gsPlatformSocket): hostent with the addresses at + 12
int connect(int socket, const void* address, int length);
int SetSockBlocking(int socket, int isBlocking);
s32 SOConnect(s32 socket, const void* address);  // 801ed270
void OSSleepTicks(s64 ticks);  // 801aaca8
}

namespace Pulsar {
namespace Network {
namespace ServerList {

static const u32 LONGEST_MS = 10000;
static const int REASON_COMPLETE = 4;  // GameSpy's sbc_updatecomplete
static const int REASON_ERROR = 5;  // sbc_queryerror

static void* s_browser = nullptr;
static State s_state = STATE_NONE;
static u32 s_askedMs = 0;
static Console s_consoles[MAX_CONSOLES];
static u32 s_count = 0;
static Reader s_reader = nullptr;

static u32 NowMs() { return static_cast<u32>(OS::TicksToMilliseconds(OS::GetTime())); }

// ---------------------------------------------------------------------------------------------------------------------------------
// The way to the server (the library's ServerListConnect), for this list only
static const u32 CONNECT_MS = 1500;
static bool s_isConnecting = false;
static u32 s_serverIp = 0;  // what the last name lookup of DWC's or this list found

static void* LookUpServer(const char* name) {
    static u32 address;
    static u32* addresses[2] = {&address, nullptr};
    static struct {
        const char* name;
        void* aliases;
        s16 type;
        s16 length;
        u32** addresses;
    } known = {nullptr, nullptr, 2, 4, addresses};
    if (s_isConnecting && s_serverIp != 0) {
        address = s_serverIp;
        return &known;
    }
    void* host = gethostbyname(name);
    if (host != nullptr) s_serverIp = ***reinterpret_cast<u32***>(static_cast<u8*>(host) + 12);
    return host;
}
kmCall(0x8011f024, LookUpServer);

static int ConnectToServer(int socket, const void* address, int length) {
    if (!s_isConnecting) return connect(socket, address, length);
    static const s32 IS_CONNECTED = -30;  // SO_EISCONN
    static const s32 AGAIN = -6;  // SO_EAGAIN, SO_EALREADY, SO_EINPROGRESS
    static const s32 ALREADY = -7;
    static const s32 IN_PROGRESS = -26;
    u8 to[8] __attribute__((aligned(4)));
    memcpy(to, address, sizeof(to));
    to[0] = sizeof(to);  // as the library's connect does
    SetSockBlocking(socket, 0);
    const u32 began = NowMs();
    s32 ret = SOConnect(socket, to);
    while ((ret == IN_PROGRESS || ret == ALREADY || ret == AGAIN) && NowMs() - began < CONNECT_MS) {
        OSSleepTicks(OS::GetTimerClock() / 50);
        ret = SOConnect(socket, to);
    }
    SetSockBlocking(socket, 1);
    return ret == 0 || ret == IS_CONNECTED ? 0 : -1;
}
kmCall(0x8011f084, ConnectToServer);

static void OnAnswer(void* browser, int reason, void* server, void* instance) {
    if (reason == REASON_ERROR) s_state = STATE_FAILED;
    if (reason != REASON_COMPLETE) return;
    const int count = ServerBrowserCount(browser);
    s_count = 0;
    if (s_reader != nullptr) {
        s_reader(nullptr);
        for (int i = 0; i < count; ++i) s_reader(ServerBrowserGetServer(browser, i));
        s_state = STATE_ANSWERED;
        return;
    }
    for (int i = 0; i < count && s_count < MAX_CONSOLES; ++i) {
        void* entry = ServerBrowserGetServer(browser, i);
        Console& console = s_consoles[s_count];
        console.pid = static_cast<u32>(SBServerGetIntValueA(entry, "dwc_pid", 0));
        if (console.pid == 0) continue;
        console.room = static_cast<u32>(SBServerGetIntValueA(entry, "dwc_groupid", 0));
        console.others = static_cast<u8>(SBServerGetIntValueA(entry, "numplayers", 0));
        console.isHost = SBServerGetIntValueA(entry, "dwc_hoststate", 0) == 2;
        console.isClosed = SBServerGetIntValueA(entry, "dwc_suspend", 0) != 0;
        ++s_count;
    }
    s_state = STATE_ANSWERED;
}

static void FreeBrowser() {
    void* browser = s_browser;
    s_browser = nullptr;
    if (browser != nullptr) ServerBrowserFree(browser);
}

u32 GetInt(void* entry, const char* key) { return static_cast<u32>(SBServerGetIntValueA(entry, key, 0)); }
const char* GetString(void* entry, const char* key) {
    const char* text = SBServerGetStringValueA(entry, key, "");
    return text != nullptr ? text : "";
}

bool Ask(const char* filter, Reader reader) {
    End();
    const DWC::MatchControl* mc = DWC::MatchControl::sInstance;
    if (mc == nullptr || DirectJoin::Mgr::IsActive()) return false;
    if (mc->gameName == nullptr || mc->secretKey == nullptr) return false;
    s_browser = ServerBrowserNewA(mc->gameName, mc->gameName, mc->secretKey, 0, 20, 1, 0, reinterpret_cast<void*>(&OnAnswer), nullptr);  // as DWC makes its own (800e4330)
    if (s_browser == nullptr) return false;
    static const u8 fields[] = {8, 10, 50, 51, 52, 53, 54, 55, 56, 100, 104};  // numplayers, maxplayers, DWC's own, and for a reader the game's region and the pack's
    // DWC names them to the library as a search begins; before the first one the library reads the names at address 0
    static const char* const names[] = {"dwc_pid", "dwc_mtype", "dwc_mver", "dwc_eval", "dwc_groupid", "dwc_hoststate", "dwc_suspend", "rk", "lum"};
    for (u32 i = 2; i < sizeof(fields); ++i) qr2_register_keyA(fields[i], names[i - 2]);
    s_reader = reader;
    s_state = STATE_ASKING;
    s_askedMs = NowMs();
    s_isConnecting = true;
    const int error = ServerBrowserBeginUpdate2(s_browser, 1, 1, fields, reader != nullptr ? sizeof(fields) : sizeof(fields) - 2, filter, 0, 0);
    s_isConnecting = false;
    if (error != 0) {
        End();
        return false;
    }
    return true;
}

State Think(Reader reader) {
    if (reader != s_reader) return STATE_NONE;
    if (s_browser == nullptr) return s_state;
    if (s_state == STATE_ASKING) ServerBrowserThink(s_browser);  // calls OnAnswer
    if (s_state == STATE_ASKING && NowMs() - s_askedMs > LONGEST_MS) s_state = STATE_FAILED;
    if (s_state != STATE_ASKING) FreeBrowser();
    return s_state;
}

u32 GetCount() { return s_state == STATE_ANSWERED ? s_count : 0; }
const Console& Get(u32 index) { return s_consoles[index]; }

void End() {
    FreeBrowser();
    s_state = STATE_NONE;
    s_count = 0;
}

// The network's loop is over: DWC's memory goes, and the list with it
static void EndWithSession() {
    End();
    s_serverIp = 0;
    DWC_ShutdownFriendsMatch();
}
kmCall(0x806579d8, EndWithSession);

}  // namespace ServerList
}  // namespace Network
}  // namespace Pulsar
