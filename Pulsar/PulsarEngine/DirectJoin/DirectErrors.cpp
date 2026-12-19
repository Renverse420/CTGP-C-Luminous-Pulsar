/*
 *   Modified by Optllizer
 *   Based on code by patchzy
 *   Based on original work by Alex Chadwick
 * 
 * Copyright (C) 2026, patchzy
 * Copyright (C) 2026, Optllizer
 * Copyright (C) 2014, Alex Chadwick
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include <DirectJoin/DirectJoin.hpp>
#include <core/rvl/DWC/DWCError.hpp>
#include <core/rvl/OS/OS.hpp>
#include <runtimeWrite.hpp>

namespace Pulsar {
namespace DirectJoin {

// DWC's last error and that error's code. The pack this comes from writes them at their PAL
// addresses (803862a8 and 803862ac), which are other things on the other discs. The game itself
// reaches them from its small data base, r13. How far from it is the same on the PAL, NTSC-U and
// NTSC-J discs, but not on the Korean one (-0x6938 and -0x6934 instead of -0x6958 and -0x6954:
// until 2026-12-19 every network error went to a wrong place there, and the game waited on
// instead of showing it). So it is read from the two instructions that store them in the function
// this replaces (only its first instruction is gone). Pulsar's own code never uses r13 (it is
// built without small data).
kmRuntimeUse(0x800ccc74);  // stw r3, the error (r13)
kmRuntimeUse(0x800ccc78);  // stw r4, its code (r13)
static const u32 DWC_ERROR_FATAL = 9;

static u32 GetStoredAddress(u32 store) {
    register u32 smallData;
    asm(mr smallData, r13;);
    return smallData + *reinterpret_cast<const s16*>(store + 2);
}

static void DirectSetError(DWC::Error error, s32 errorCode) {
    volatile u32* const DWC_LAST_ERROR = reinterpret_cast<volatile u32*>(GetStoredAddress(kmRuntimeAddr(0x800ccc74)));
    volatile s32* const DWC_ERROR_CODE = reinterpret_cast<volatile s32*>(GetStoredAddress(kmRuntimeAddr(0x800ccc78)));

    OS::Report("DJ-DBG: [DirectSetError] Error: %d, Code: %d, IsActive: %d\n", error, errorCode, Mgr::IsActive());
    
    if (Mgr::IsActive()) {
        // Let's log if we are filtering an error
        if (error != DWC::DWC_ERROR_DISCONNECTED && error != DWC::DWC_ERROR_FATAL) {
            OS::Report("DJ-DBG: [DirectSetError] Suppressed benign error.\n");
            return; 
        }
    }
    
    if (*DWC_LAST_ERROR == DWC_ERROR_FATAL) return;
    *DWC_LAST_ERROR = static_cast<u32>(error);
    *DWC_ERROR_CODE = errorCode;
}
kmBranch(0x800ccc68, DirectSetError);

// Not in the pack this comes from. A "fatal" DWC error outlives its session: DWC_ClearError (PAL
// 800ccc38), which DWC_InitFriendsMatch calls at the start of every session, leaves it in place,
// so every later login fails with it until the game is restarted. A Direct Join session can end
// with one: CleanupOnExit closes the game socket under GT2 and leaves fd 0 in its place, and
// GT2's socket error callback (PAL 800d3f84) sets DWC_ERROR_FATAL, -97003, when DWC's own
// shutdown (800d0fec) then uses the socket. Network::SetOnlineMode clears it, with the network
// down, before the next session after a Direct Join one.
void ClearDWCError() {
    volatile u32* const DWC_LAST_ERROR = reinterpret_cast<volatile u32*>(GetStoredAddress(kmRuntimeAddr(0x800ccc74)));
    volatile s32* const DWC_ERROR_CODE = reinterpret_cast<volatile s32*>(GetStoredAddress(kmRuntimeAddr(0x800ccc78)));
    if (*DWC_LAST_ERROR != 0) OS::Report("DJ: clearing DWC error %d (%d) left by the last session\n", *DWC_LAST_ERROR, *DWC_ERROR_CODE);
    *DWC_LAST_ERROR = 0;
    *DWC_ERROR_CODE = 0;
}

}  // namespace DirectJoin
}  // namespace Pulsar