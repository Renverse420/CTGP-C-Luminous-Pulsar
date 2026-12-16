#include <kamek.hpp>
#include <MarioKartWii/Audio/AudioManager.hpp>
#include <MarioKartWii/UI/Section/SectionMgr.hpp>
#include <Sound/MiscSound.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/BattleArenas.hpp>
#include <SlotExpansion/UI/ExpansionUIMisc.hpp>
#include <Settings/Settings.hpp>


namespace Pulsar {
namespace Sound {
//Custom implementation of music slot expansion; this would break with regs
//kmWrite32(0x8009e0dc, 0x7F87E378); //mr r7, r28 to get string length

static char pulPath[0x100];
s32 CheckBRSTM(const nw4r::snd::DVDSoundArchive* archive, PulsarId id, bool isFinalLap) {

    const char* root = archive->extFileRoot;
    const char* lapSpecifier = isFinalLap ? "_f" : "_n";
    s32 ret = -1;
    char trackName[0x100];
    UI::GetTrackBMG(trackName, id);
    snprintf(pulPath, 0x100, "%sstrm/%s%s.brstm", root, trackName, lapSpecifier);
    ret = DVD::ConvertPathToEntryNum(pulPath);
    if(ret < 0) {
        const u8 variantIdx = CupsConfig::sInstance->GetCurVariantIdx();
        if(variantIdx == 0) snprintf(pulPath, 0x50, "%sstrm/%d%s.brstm", root, CupsConfig::ConvertTrack_PulsarIdToRealId(id), lapSpecifier);
        else snprintf(pulPath, 0x50, "%sstrm/%d_%d%s.brstm", root, CupsConfig::ConvertTrack_PulsarIdToRealId(id), variantIdx, lapSpecifier);
        ret = DVD::ConvertPathToEntryNum(pulPath);
    }
    return ret;
}

//A custom battle arena's music (BattleArenas.hpp), named as its course file. "Final lap" there is the fast music of a battle's last minute
static s32 CheckArenaBRSTM(const nw4r::snd::DVDSoundArchive* archive, const BattleArenas::Arena& arena, bool isFinalLap) {
    snprintf(pulPath, 0x100, "%sstrm/%s%s.brstm", archive->extFileRoot, arena.name, isFinalLap ? "_f" : "_n");
    return DVD::ConvertPathToEntryNum(pulPath);
}

/*A custom arena's music is played at full volume, whatever its slot.
The game plays a stream at the volume the sound archive gives its sound, which was set for that slot's own music: of 127, DS
Twilight House's is 55, GBA Battle Course 3's 60, N64 Skyscraper's 72, Delfino Pier's 83, Thwomp Desert's 93, GCN Cookie Land's
112. An arena's music took the volume of the slot it runs on, so the same file came out 6 dB lower on DS Twilight House than on
GCN Cookie Land. Its sound is given the factor that undoes the archive's volume.
The sound isn't known where the file is opened (MusicSlotsExpand), so the stream opened for the arena is remembered until the
task that loads its header, the first place that has both the stream and the sound it is for.
The arenas' files are levelled to one loudness. A file that is louder says so in its header (the volume byte of
Sound/BRSARPatches.cpp), which still applies on top of this.*/
static const nw4r::ut::FileStream* arenaStream = nullptr;

void SetArenaMusicVolume(nw4r::snd::detail::StrmPlayer* player, const nw4r::ut::FileStream* stream) {
    if(stream == nullptr || stream != arenaStream) return;
    nw4r::snd::detail::StrmSound* sound = reinterpret_cast<nw4r::snd::detail::StrmSound*>(
        reinterpret_cast<u8*>(player) - offsetof(nw4r::snd::detail::StrmSound, strmPlayer));
    const nw4r::snd::SoundArchive* soundArchive = Audio::Manager::sInstance->soundArchivePlayer->soundArchive;
    nw4r::snd::SoundArchive::SoundInfo info;
    if(soundArchive->ReadSoundInfo(sound->soundId, &info) && info.volume != 0 && info.volume < 127) {
        sound->ambientParam.volume = 127.0f / static_cast<float>(info.volume); //one of the factors of the sound's volume, 1 otherwise
    }
}

//StrmHeaderLoadTask::Execute, about to call StrmPlayer::LoadHeader: r3 is the player, r4 its stream, r5 the start offset's type
asmFunc ArenaMusicVolumeHook() {
    ASM(
        nofralloc;
    stwu r1, -0x20(r1);
    mflr r0;
    stw r0, 0x24(r1);
    stw r3, 0x8(r1);
    stw r4, 0xC(r1);
    stw r5, 0x10(r1);
    bl SetArenaMusicVolume;
    lwz r3, 0x8(r1);
    lwz r4, 0xC(r1);
    lwz r5, 0x10(r1);
    lwz r6, 0x1C(r31); //the instruction replaced: the start offset, from the task
    lwz r0, 0x24(r1);
    mtlr r0;
    addi r1, r1, 0x20;
    blr;
        );
}
kmCall(0x800a8090, ArenaMusicVolumeHook);

nw4r::ut::FileStream* MusicSlotsExpand(nw4r::snd::DVDSoundArchive* archive, void* buffer, int size,
    const char* extFilePath, u32 r7, u32 length) {

    u8 isBRSTMOn = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_RADIO_BRSTM);
    const char firstChar = extFilePath[0xC];
    const CupsConfig* cupsConfig = CupsConfig::sInstance;
    const PulsarId track = cupsConfig->GetWinning();
    const BattleArenas::Arena* arena = BattleArenas::GetCurrent(); //a battle on a custom arena: its music, not the winning course's
    if((firstChar == 'n' || firstChar == 'S' || firstChar == 'r') && (arena != nullptr || !CupsConfig::IsReg(track)) && isBRSTMOn == RACESETTING_BRSTM_ENABLED) {
        bool isFinalLap = false;
        register u32 strLength;
        asm(mr strLength, r28;);
        const char finalChar = extFilePath[strLength];
        if(finalChar == 'f' || finalChar == 'F') isFinalLap = true;

        bool found = false;
        if(arena != nullptr) {
            if(CheckArenaBRSTM(archive, *arena, isFinalLap) >= 0) found = true;
            else if(isFinalLap) {
                if(CheckArenaBRSTM(archive, *arena, false) >= 0) found = true;
                if(found) Audio::Manager::sInstance->soundArchivePlayer->soundPlayerArray->soundList.GetFront().ambientParam.pitch = 1.1f;
            }
        }
        else if(CheckBRSTM(archive, track, isFinalLap) >= 0) found = true;
        else if(isFinalLap) {
            if(CheckBRSTM(archive, track, false) >= 0) found = true;
            if(found) Audio::Manager::sInstance->soundArchivePlayer->soundPlayerArray->soundList.GetFront().ambientParam.pitch = 1.1f;
        }
        if(found) extFilePath = pulPath;
    }
    nw4r::ut::FileStream* stream = archive->OpenExtStream(buffer, size, extFilePath, 0, length);
    if(arena != nullptr && extFilePath == pulPath) arenaStream = stream; //an arena's music: SetArenaMusicVolume
    else if(stream == arenaStream) arenaStream = nullptr; //another file's stream has its place in memory now
    return stream;
}
kmCall(0x8009e0e4, MusicSlotsExpand);

}//namespace Sound
}//namespace Pulsar