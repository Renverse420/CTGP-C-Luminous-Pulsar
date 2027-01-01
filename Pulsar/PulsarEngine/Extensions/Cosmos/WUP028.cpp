/*
 * This file is part of Cosmos and was taken from https://github.com/Gabriela-Orzechowska/MKW-Cosmos/blob/main/code/System/WUP028.cpp
 * Copyright (c) 2023-2024 Gabriela Orzechowska
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, version 3.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 *
 * This code is based on Alexandra "Chadderz" Chadwick implementation of the module
 * for "BrainSlug".
 *
 * https://github.com/Chadderz121/wup-028-bslug
 *
 * The original license goes as follows:
 *
 *
 *  Copyright (C) 2017, Alex Chadwick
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

#include <core/rvl/OS/OSCache.hpp>
#include <Extensions/Cosmos/WUP028.hpp>
#include <PulsarSystem.hpp>

namespace Cosmos {

WUP028Manager* WUP028Manager::sInstance = nullptr;

void WUP028Manager::OnInit() {
    this->lastDataWrite = OS::GetTime();
    this->isStarted = true;
    s32 ret = IOS::Open("/dev/usb/hid", IOS::MODE_NONE);
    if (ret < 0) {
        this->isWorking = false;
        return;
    }

    this->hidFd = ret;
    s32 ret4 = IOS::IOCtl(this->hidFd, IOS::IOCTL_HID4_GET_VERSION, nullptr, 0, nullptr, 0);

    if (ret4 == 0x40001) {
        this->hidVersion = 4;
        OnInitVer4();
    }
    else {
        this->hidVersion = -1;
        OnInitVer5();
    }
}

void WUP028Manager::CustomPADRead(PAD::Status* status) {
    if (!this->isStarted) return;
    if (this->isWorking && this->isInit) {
        if (OS::TicksToMilliseconds(OS::GetTime() - this->lastDataWrite) > GCN_TIMEOUT_MS) {
            for (int i = 0; i < 4; i++) this->status[i].error = -1;
        }
        for (int i = 0; i < 4; i++) {
            {
                const u32 compareVal = 3;
                if (
                    ut::Abs(status[i].triggerL - this->status[i].triggerL) > compareVal ||
                    ut::Abs(status[i].triggerR - this->status[i].triggerR) > compareVal ||
                    ut::Abs(status[i].stickX - this->status[i].stickX) > compareVal ||
                    ut::Abs(status[i].stickY - this->status[i].stickY) > compareVal ||
                    ut::Abs(status[i].cStickX - this->status[i].cStickX) > compareVal ||
                    ut::Abs(status[i].cStickY - this->status[i].cStickY) > compareVal ||
                    status[i].buttons != this->status[i].buttons) {
                    VI::ResetSIIdle();
                }
            }

            status[i] = this->status[i];
        }
    }
    else PAD::Read(status);
}

void PatchPADRead(PAD::Status* status) {
    WUP028Manager* mgr = WUP028Manager::GetStaticInstance();
    if (mgr) mgr->CustomPADRead(status);
}
kmCall(0x80523910, PatchPADRead);
kmCall(0x805237c4, PatchPADRead);
kmCall(0x80217464, PatchPADRead);
kmCall(0x80007880, PatchPADRead);

static alignas(0x20) u8 InitMsgBuffer[1] = { CMD_INIT, };
static alignas(0x20) u8 PollMsgBuffer[(POLL_SIZE + 0x1f) & ~0x1f];
static alignas(0x20) u8 RumbleMsgBuffer[5]  = { CMD_RUMBLE, };
static alignas(0x20) InterruptMsg4 InitMsg4  = { 0, 0, 0, 0, -1, ENDPOINT_OUT, sizeof(InitMsgBuffer), InitMsgBuffer };
static alignas(0x20) InterruptMsg4 PollMsg4  = { 0, 0, 0, 0, -1, ENDPOINT_IN, POLL_SIZE, PollMsgBuffer };
static alignas(0x20) InterruptMsg4 RumbleMsg4  = { 0, 0, 0, 0, -1, ENDPOINT_OUT, sizeof(RumbleMsgBuffer), RumbleMsgBuffer };

void WUP028Manager::OnReport(const u8* report) {
        if (*report == 0x21) {
            s32 isr = OS::DisableInterrupts();
            for (int i = 0; i < 4; i++) {
                const u8* data = report + (i * 9 + 1);
                u8 status = data[0] >> 4;
                if (status != 1 && status != 2) {
                    this->status[i].error = -1;
                    continue;
                }
                u16 buttonData = ((data[1] >> 0) & 1 ? PAD::PAD_BUTTON_A : 0);
                buttonData |= ((data[1] >> 1) & 1 ? PAD::PAD_BUTTON_B : 0);
                buttonData |= ((data[1] >> 2) & 1 ? PAD::PAD_BUTTON_X : 0);
                buttonData |= ((data[1] >> 3) & 1 ? PAD::PAD_BUTTON_Y : 0);
                buttonData |= ((data[1] >> 4) & 1 ? PAD::PAD_BUTTON_LEFT : 0);
                buttonData |= ((data[1] >> 5) & 1 ? PAD::PAD_BUTTON_RIGHT : 0);
                buttonData |= ((data[1] >> 6) & 1 ? PAD::PAD_BUTTON_DOWN : 0);
                buttonData |= ((data[1] >> 7) & 1 ? PAD::PAD_BUTTON_UP : 0);
                buttonData |= ((data[2] >> 0) & 1 ? PAD::PAD_BUTTON_START : 0);
                buttonData |= ((data[2] >> 1) & 1 ? PAD::PAD_BUTTON_Z : 0);
                buttonData |= (data[7] >= GCN_TRIGGER_THRESHOLD ? PAD::PAD_BUTTON_L : 0);
                buttonData |= (data[8] >= GCN_TRIGGER_THRESHOLD ? PAD::PAD_BUTTON_R : 0);

                PAD::Status& gcn = this->status[i];
                gcn.buttons = buttonData;
                gcn.stickX = data[3] - 128;
                gcn.stickY = data[4] - 128;
                gcn.cStickX = data[5] - 128;
                gcn.cStickY = data[6] - 128;
                gcn.triggerL = data[7];
                gcn.triggerR = data[8];
                gcn.analogA = 0;
                gcn.analogB = 0;
                gcn.error = 0;
            }
            this->lastDataWrite = OS::GetTime();
            OS::RestoreInterrupts(isr);
        }
}

void WUP028Manager::OnUsbPoll(s32 ret) {
    if (ret >= 0) {
        this->isWorking = true;
        OnReport(PollMsgBuffer);
        OS::DCFlushRange(PollMsgBuffer, sizeof(PollMsgBuffer));
        ret = IOS::IOCtlAsync(this->hidFd, IOS::IOCTL_HID4_INTERRUPT_IN,
            &PollMsg4, sizeof(PollMsg4), nullptr, 0,
            WUP028Manager::OnUsbPollCallback, nullptr);
    }
    if (ret) OnError();
}

void WUP028Manager::OnInitVer4() {
    s32 ret = IOS::IOCtlAsync(this->hidFd, IOS::IOCTL_HID4_GET_DEVICE_CHANGE,
        nullptr, 0, &this->deviceChangeSizeBuffer, 0x600,
        WUP028Manager::OnUsbChangeVer4Callback, nullptr);
}

void WUP028Manager::OnUsbChangeVer4(s32 hid) {

    if (hid >= 0) {
        bool found = false;
        for (int i = 0; i < 0x180 && this->deviceChangeSizeBuffer[i] < 0x600; i += this->deviceChangeSizeBuffer[i] / 4) {
            if (this->deviceChangeSizeBuffer[i] == USB_DESCRIPTOR_SIZE &&
                this->deviceChangeSizeBuffer[i + 4] == DEVICE_ID) {
                found = true;
                u32 deviceId = this->deviceChangeSizeBuffer[i + 1];
                if (adapterId != deviceId) {
                    this->adapterId = deviceId;
                    InitMsg4.device = this->adapterId;
                    (void)IOS::IOCtlAsync(this->hidFd, IOS::IOCTL_HID4_INTERRUPT_OUT,
                        &InitMsg4, sizeof(InitMsg4), nullptr, 0,
                        WUP028Manager::OnUsbInitVer4Callback, nullptr);
                }
                break;
            }
            if (!found) {
                this->adapterId = -1U;
                this->isInit = true;
                this->isWorking = false;
            }
            hid = IOS::IOCtlAsync(this->hidFd, IOS::IOCTL_HID4_GET_DEVICE_CHANGE,
                nullptr, 0, this->deviceChangeSizeBuffer, 0x600,
                WUP028Manager::OnUsbChangeVer4Callback, nullptr);
        }
    }
    if (hid) OnError();
}

void WUP028Manager::OnUsbInitVer4(s32 ret) {
    if (ret >= 0) {
        this->isInit = true;
        PollMsg4.device = this->adapterId;
        OS::DCFlushRange(PollMsgBuffer, sizeof(PollMsgBuffer));
        ret = IOS::IOCtlAsync(this->hidFd, IOS::IOCTL_HID4_INTERRUPT_IN,
            &PollMsg4, sizeof(PollMsg4), nullptr, 0,
            WUP028Manager::OnUsbPollCallback, nullptr);
    }
    else OnError();
}

// ---- Version 5
void WUP028Manager::OnInitVer5() {
    this->buffers5 = new (Pulsar::System::sInstance->heap, 0x20) Buffers5;
    if (this->buffers5 == nullptr) return;
    memset(this->buffers5, 0, sizeof(Buffers5));
    Ask5(STEP5_VERSION, IOS::IOCTL_HID5_GET_VERSION, nullptr, 0, this->buffers5->version, sizeof(this->buffers5->version));
}

void WUP028Manager::Ask5(Step5 step, IOS::IOCtlType type, void* in, s32 inSize, void* out, s32 outSize) {
    if (IOS::IOCtlAsync(this->hidFd, type, in, inSize, out, outSize, OnVer5Callback, reinterpret_cast<void*>(this->round5 << 8 | step)) < 0) {
        this->adapterId = -1U;
        this->isWorking = false;
    }
}

// The start command goes out, a report comes in: the number of each kind of buffer says which
void WUP028Manager::AskInterrupt5(Step5 step, IOS::IOCtlvRequest* args, u32* head, u8* data, u32 size) {
    args[0].address = head;  // (again every time: the game's function turns the addresses into IOS's own)
    args[0].size = 0x40;
    args[1].address = data;
    args[1].size = size;
    const bool isOut = step == STEP5_STARTED;
    if (IOS::IOCtlvAsync(this->hidFd, IOS::IOCTL_HID5_INTERRUPT, isOut ? 2 : 1, isOut ? 0 : 1, args, OnVer5Callback, reinterpret_cast<void*>(this->round5 << 8 | step)) < 0) {
        this->adapterId = -1U;
        this->isWorking = false;
    }
}

// Each answer asks for the next thing. Two are always under way in the end: the next report, and the next change of what is plugged in
void WUP028Manager::OnVer5(u32 tag, s32 ret) {
    Buffers5& buffers = *this->buffers5;
    const u32 step = tag & 0xFF;
    if (step > STEP5_ATTACHED && tag >> 8 != (this->round5 & 0xFFFFFF)) return;
    if (ret < 0) {
        this->adapterId = -1U;
        this->isWorking = false;
        return;
    }
    switch (step) {
        case STEP5_VERSION:
            OS::DCInvalidateRange(buffers.version, sizeof(buffers.version));
            if (buffers.version[0] != 0x50001) return;
            this->hidVersion = 5;
            Ask5(STEP5_CHANGED, IOS::IOCTL_HID5_GET_DEVICE_CHANGE, nullptr, 0, this->deviceChangeSizeBuffer, 0x180);
            break;
        case STEP5_CHANGED:
            this->devices5 = ret;
            Ask5(STEP5_ATTACHED, IOS::IOCTL_HID5_ATTACH_FINISH, nullptr, 0, nullptr, 0);
            break;
        case STEP5_ATTACHED: {
            OS::DCInvalidateRange(this->deviceChangeSizeBuffer, 0x180);
            u32 device = -1U;
            for (u32 i = 0; i < this->devices5 && i < 0x180 / 12; ++i) {  // 12 bytes each: its number, what it is, and something else
                if (this->deviceChangeSizeBuffer[i * 3 + 1] == DEVICE_ID) {
                    device = this->deviceChangeSizeBuffer[i * 3];
                    break;
                }
            }
            if (device == -1U) this->isWorking = false;
            if (device != this->adapterId) {
                this->adapterId = device;
                ++this->round5;
                if (device != -1U) {
                    memset(buffers.head, 0, sizeof(buffers.head));
                    buffers.head[0] = device;
                    buffers.head[2] = 1;  // on
                    Ask5(STEP5_RESUMED, IOS::IOCTL_HID5_SET_RESUME, buffers.head, 0x20, nullptr, 0);
                }
            }
            Ask5(STEP5_CHANGED, IOS::IOCTL_HID5_GET_DEVICE_CHANGE, nullptr, 0, this->deviceChangeSizeBuffer, 0x180);
            break;
        }
        case STEP5_RESUMED:
            Ask5(STEP5_PARAMETERS, IOS::IOCTL_HID5_GET_DEVICE_PARAMETERS, buffers.head, 0x20, buffers.head + 8, 0x60);  // (into the rest of both headers: nobody reads it)
            break;
        case STEP5_PARAMETERS:
            memset(buffers.head, 0, sizeof(buffers.head) + sizeof(buffers.pollHead));
            buffers.head[0] = this->adapterId;
            buffers.pollHead[0] = this->adapterId;
            buffers.start[0] = CMD_INIT;
            AskInterrupt5(STEP5_STARTED, buffers.startArgs, buffers.head, buffers.start, 1);
            break;
        case STEP5_STARTED:
            this->isInit = true;
            AskInterrupt5(STEP5_REPORT, buffers.pollArgs, buffers.pollHead, buffers.report, POLL_SIZE);
            break;
        case STEP5_REPORT:
            OS::DCInvalidateRange(buffers.report, sizeof(buffers.report));
            this->isWorking = true;
            OnReport(buffers.report);
            AskInterrupt5(STEP5_REPORT, buffers.pollArgs, buffers.pollHead, buffers.report, POLL_SIZE);
            break;
    }
}

void WUP028Manager::CreateStaticInstance() {
    sInstance = new (Pulsar::System::sInstance->heap, 0x40) WUP028Manager;
    if (sInstance) {
        sInstance->OnInit();
    }
}
static BootHook CreateWUP(WUP028Manager::CreateStaticInstance, 4);
}//namespace Cosmos