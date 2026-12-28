#include <MarioKartWii/Audio/Race/AudioItemAlterationMgr.hpp>
#include <MarioKartWii/Audio/RaceMgr.hpp>
#include <MarioKartWii/RKNet/RKNetController.hpp>
#include <MarioKartWii/GlobalFunctions.hpp>
#include <MarioKartWii/UI/Ctrl/PushButton.hpp>
#include <SlotExpansion/CupsConfig.hpp>
#include <SlotExpansion/CustomLayout.hpp>
#include <Settings/Settings.hpp>
#include <PulsarSystem.hpp>
#include <UI/UI.hpp>


namespace Pulsar {

CupsConfig* CupsConfig::sInstance = nullptr;

//The cups a list of tracks takes when they are filled one after the other. An odd count is fine: the cup select's list wraps around from
//the last cup to the first
static u32 GetLayoutCupCount(u32 trackCount) {
    return (trackCount + 3) / 4;
}

//those cups' places: the tracks, then emptyPlace for the rest of the last cup
static u16* FillCups(const u16* tracks, u32 count) {
    const u32 placeCount = GetLayoutCupCount(count) * 4;
    u16* places = new u16[placeCount];
    for(int place = 0; place < placeCount; ++place) places[place] = place < count ? tracks[place] : CupsConfig::emptyPlace;
    return places;
}

//the place of the nth track among a list's places (the pack's own cups can have an empty place before the last cup)
static u32 FindPlace(const u16* places, u32 placeCount, u32 n) {
    for(u32 place = 0; place < placeCount; ++place) {
        if(places[place] == CupsConfig::emptyPlace) continue;
        if(n == 0) return place;
        --n;
    }
    return 0;
}

CupsConfig::CupsConfig(const CupsHolder& rawCups) : regsMode(rawCups.regsMode),
//Cup actions initialization
winningCourse(PULSARID_NONE), selectedCourse(PULSARID_FIRSTREG), lastSelectedCup(PULSARCUPID_FIRSTREG), lastSelectedCupButtonIdx(0), isAlphabeticalLayout(false),
curVariantIdx(0), lastVariantIdxByTrack(nullptr), pendingVariantIdx(0), hasPendingVariant(false),
trackCount(0), packCupCount(0), alphabeticalCount(0), retroTracks(nullptr), retroCount(0), ctOnlyTracks(nullptr), ctOnlyCount(0),
customTracks(nullptr), customCupCount(0), customCount(0), customDifferentCount(0)
{
    memset(&this->cur, 0, sizeof(this->cur));
    lastVariantIdxByTrack = new u8[0x2000];
    memset(lastVariantIdxByTrack, 0, 0x2000);
    if (regsMode != 1) {
        lastSelectedCup = PULSARCUPID_FIRSTCT;
        selectedCourse = PULSARID_FIRSTCT;
    }
    hasRegs = regsMode > 0;

    //An odd count stays odd: the cup select's list wraps around from the last cup to the first. The file always holds an even number of cups
    //(the pack creator repeats the first one after an odd count), so the repeated cup's tracks are skipped below
    const u32 count = rawCups.ctsCupCount;
    definedCTsCupCount = count;
    ctsCupCount = count;
    for (int i = 0; i < 4; ++i) trophyCount[i] = rawCups.trophyCount[i];

    const u32 placeCount = count * 4;
    const u32 filePlaceCount = (count + (count & 1)) * 4;

    mainTracks = new Track[placeCount];
    variants = new Variant[rawCups.totalVariantCount];
    variantsOffs = new u16[placeCount];

    memcpy(mainTracks, &rawCups.tracks, sizeof(Track) * placeCount);
    const u8* variantData = reinterpret_cast<const u8*>(&rawCups.tracks) + sizeof(Track) * filePlaceCount;
    memcpy(variants, variantData, sizeof(Variant) * rawCups.totalVariantCount);

    u16 cumulativeVarCount = 0;
    for (int i = 0; i < placeCount; ++i) {
        variantsOffs[i] = cumulativeVarCount; //* sizeof(Variant);
        cumulativeVarCount += mainTracks[i].variantCount;
    }

    //the pack's cups: each one's tracks first, then its empty places. A cup without any track is left out
    packTracks = new u16[placeCount];
    packCups = new u16[count];
    for (int cup = 0; cup < count; ++cup) {
        u16* const places = &packTracks[packCupCount * 4];
        u32 row = 0;
        for (int track = cup * 4; track < cup * 4 + 4; ++track) if (!IsEmptyTrack(track)) places[row++] = track;
        if (row == 0) continue;
        trackCount += row;
        packCups[packCupCount] = cup;
        ++packCupCount;
        for (; row < 4; ++row) places[row] = emptyPlace;
    }

    //all the tracks by name, as the pack creator sorted them (the repeated cup's come after all the others)
    const u16* alphaData = reinterpret_cast<const u16*>(variantData + sizeof(Variant) * rawCups.totalVariantCount);
    u16* byName = new u16[placeCount];
    for (int i = 0; i < placeCount; ++i) if (!IsEmptyTrack(alphaData[i])) byName[alphabeticalCount++] = alphaData[i];
    alphabeticalTracks = FillCups(byName, alphabeticalCount);
    delete[] byName;

    layoutTracks = packTracks; //until SetLayout
    layoutCupCount = packCupCount;
    layoutTrackCount = trackCount;
}

//Converts trackID to track slot using table
CourseId CupsConfig::GetCorrectTrackSlot() const {
    const CourseId realId = ConvertTrack_PulsarIdToRealId(this->winningCourse);
    if (IsReg(this->winningCourse)) return realId;
    else return static_cast<CourseId>(this->cur.slot);
}

//MusicSlot
inline int CupsConfig::GetCorrectMusicSlot() const {
    register const Audio::RaceMgr* mgr;
    asm(mr mgr, r30;);
    CourseId realId = mgr->courseId;
    if (realId <= 0x1F) { //!battle
        realId = ConvertTrack_PulsarIdToRealId(this->winningCourse);
        if (!IsReg(this->winningCourse)) realId = static_cast<CourseId>(this->cur.musicSlot);
    }
    int ret = Audio::ItemAlterationMgr::courseToSoundIdTable[realId];
    register Audio::RaceState futureState;
    asm(mr futureState, r31;);
    if (futureState == Audio::RACE_STATE_FAST && ret == SOUND_ID_GALAXY_COLOSSEUM) ret = SOUND_ID_GALAXY_COLOSSEUM - 1;
    return ret;
}

int CupsConfig::GetCRC32(PulsarId pulsarId) const {
    if (IsReg(pulsarId)) return RegsCRC32[pulsarId];
    else return this->GetTrack(pulsarId).crc32;
}

//Whether Config.pul says where a track's times and ghosts are, or a version's of it: "a93b086d/2" or "a93b086d". The Track Tool writes that for versions whose number or main track has
//changed since they came, so that they keep their times, and for new files, so that they don't get another's
static bool GetGhostFolderText(char* dest, u32 size, u32 track, u32 variantIdx) {
    const wchar_t* text = UI::GetConfigMsg(UI::BMG_GHOST_FOLDERS + (track << 4) + variantIdx);
    if (text == nullptr) return false;
    for (u32 i = 0; i < size; ++i) {
        const wchar_t c = text[i];
        dest[i] = static_cast<char>(c);
        if (c == 0) return i != 0;
        if ((c < '0' || c > '9') && (c < 'a' || c > 'f') && (c != '/' || i == 0)) return false;
    }
    return false; //too long
}

void CupsConfig::GetTrackGhostFolder(char* dest, PulsarId pulsarId, u8 variantIdx) const {
    const u32 crc32 = this->GetCRC32(pulsarId);
    const char* modFolder = System::sInstance->GetModFolder();
    char folder[16];
    if (IsReg(pulsarId)) snprintf(dest, IOS::ipcMaxPath, "%s/ghosts/%s", modFolder, &crc32);
    else if (GetGhostFolderText(folder, sizeof(folder), pulsarId - PULSARID_FIRSTCT, variantIdx)) snprintf(dest, IOS::ipcMaxPath, "%s/ghosts/%s", modFolder, folder);
    else if (variantIdx == 0) snprintf(dest, IOS::ipcMaxPath, "%s/ghosts/%08x", modFolder, crc32);
    else snprintf(dest, IOS::ipcMaxPath, "%s/ghosts/%08x/%d", modFolder, crc32, variantIdx);
}

u32 CupsConfig::RandomizeVariant(PulsarId id) const {
    u32 variantIdx = 0;
    if (!IsReg(id)) {
        const Track& track = GetTrack(id);
        Random random;
        variantIdx = random.NextLimited(track.variantCount + 1);
    }
    return variantIdx;
}

void CupsConfig::SetWinning(PulsarId id, u32 variantIdx) {
    if (IsReg(id)) variantIdx = 0;
    if (!IsReg(id)) {

        const Track& track = GetTrack(id);
        cur.crc32 = track.crc32;
        /*
            0xFF means "caller has no opinion, pick one". The modes below never want a surprise
            variant in that case. An index the caller passed explicitly is always honoured: that
            is the whole point of the variant page, and it is what TT relies on.
        */
        if (variantIdx == 0xFF) {
            const GameMode mode = Racedata::sInstance->menusScenario.settings.gamemode;
            if (mode == MODE_TIME_TRIAL || mode == MODE_GHOST_RACE || mode == MODE_BATTLE || mode == MODE_PUBLIC_BATTLE || mode == MODE_PRIVATE_BATTLE) variantIdx = 0;
            else variantIdx = RandomizeVariant(id);
        }
        if (variantIdx > track.variantCount) variantIdx = 0;

        u8 slot;
        u8 musicSlot;
        if (variantIdx == 0) {
            slot = track.slot;
            musicSlot = track.musicSlot;
        }
        else {
            const Variant& variant = variants[this->variantsOffs[ConvertTrack_PulsarIdToRealId(id)] + variantIdx - 1];
            slot = variant.slot;
            musicSlot = variant.musicSlot;
        }
        cur.slot = slot;
        cur.musicSlot = musicSlot;
    }


    this->winningCourse = id;
    this->curVariantIdx = variantIdx;
}

void CupsConfig::ToggleCTs(bool enabled) {
    u32 count;
    if (!enabled) {
        if (lastSelectedCup > 7) {
            hasRegs = true;
            selectedCourse = PULSARID_FIRSTREG;
            lastSelectedCup = PULSARCUPID_FIRSTREG; //CT cup -> regs
            lastSelectedCupButtonIdx = 0;
        }
        count = 0;
    }
    else {
        count = definedCTsCupCount;
        hasRegs = regsMode > 0;
    }
    ctsCupCount = count;
}

//The player's own cups as the menus show them; the organizer's can have gaps anywhere. False if there is no track in them
bool CupsConfig::ReadCustomLayout() {
    const u32 placeCount = CustomLayout::GetPlaceCount();
    this->customCupCount = 0;
    this->customCount = 0;
    this->customDifferentCount = 0;
    if(placeCount == 0) return false;
    if(this->customTracks == nullptr) this->customTracks = static_cast<u16*>(System::AllocPermanent(sizeof(u16) * placeCount));
    for(u32 cup = 0; cup < placeCount / 4; ++cup) {
        u16* const places = &this->customTracks[this->customCupCount * 4];
        u32 row = 0;
        for(u32 place = cup * 4; place < cup * 4 + 4; ++place) {
            const u16 track = CustomLayout::GetTrack(place);
            if(track == emptyPlace) continue;
            bool isRepeat = false;
            for(u32 i = 0; i < place && !isRepeat; ++i) isRepeat = CustomLayout::GetTrack(i) == track;
            if(!isRepeat) ++this->customDifferentCount;
            places[row++] = track;
        }
        if(row == 0) continue;
        this->customCount += row;
        ++this->customCupCount;
        for(; row < 4; ++row) places[row] = emptyPlace;
    }
    return this->customCount > 0;
}

u32 CupsConfig::GetLayoutPlaces(u8 layout, const u16*& places) const {
    u32 count = this->alphabeticalCount;
    places = this->alphabeticalTracks;
    switch(layout) {
        case MENUSETTING_LAYOUT_DEFAULT:
            places = this->packTracks;
            return this->packCupCount * 4;
        case MENUSETTING_LAYOUT_RETROS:
            places = this->retroTracks;
            count = this->retroCount;
            break;
        case MENUSETTING_LAYOUT_CTS:
            places = this->ctOnlyTracks;
            count = this->ctOnlyCount;
    }
    return GetLayoutCupCount(count) * 4;
}

//The CT order setting: Alphabetical, the pack's order, Retros Only, CTs Only or Custom; a pack without any of the middle two's tracks, or
//cups of the player's own without any, shows them all, like Alphabetical
void CupsConfig::SetLayout() {
    CupsConfig* self = CupsConfig::sInstance;
    const u8 layout = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_MENU, SETTINGMENU_RADIO_LAYOUT);
    const bool isCustom = layout == MENUSETTING_LAYOUT_CUSTOM && self->ReadCustomLayout();
    self->isAlphabeticalLayout = layout == MENUSETTING_LAYOUT_ALPHABETICAL || layout == MENUSETTING_LAYOUT_RETROS || layout == MENUSETTING_LAYOUT_CTS
        || (layout == MENUSETTING_LAYOUT_CUSTOM && !isCustom);
    self->layoutTracks = self->packTracks;
    self->layoutTrackCount = self->trackCount;
    self->layoutCupCount = self->packCupCount;
    if(self->isAlphabeticalLayout) {
        self->layoutTracks = self->alphabeticalTracks;
        self->layoutTrackCount = self->alphabeticalCount;
        if(layout == MENUSETTING_LAYOUT_RETROS && self->retroCount > 0) {
            self->layoutTracks = self->retroTracks;
            self->layoutTrackCount = self->retroCount;
        }
        else if(layout == MENUSETTING_LAYOUT_CTS && self->ctOnlyCount > 0) {
            self->layoutTracks = self->ctOnlyTracks;
            self->layoutTrackCount = self->ctOnlyCount;
        }
        self->layoutCupCount = GetLayoutCupCount(self->layoutTrackCount);
    }
    else if(isCustom) {
        self->layoutTracks = self->customTracks;
        self->layoutTrackCount = self->customCount;
        self->layoutCupCount = self->customCupCount;
    }
    if(self->layoutCupCount == 0) self->layoutTracks = nullptr; //no CTs

    //a cup the layout doesn't have (Retros Only, CTs Only and Custom can have fewer): its first one
    const PulsarCupId last = self->lastSelectedCup;
    if(!IsRegCup(last) && self->layoutCupCount > 0 && static_cast<u32>(last - PULSARCUPID_FIRSTCT) >= self->layoutCupCount) {
        self->lastSelectedCup = PULSARCUPID_FIRSTCT;
        self->lastSelectedCupButtonIdx = 0;
        self->SetSelected(self->ConvertTrack_PulsarCupToTrack(PULSARCUPID_FIRSTCT, 0));
    }
}
Settings::Hook CTLayout(CupsConfig::SetLayout);

//Retros Only shows the tracks whose name starts with one of these
static const wchar_t* const retroPrefixes[] ={ L"NES", L"SNES", L"GBA", L"N64", L"GCN", L"DS" }; //"DS" doesn't take "3DS" names

static bool IsRetroName(const wchar_t* name) {
    if(name == nullptr) return false;
    //a colour or other escape before the name: 0x1A, then the escape's size in bytes
    while(*name == 0x1A) {
        const u8 size = reinterpret_cast<const u8*>(name)[2];
        if(size < 4 || (size & 1) != 0) return false; //not an escape the game reads either
        name = reinterpret_cast<const wchar_t*>(reinterpret_cast<const u8*>(name) + size);
    }
    for(int i = 0; i < sizeof(retroPrefixes) / sizeof(retroPrefixes[0]); ++i) {
        const wchar_t* prefix = retroPrefixes[i];
        u32 length = 0;
        while(prefix[length] != L'\0' && name[length] == prefix[length]) ++length;
        if(prefix[length] == L'\0') return true;
    }
    return false;
}

//The alphabetical order split by the names the menus show: the retros for Retros Only, the other tracks for CTs Only
void CupsConfig::FindRetros() {
    const u32 count = this->alphabeticalCount;
    if(count == 0) return;
    u16* retros = new u16[count];
    u16* others = new u16[count];
    u32 retroCount = 0;
    u32 otherCount = 0;
    for(int i = 0; i < count; ++i) {
        const u16 track = this->alphabeticalTracks[i];
        if(IsRetroName(UI::GetCustomMsg(UI::BMG_TRACKS + track))) retros[retroCount++] = track;
        else others[otherCount++] = track;
    }
    if(retroCount > 0) {
        this->retroTracks = FillCups(retros, retroCount);
        this->retroCount = retroCount;
    }
    if(otherCount > 0) {
        this->ctOnlyTracks = FillCups(others, otherCount);
        this->ctOnlyCount = otherCount;
    }
    delete[] retros;
    delete[] others;
}

void CupsConfig::GetExpertPath(char* dest, PulsarId id, TTMode mode, u8 variantIdx) const {
    if (this->IsReg(id)) {
        const u32 crc32 = this->GetCRC32(id);
        snprintf(dest, IOS::ipcMaxPath, "/experts/%s_%s.rkg", &crc32, System::ttModeFolders[mode]);
    }
    else if (variantIdx == 0) {
        snprintf(dest, IOS::ipcMaxPath, "/experts/%d_%s.rkg", this->ConvertTrack_PulsarIdToRealId(id), System::ttModeFolders[mode]);
    }
    else {
        snprintf(dest, IOS::ipcMaxPath, "/experts/%d_v%d_%s.rkg", this->ConvertTrack_PulsarIdToRealId(id), variantIdx, System::ttModeFolders[mode]);
    }
}

//the regs first if the pack has them, then the CTs: never an empty place
PulsarId CupsConfig::RandomizeTrack() const {
    Random random;
    const u32 regs = this->HasRegs() * 32;
    const u32 n = random.NextLimited(regs + this->GetCtsTrackCount());
    if (n < regs) return static_cast<PulsarId>(n);
    return static_cast<PulsarId>(this->packTracks[FindPlace(this->packTracks, this->packCupCount * 4, n - regs)] + PULSARID_FIRSTCT);
}

s32 CupsConfig::FindShownPlace(u16 track) const {
    if(this->layoutTracks != nullptr) for(u32 i = 0; i < this->layoutCupCount * 4; ++i) if(this->layoutTracks[i] == track) return i;
    return -1;
}

PulsarId CupsConfig::RandomizeShownPosition() const {
    Random random;
    const u32 regs = this->HasRegs() * 32;
    const u32 n = random.NextLimited(this->GetShownTrackCount());
    if (n < regs) return static_cast<PulsarId>(n);
    return static_cast<PulsarId>(FindPlace(this->layoutTracks, this->layoutCupCount * 4, n - regs) + PULSARID_FIRSTCT);
}

PulsarId CupsConfig::RandomizeShownTrack() const {
    const PulsarId place = this->RandomizeShownPosition();
    return this->ConvertTrack_PulsarCupToTrack(ConvertCup_PulsarTrackToCup(place), place % 4);
}

u32 CupsConfig::GetShownTrackCount() const {
    return this->HasRegs() * 32 + (this->ctsCupCount == 0 ? 0 : this->layoutTrackCount);
}

u32 CupsConfig::GetShownDifferentTrackCount() const {
    const bool isCustom = this->layoutTracks != nullptr && this->layoutTracks == this->customTracks;
    return isCustom && this->ctsCupCount != 0 ? this->HasRegs() * 32 + this->customDifferentCount : this->GetShownTrackCount();
}

/*
PulsarCupId CupsDef::GetNextCupId(PulsarCupId pulsarId, s32 direction) const {
    const u32 idx = ConvertCup_PulsarIdToIdx(pulsarId); //40 -> 8
    const u32 count = this->GetTotalCupCount(); //0xa
    const u32 min = count < 8 ? 8 : 0; //0
    const u32 nextIdx = ((idx + direction + count) % count) + min; //6
    if(this->hasRegs && nextIdx < 8) return static_cast<PulsarCupId>(nextIdx);
    else return
        if(IsRegCup(pulsarId) && nextIdx >= 8) return static_cast<PulsarCupId>(nextIdx + 0x38 + count);
    return ConvertCup_IdxToPulsarId(nextIdx);
}
*/

PulsarCupId CupsConfig::GetNextCupId(PulsarCupId pulsarId, s32 direction) const {
    if (!this->hasRegs && !IsRegCup(pulsarId) && this->layoutCupCount > 0) {
        //CT cups only: round and round them. The formula below is off with 3, 5, 6 or 7 cups, which Custom can have
        const s32 cupCount = this->layoutCupCount;
        s32 cup = (static_cast<s32>(pulsarId - PULSARCUPID_FIRSTCT) + direction) % cupCount;
        if (cup < 0) cup += cupCount;
        return static_cast<PulsarCupId>(cup + PULSARCUPID_FIRSTCT);
    }
    const u32 idx = ConvertCup_PulsarIdToIdx(pulsarId);
    const u32 count = this->GetTotalCupCount();
    const u32 min = count < 8 ? 8 : 0;
    const u32 nextIdx = ((idx + direction + count) % count) + min;
    if (!this->hasRegs && nextIdx < 8) return static_cast<PulsarCupId>(nextIdx + count + 0x38);
    return ConvertCup_IdxToPulsarId(nextIdx);
}

void CupsConfig::SaveSelectedCourse(const PushButton& courseButton) {
    this->selectedCourse = ConvertTrack_PulsarCupToTrack(this->lastSelectedCup, courseButton.buttonId);
    u32 variantIdx = 0;
    if (this->hasPendingVariant) {
        variantIdx = this->pendingVariantIdx;
        this->hasPendingVariant = false;
    }
    this->SetWinning(selectedCourse, variantIdx);
}

void CupsConfig::SetPendingVariant(u8 variantIdx) {
    this->pendingVariantIdx = variantIdx;
    this->hasPendingVariant = true;
}

void CupsConfig::ClearPendingVariant() {
    this->pendingVariantIdx = 0;
    this->hasPendingVariant = false;
}

u8 CupsConfig::GetLastSelectedVariant(PulsarId id) const {
    const u32 trackIdx = static_cast<u32>(id);
    if (trackIdx >= 0x2000 || this->lastVariantIdxByTrack == nullptr) return 0;
    return this->lastVariantIdxByTrack[trackIdx];
}

void CupsConfig::SetLastSelectedVariant(PulsarId id, u8 variantIdx) {
    const u32 trackIdx = static_cast<u32>(id);
    if (trackIdx >= 0x2000 || this->lastVariantIdxByTrack == nullptr) return;
    this->lastVariantIdxByTrack[trackIdx] = variantIdx;
}

static int GetCorrectMusicSlotWrapper() {
    return CupsConfig::sInstance->GetCorrectMusicSlot();
}
kmCall(0x80711fd8, GetCorrectMusicSlotWrapper);
kmCall(0x8071206c, GetCorrectMusicSlotWrapper);

u32 CupsConfig::ConvertCup_PulsarIdToRealId(PulsarCupId pulsarCupId) {
    if (IsRegCup(pulsarCupId)) {
        if ((pulsarCupId & 1) == 0) return pulsarCupId / 2;
        else return (pulsarCupId + 7) / 2;
    }
    else return pulsarCupId - 0x40;
}

u32 CupsConfig::GetCupNumber(PulsarCupId pulsarCupId) const {
    const u32 cup = ConvertCup_PulsarIdToRealId(pulsarCupId);
    if (IsRegCup(pulsarCupId) || this->layoutTracks != this->packTracks || cup >= this->packCupCount) return cup;
    return this->packCups[cup];
}

u32 CupsConfig::ConvertCup_PulsarIdToIdx(PulsarCupId pulsarCupId) {
    u32 idx = pulsarCupId;
    if (!IsRegCup(pulsarCupId)) idx = pulsarCupId - 0x38;
    return idx;
}

PulsarCupId CupsConfig::ConvertCup_IdxToPulsarId(u32 cupIdx) {
    if (!IsRegCup(static_cast<PulsarCupId>(cupIdx))) {
        return static_cast<PulsarCupId>(cupIdx + 0x38);
    }
    else return static_cast<PulsarCupId>(cupIdx);
}

CourseId CupsConfig::ConvertTrack_PulsarIdToRealId(PulsarId pulsarId) {
    if (IsReg(pulsarId)) {
        if (pulsarId < 32) return static_cast<CourseId>(idToCourseId[pulsarId]);
        else return static_cast<CourseId>(pulsarId); //battle
    }
    else return static_cast<CourseId>(pulsarId - 0x100);
}

PulsarId CupsConfig::ConvertTrack_RealIdToPulsarId(CourseId id) {
    if (id < 32) for (int i = 0; i < 32; ++i) if (id == idToCourseId[i]) return static_cast<PulsarId>(i);
    return static_cast<PulsarId>(id);
}

PulsarId CupsConfig::ConvertTrack_IdxToPulsarId(u32 idx) const {
    if (!this->HasRegs()) {
        idx += 0x100;
    }
    else if (idx > 31) idx += 0x100 - 32;
    return static_cast<PulsarId>(idx);
}

/*
bool CupsConfig::IsRegsSituation() {
    const RKNet::Controller* rkNet = RKNet::Controller::sInstance;
    if(rkNet->connectionState == RKNet::CONNECTIONSTATE_SHUTDOWN) return false;
    switch(rkNet->roomType) {
        case(RKNet::ROOMTYPE_VS_REGIONAL):
        case(RKNet::ROOMTYPE_JOINING_REGIONAL): return false;
        case(RKNet::ROOMTYPE_FROOM_HOST):
        case(RKNet::ROOMTYPE_FROOM_NONHOST): return IsBattle();
        default: return true;
    }
}
*/

const u8 CupsConfig::idToCourseId[32] ={
    0x08, 0x01, 0x02, 0x04, //mushroom cup
    0x10, 0x14, 0x19, 0x1A, //shell cup
    0x00, 0x05, 0x06, 0x07, //flower cup   
    0x1B, 0x1F, 0x17, 0x12,
    0x09, 0x0F, 0x0B, 0x03,
    0x15, 0x1E, 0x1D, 0x11,
    0x0E, 0x0A, 0x0C, 0x0D,
    0x18, 0x16, 0x13, 0x1C

};

const u32 CupsConfig::RegsCRC32[] ={
    0x4C430000,      //LC
    0x4D4D4D00,      //MMM
    0x4D470000,      //MG
    0x54460000,      //TF

    0x72504200,      //rPB
    0x72594600,      //rYF
    0x72475600,      //rGV
    0x724D5200,      //rMR

    0x4D430000,      //MC
    0x434D0000,      //CM
    0x444B5300,      //DKS
    0x57474D00,      //WGM

    0x72534C00,      //rSL
    0x53474200,      //SGB
    0x72445300,      //rDS
    0x72575300,      //rWS

    0x44430000,      //DC
    0x4B430000,      //KC
    0x4D540000,      //MT
    0x47560000,      //GV

    0x72444800,      //rDH
    0x42433300,      //BC3
    0x72444B00,      //rDK
    0x724D4300,      //rMC

    0x44445200,      //DDR
    0x4D480000,      //MH
    0x42430000,      //BC
    0x52520000,      //RR

    0x4D433300,      //MC3
    0x72504700,      //rPG
    0x444B4D00,      //DKM
    0x72424300       //rBC
};

}//namespace Pulsar