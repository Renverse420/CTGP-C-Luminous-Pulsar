#ifndef __DOLPHINIOS_HPP
#define __DOLPHINIOS_HPP

#include <PulsarSystem.hpp>

namespace Dolphin {

// https://github.com/dolphin-emu/dolphin/blob/af064c57dee4e116bfdb2e82f7bcc8376ae813a8/Source/Core/Core/IOS/DolphinDevice.cpp#L28-L41
enum DolphinIOCTL {
    IOCTL_DOLPHIN_GET_ELAPSED_TIME = 0x01,
    IOCTL_DOLPHIN_GET_VERSION = 0x02,
    IOCTL_DOLPHIN_GET_SPEED_LIMIT = 0x03,
    IOCTL_DOLPHIN_SET_SPEED_LIMIT = 0x04,
    IOCTL_DOLPHIN_GET_CPU_SPEED = 0x05,
    IOCTL_DOLPHIN_GET_REAL_PRODUCTCODE = 0x06,
    IOCTL_DOLPHIN_DISCORD_SET_CLIENT = 0x07,
    IOCTL_DOLPHIN_DISCORD_SET_PRESENCE = 0x08,
    IOCTL_DOLPHIN_DISCORD_RESET = 0x09,
    IOCTL_DOLPHIN_GET_SYSTEM_TIME = 0x0A,
    //only the native version (WiiCompiled) has these; to be asked only once it is known to be one
    IOCTL_WIICOMPILED_DISCORD_SET_JOIN = 0x100,
    IOCTL_WIICOMPILED_DISCORD_TAKE_JOIN = 0x101,
    IOCTL_WIICOMPILED_TAKE_TYPED_TEXT = 0x102, //not in every version of it: TakeTypedText asks once
};

enum TypedTextMode {
    TYPED_DIGITS = 1, //0 to 9 and the keys below, nothing else
    TYPED_TEXT = 2,
};

//in the typed text, besides its letters
enum TypedKey {
    TYPED_DELETE = 0x08,
    TYPED_OK = 0x0D,
    TYPED_BACK = 0x1B,
};

/**
 * @brief Check if the game is running on an emulator
 * @return Indicates if the game is running on an emulator
 */
bool IsEmulator();

/**
 * @brief Get the elapsed time since the game started
 * @param elapsedTime The elapsed time in milliseconds
 * @return Indicates success or failure
 */
bool GetElapsedTime(u32& elapsedTime);

/**
 * @brief How many milliseconds this console's clock has fallen behind in online races: a Dolphin that can't keep up has a slow clock, too
 * @return Always 0 on a Wii. Goes back a little when Dolphin catches up
 */
u32 GetMillisecondsBehind();

/**
 * @brief Get the version of Dolphin
 * @param version Output string version
 * @param length Length of the output string buffer
 * @return Indicates success or failure
 */
bool GetVersion(char* version, u32 length);

/**
 * @brief Sets the emulation speed limit (percent)
 * @param speedLimit The speed limit in percent
 * @return Indicates success or failure
 */
bool GetSpeedLimit(u32& speedLimit);

/**
 * @brief Sets the emulation speed limit (percent)
 * @param speedLimit The speed limit in percent
 * @return Indicates success or failure
 */
bool SetSpeedLimit(u32& speedLimit);

/**
 * @brief Get the CPU speed
 * @param cpuSpeed The CPU speed in ticks per second
 * @return Indicates success or failure
 */
bool GetCPUSpeed(u32& cpuSpeed);

/**
 * @brief Get the real product code of the game
 * @param productCode Output string product code
 * @param length Length of the output string buffer
 * @return Indicates success or failure
 */
bool GetRealProductCode(char* productCode, u32 length);

/**
 * @brief Set the Discord client ID
 * @param clientID The client ID
 * @return Indicates success or failure
 */
bool SetDiscordClient(char* clientID);

/**
 * @brief Set the Discord presence
 * @param details The details of the presence
 * @param state The state of the presence
 * @param largeImageKey The large image key
 * @param largeImageText The large image text
 * @param smallImageKey The small image key
 * @param smallImageText The small image text
 * @param startTimestamp The start timestamp
 * @param endTimestamp The end timestamp
 * @param partySize The party size
 * @param partyMax The party max
 * @return Indicates success or failure
 */
bool SetDiscordPresence(
    char* details,
    char* state,
    char* largeImageKey,
    char* largeImageText,
    char* smallImageKey,
    char* smallImageText,
    u64 startTimestamp,
    u64 endTimestamp,
    u32 partySize,
    u32 partyMax);


/**
 * @brief Is this the native version of the game (WiiCompiled), whose /dev/dolphin has more calls than Dolphin's
 */
bool IsWiiCompiled();

/**
 * @brief Offer an invite on Discord (WiiCompiled only)
 * @param partyId What Discord tells parties apart by, which everybody can see
 * @param secret What the game of a player who was let in gets. Both empty: no invite
 */
bool SetDiscordJoin(const char* partyId, const char* secret);

/**
 * @brief The secret of an invite the player has accepted on Discord, once (WiiCompiled only)
 * @param waitMilliseconds How long to wait for one, only in a game that Discord started
 * @return true: secret has one, or is empty when there is none
 */
bool TakeDiscordJoin(char* secret, u32 length, u32 waitMilliseconds);

/**
 * @brief What was typed on the computer's own keyboard since the last call (WiiCompiled only). To be asked every frame while a page takes text: for that long the keys
 * belong to the page, whatever controller the player has, and press none of its buttons
 * @param text Gets the letters and TypedKeys, with a zero behind them
 * @param count How many of them have room in text, with the zero
 * @return true: there is something in it
 */
bool TakeTypedText(TypedTextMode mode, u16* text, u32 count);

/**
 * @brief Reset the Discord presence
 * @return Indicates success or failure
 */
bool ResetDiscord();

/**
 * @brief Get the system time
 * @param systemTime The system time in milliseconds
 * @return Indicates success or failure
 */
bool GetSystemTime(u64& systemTime);

} // namespace Dolphin

#endif