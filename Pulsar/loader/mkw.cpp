#include <kamekLoader.hpp>
#include <core/rvl/OS/OSBootInfo.hpp>

static void loadIntoMKW();

LoaderParams paramsPAL = {
    (OSReport_t)0x801A25D0,
    (OSFatal_t)0x801A4EC4,
    (DVDConvertPathToEntrynum_t)0x8015DF4C,
    (DVDFastOpen_t)0x8015E254,
    (DVDReadPrio_t)0x8015E834,
    (DVDClose_t)0x8015E568,
    (sprintf_t)0x80011A2C,
    (RKSystem*)0x802A4080,
    (NETSHA1Init_t)0x801D24F4,
    (NETSHA1Update_t)0x801D2544,
    (NETSHA1GetDigest_t)0x801D25F8,
    (void*)0x801938FC,
    (IOSClose_t)0x80193AD8,
    (IOSRead_t)0x80193C80,
    (IOSWrite_t)0x80193E88,
    (IOSSeek_t)0x80194070,
    PAL,
    0x80510238};
LoaderParams paramsNTSC_U = {
    (OSReport_t)0x801A2530,
    (OSFatal_t)0x801A4E24,
    (DVDConvertPathToEntrynum_t)0x8015DEAC,
    (DVDFastOpen_t)0x8015E1B4,
    (DVDReadPrio_t)0x8015E794,
    (DVDClose_t)0x8015E4C8,
    (sprintf_t)0x80010ECC,
    (RKSystem*)0x8029fd00,
    (NETSHA1Init_t)0x801D2454,
    (NETSHA1Update_t)0x801D24A4,
    (NETSHA1GetDigest_t)0x801D2558,
    (void*)0x8019385C,
    (IOSClose_t)0x80193A38,
    (IOSRead_t)0x80193BE0,
    (IOSWrite_t)0x80193DE8,
    (IOSSeek_t)0x80193FD0,
    NTSC_U,
    0x8050bf50,

};
LoaderParams paramsNTSC_J = {
    (OSReport_t)0x801A24F0,
    (OSFatal_t)0x801A4DE4,
    (DVDConvertPathToEntrynum_t)0x8015DE6C,
    (DVDFastOpen_t)0x8015E174,
    (DVDReadPrio_t)0x8015E754,
    (DVDClose_t)0x8015E488,
    (sprintf_t)0x80011950,
    (RKSystem*)0x802a3a00,
    (NETSHA1Init_t)0x801D2414,
    (NETSHA1Update_t)0x801D2464,
    (NETSHA1GetDigest_t)0x801D2518,
    (void*)0x8019381C,
    (IOSClose_t)0x801939F8,
    (IOSRead_t)0x80193BA0,
    (IOSWrite_t)0x80193DA8,
    (IOSSeek_t)0x80193F90,
    NTSC_J,
    0x8050fc50,
};
LoaderParams paramsNTSC_K = {
    (OSReport_t)0x801A292C,
    (OSFatal_t)0x801A5220,
    (DVDConvertPathToEntrynum_t)0x8015DFC4,
    (DVDFastOpen_t)0x8015E2CC,
    (DVDReadPrio_t)0x8015E8AC,
    (DVDClose_t)0x8015E5E0,
    (sprintf_t)0x80011A94,
    (RKSystem*)0x80292080,
    (NETSHA1Init_t)0x801D2850,
    (NETSHA1Update_t)0x801D28A0,
    (NETSHA1GetDigest_t)0x801D2954,
    (void*)0x80193C58,
    (IOSClose_t)0x80193E34,
    (IOSRead_t)0x80193FDC,
    (IOSWrite_t)0x801941E4,
    (IOSSeek_t)0x801943CC,
    NTSC_K,
    0x804fe2f0};

static void LoadIntoMKW() {
    const u8 regionMem = *(u8*)(0x80000003);

    LoaderParams* params = nullptr;
    switch (regionMem) {
        case 'P':
            params = &paramsPAL;
            break;
        case 'E':
            params = &paramsNTSC_U;
            break;
        case 'J':
            params = &paramsNTSC_J;
            break;
        case 'K':
            params = &paramsNTSC_K;
            break;
        default:
            // If we don't have a valid region, draw the color red and hang the game
            // Dolphin currently ignores this register
            unsigned int* HW_VISOLID = (unsigned int*)0xcd000024;
            *HW_VISOLID = 0x5aef5101;
            for (;;) {
                continue;
            }
    }

    LoadKamekBinaryFromDisc(params);
}
