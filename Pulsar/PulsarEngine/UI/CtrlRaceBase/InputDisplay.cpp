/*
Copyright 2021-2023 Pablo Stebler

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */
#include <UI/CtrlRaceBase/InputDisplay.hpp>
#include <core/nw4r/lyt/Material.hpp>

namespace Pulsar {
namespace UI {

//Input Display by MKW-SP Team ported by Rambo
//Taken from https://github.com/mkw-sp/mkw-sp/blob/main/payload/game/ui/ctrl/CtrlRaceInputDisplay.cc
const s8 CtrlRaceInputViewer::DPAD_HOLD_FOR_N_FRAMES = 10;
CtrlRaceInputViewer* CtrlRaceInputViewer::sFirstPlayerViewer = nullptr;

//alpha above which a texel counts as drawn
static const u8 INK_ALPHA = 16;

//part of a picture pane's width that its texture draws on, as fractions of the width, since textures can have transparent columns;
//the whole width when the texture isn't IA8, the only format read here and the one the input display's textures use
static void GetInkSpan(const nw4r::lyt::Pane& pane, float& inkLeft, float& inkRight) {
    inkLeft = 0.0f;
    inkRight = 1.0f;
    nw4r::lyt::Material* material = pane.material;
    if (material == nullptr || material->GXMemNum.texMap == 0) return;
    const nw4r::lyt::TexMap& tex = material->GetTexMapAry()[0];
    if (tex.bits.textureFormat != GX::GX_TF_IA8 || tex.image == nullptr || tex.width == 0) return;

    //IA8: tiles of 4x4 texels, 2 bytes per texel with the alpha first
    const u8* texels = static_cast<const u8*>(tex.image);
    const u32 tilesPerRow = (tex.width + 3) / 4;
    u32 first = tex.width;
    u32 last = 0;
    for (u32 y = 0; y < tex.height; ++y) {
        for (u32 x = 0; x < tex.width; ++x) {
            const u8 alpha = texels[((y / 4) * tilesPerRow + x / 4) * 32 + ((y % 4) * 4 + x % 4) * 2];
            if (alpha <= INK_ALPHA) continue;
            if (x < first) first = x;
            if (x > last) last = x;
        }
    }
    if (first > last) return; //nothing drawn
    inkLeft = static_cast<float>(first) / tex.width;
    inkRight = static_cast<float>(last + 1) / tex.width;
}

bool CtrlRaceInputViewer::GetScreenSpan(float& left, float& right) const {
    //what shows when nothing is pressed (the pressed states take the same spots); the brake drift button only shows in 200cc
    static const char* const panes[] = { "DpadOff", "StickBackdrop", "AccelOff", "TriggerLOff", "TriggerROff", "TriggerBDOff" };
    const u32 paneCount = System::sInstance->IsContext(PULSAR_200) ? 6 : 5;

    bool found = false;
    for (u32 i = 0; i < paneCount; ++i) {
        const nw4r::lyt::Pane* pane = this->layout.GetPaneByName(panes[i]);
        if (pane == nullptr || pane->size.x <= 0.0f) continue;

        //the drawn part of the pane in its parent's coordinates (origin % 3: 0 left, 1 center, 2 right)
        float inkLeft, inkRight;
        GetInkSpan(*pane, inkLeft, inkRight);
        const float width = pane->size.x * pane->scale.x;
        const float boxLeft = pane->trans.x - width * static_cast<float>(pane->origin % 3) / 2.0f;
        float l = boxLeft + width * inkLeft;
        float r = boxLeft + width * inkRight;

        //up through the panes under the root pane; CtrlRaceBase takes race_null over and moves it itself to slide the HUD in and out,
        //always keeping its x at 0, so the position the brlyt gives it never applies
        for (const nw4r::lyt::Pane* p = pane->parent; p != nullptr && p->parent != nullptr; p = p->parent) {
            const float x = strcmp(p->name, "race_null") == 0 ? 0.0f : p->trans.x;
            l = x + l * p->scale.x;
            r = x + r * p->scale.x;
        }
        if (l > r) {
            const float swap = l;
            l = r;
            r = swap;
        }
        if (!found || l < left) left = l;
        if (!found || r > right) right = r;
        found = true;
    }
    if (!found) return false;

    //then the control's placement, from its brctr variant (4:3 or 16:9 set), which is set when the control is loaded
    const PositionAndScale& placement = this->positionAndscale[1];
    left = placement.position.x + left * placement.scale.x;
    right = placement.position.x + right * placement.scale.x;
    if (left > right) {
        const float swap = left;
        left = right;
        right = swap;
    }
    return true;
}
void CtrlRaceInputViewer::Init() {
    char name[32];
    bool isBrakedriftToggled = System::sInstance->IsContext(PULSAR_200);
    RacedataScenario& raceScenario = Racedata::sInstance->racesScenario;
    
    for (int i = 0; i < (int)DpadState_Count; ++i) {
        DpadState state = static_cast<DpadState>(i);
        const char* stateName = CtrlRaceInputViewer::DpadStateToName(state);
        
        snprintf(name, 32, "Dpad%.*s", strlen(stateName), stateName);
        nw4r::lyt::Pane* pane = this->layout.GetPaneByName(name);
        this->SetPaneVisibility(name, state == DpadState_Off);
        this->m_dpadPanes[i] = pane;
        
        this->HudSlotColorEnable(name, true);
    }
    
    for (int i = 0; i < (int)AccelState_Count; ++i) {
        AccelState state = static_cast<AccelState>(i);
        const char* stateName = CtrlRaceInputViewer::AccelStateToName(state);
        
        snprintf(name, 32, "Accel%.*s", strlen(stateName), stateName);
        nw4r::lyt::Pane* pane = this->layout.GetPaneByName(name);
        this->SetPaneVisibility(name, state == AccelState_Off);
        if (isBrakedriftToggled) {
            pane->trans.x += pane->scale.x * 15.0f;
            pane->trans.y += pane->scale.z * 15.0f;
        }
        this->m_accelPanes[i] = pane;
        
        this->HudSlotColorEnable(name, true);
    }
    
    for (int i = 0; i < (int)Trigger_Count; ++i) {
        Trigger trigger = static_cast<Trigger>(i);
        const char* triggerName = CtrlRaceInputViewer::TriggerToName(trigger);
        
        for (int j = 0; j < (int)TriggerState_Count; ++j) {
            TriggerState state = static_cast<TriggerState>(j);
            const char* stateName = CtrlRaceInputViewer::TriggerStateToName(state);
            
            snprintf(name, 32, "Trigger%.*s%.*s", strlen(triggerName), triggerName, strlen(stateName), stateName);
            nw4r::lyt::Pane* pane = this->layout.GetPaneByName(name);
            this->SetPaneVisibility(name, state == TriggerState_Off);
            if (!isBrakedriftToggled && trigger == Trigger_BD) {
                this->SetPaneVisibility(name, false);
            }
            this->m_triggerPanes[i][j] = pane;
            
            this->HudSlotColorEnable(name, true);
        }
    }
    
    this->m_stickPane = this->layout.GetPaneByName("Stick");
    this->m_stickOrigin = this->m_stickPane->trans;
    this->m_playerId = this->GetPlayerId();
    this->HudSlotColorEnable("Stick", true);
    this->HudSlotColorEnable("StickBackdrop", true);

    LayoutUIControl::Init();
}

void CtrlRaceInputViewer::OnUpdate() {
    this->UpdatePausePosition();
    u8 playerId = this->GetPlayerId();
    if (playerId != m_playerId) {
        m_dpadTimer = 0;
        m_playerId = playerId;
    }
    RacedataScenario& raceScenario = Racedata::sInstance->racesScenario;
    if (playerId < raceScenario.playerCount) {
        RaceinfoPlayer* player = Raceinfo::sInstance->players[playerId];
        if (player) {
            Input::State* input = &player->realControllerHolder->inputStates[0];
            DpadState dpadState = (DpadState)input->motionControlFlick;
            Vec2 stick = input->stick;
            // Check mirror mode
            if (raceScenario.settings.modeFlags & 1) {
                stick.x = -stick.x;
                if (input->motionControlFlick == DpadState_Left) {
                    dpadState = DpadState_Right;
                } else if (input->motionControlFlick == DpadState_Right) {
                    dpadState = DpadState_Left;
                }
            }
            
            bool accel = input->buttonActions & 0x1;
            bool L = input->buttonActions & 0x4;
            bool R = (input->buttonActions & 0x8) || (input->buttonActions & 0x2);
            setDpad(dpadState);
            setAccel(accel ? AccelState_Pressed : AccelState_Off);
            setTrigger(Trigger_L, L ? TriggerState_Pressed : TriggerState_Off);
            setTrigger(Trigger_R, R ? TriggerState_Pressed : TriggerState_Off);
            setStick(stick);
            bool isBrakedriftToggled = System::sInstance->IsContext(PULSAR_200);
            if (isBrakedriftToggled) {
                bool BD = input->buttonActions & 0x2;
                setTrigger(Trigger_BD, BD ? TriggerState_Pressed : TriggerState_Off);
            }
        }
    }
}
u32 CtrlRaceInputViewer::Count() {
    sFirstPlayerViewer = nullptr; //a new race HUD is being built; Load sets it again if this one has an input display
    if(Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_RADIO_INPUT) == MENUSETTING_INPUT_DISABLED)
        return 0;
    else if(Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_RADIO_INPUT) == MENUSETTING_INPUT_ENABLED || 
    Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_RADIO_INPUT) == MENUSETTING_INPUT_FORCED) {
        // Declare and initialize scenario here
        const RacedataScenario& scenario = Racedata::sInstance->racesScenario;
        u32 localPlayerCount = scenario.localPlayerCount;
        const SectionId sectionId = SectionMgr::sInstance->curSection->sectionId;
        if(sectionId >= SECTION_WATCH_GHOST_FROM_CHANNEL && sectionId <= SECTION_WATCH_GHOST_FROM_MENU) 
            localPlayerCount += 1;
        if(localPlayerCount == 0 && (scenario.settings.gametype & GAMETYPE_ONLINE_SPECTATOR)) 
            localPlayerCount = 1;
        return localPlayerCount;
    }
    return 0; 
}
void CtrlRaceInputViewer::Create(Page& page, u32 index, u32 count) {
    u8 variantId = (count == 3) ? 4 : count;
    for(int i = 0; i < count; ++i) {
        CtrlRaceInputViewer* inputViewer = new CtrlRaceInputViewer;
        page.AddControl(index + i, *inputViewer, 0);
        char variant[0x20];
        int pos = i;
        snprintf(variant, 0x20, "InputDisplay_%u_%u", variantId, pos);
        inputViewer->Load(variant, i);
    }
}
static CustomCtrlBuilder INPUTVIEWER(CtrlRaceInputViewer::Count, CtrlRaceInputViewer::Create);
void CtrlRaceInputViewer::Load(const char* variant, u8 id) {
    this->hudSlotId = id;
    if (id == 0) sFirstPlayerViewer = this;
    ControlLoader loader(this);
    const char* groups[] = { nullptr, nullptr };

    const SectionId sectionId = SectionMgr::sInstance->curSection->sectionId;
    const ControllerType controllerType = SectionMgr::sInstance->pad.padInfos[0].controllerHolder->curController->GetType();
    const int inputSetting = Settings::Mgr::Get().GetSettingValue(Settings::SETTINGSTYPE_RACE, SETTINGRACE_RADIO_INPUT);
    const bool isGhostRace = (sectionId >= SECTION_WATCH_GHOST_FROM_CHANNEL && sectionId <= SECTION_WATCH_GHOST_FROM_MENU);

    if (inputSetting == MENUSETTING_INPUT_FORCED || isGhostRace) {
        loader.Load(UI::raceFolder, "PULInputViewer", variant, groups);
        return;
    }

    if (controllerType == NUNCHUCK && inputSetting == MENUSETTING_INPUT_ENABLED && !isGhostRace) {
        loader.Load(UI::raceFolder, "PULInputViewerNunchuck", variant, groups);
        return;
    }

    if (controllerType == WHEEL || controllerType == CLASSIC || controllerType == GCN) {
        loader.Load(UI::raceFolder, "PULInputViewer", variant, groups);
    }

        loader.Load(UI::raceFolder, "PULInputViewer", variant, groups);
}
void CtrlRaceInputViewer::setDpad(DpadState state) {
    if (state == m_dpadState) {
        return;
    }
    // Only hold for off press
    if (state == DpadState_Off && m_dpadTimer != 0 && --m_dpadTimer) {
        return;
    }
    m_dpadPanes[static_cast<u32>(m_dpadState)]->flag &= ~1;
    m_dpadPanes[static_cast<u32>(state)]->flag |= 1;
    m_dpadState = state;
    m_dpadTimer = DPAD_HOLD_FOR_N_FRAMES;
}
void CtrlRaceInputViewer::setAccel(AccelState state) {
    if (state == m_accelState) {
        return;
    }
    m_accelPanes[static_cast<u32>(m_accelState)]->flag &= ~1;
    m_accelPanes[static_cast<u32>(state)]->flag |= 1;
    m_accelState = state;
}
void CtrlRaceInputViewer::setTrigger(Trigger trigger, TriggerState state) {
    u32 t = static_cast<u32>(trigger);
    if (state == m_triggerStates[t]) {
        return;
    }
    m_triggerPanes[t][static_cast<u32>(m_triggerStates[t])]->flag &= ~1;
    m_triggerPanes[t][static_cast<u32>(state)]->flag |= 1;
    m_triggerStates[t] = state;
}
void CtrlRaceInputViewer::setStick(Vec2 state) {
    if (state.x == m_stickState.x && state.z == m_stickState.z) {
        return;
    }
    // Map range [-1, 1] -> [-width * 5 / 19, width * 5 / 19]
    f32 scale = 5.0f / 19.0f;
    m_stickPane->trans.x =
            m_stickOrigin.x + scale * state.x * m_stickPane->scale.x * m_stickPane->size.x;
    m_stickPane->trans.y =
            m_stickOrigin.y + scale * state.z * m_stickPane->scale.z * m_stickPane->size.z;
    m_stickState = state;
}
}//namespace UI
}//namespace Pulsar