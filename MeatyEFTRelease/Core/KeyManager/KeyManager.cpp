#include "KeyManager.h"

#include "../../external/imgui/imgui.h"
#include "../../memory/Memory.h"
#include "../../UI/globals.h"
#include "../../UI/menuLayout.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace
{
    constexpr WindowsKey PresetKeys[] =
    {
        WindowsKey::None,
        WindowsKey::Mouse0,
        WindowsKey::Mouse1,
        WindowsKey::Mouse2,
        WindowsKey::Mouse3,
        WindowsKey::Mouse4,
        WindowsKey::LeftControl,
        WindowsKey::LeftAlt,
        WindowsKey::LeftShift,
        WindowsKey::Enter,
        WindowsKey::F10,
        WindowsKey::F11,
        WindowsKey::F12,
    };

    const char* PresetKeyName(WindowsKey key)
    {
        switch (key)
        {
        case WindowsKey::None: return "未绑定";
        case WindowsKey::LeftControl: return "左 Ctrl";
        case WindowsKey::LeftAlt: return "左 Alt";
        case WindowsKey::LeftShift: return "左 Shift";
        case WindowsKey::Mouse0: return "鼠标左键";
        case WindowsKey::Mouse1: return "鼠标右键";
        case WindowsKey::Mouse2: return "鼠标中键";
        case WindowsKey::Mouse3: return "鼠标侧键 1";
        case WindowsKey::Mouse4: return "鼠标侧键 2";
        case WindowsKey::Enter: return "回车";
        case WindowsKey::F10: return "F10";
        case WindowsKey::F11: return "F11";
        case WindowsKey::F12: return "F12";
        default: return nullptr;
        }
    }

    std::string VirtualKeyName(uint32_t virtualKeyCode)
    {
        if (const char* presetName = PresetKeyName(static_cast<WindowsKey>(virtualKeyCode)))
            return presetName;

        switch (virtualKeyCode)
        {
        case VK_RCONTROL: return "右 Ctrl";
        case VK_RMENU: return "右 Alt";
        case VK_RSHIFT: return "右 Shift";
        default:
            break;
        }

        if (virtualKeyCode >= 256)
            return "未知按键";

        const UINT scanCode = MapVirtualKeyA(virtualKeyCode, MAPVK_VK_TO_VSC_EX);
        if (scanCode != 0)
        {
            LONG keyNameData = static_cast<LONG>((scanCode & 0xFFu) << 16);
            if ((scanCode & 0xFF00u) == 0xE000u)
                keyNameData |= 1 << 24;

            char keyName[128]{};
            if (GetKeyNameTextA(
                keyNameData,
                keyName,
                static_cast<int>(sizeof(keyName))) > 0)
            {
                return keyName;
            }
        }

        char fallback[16]{};
        sprintf_s(fallback, "VK 0x%02X", virtualKeyCode);
        return fallback;
    }
}

bool keyManager::DrawKeyBindingRow(WindowsKey& selectedKey, const char* label)
{
    bool changed = false;
    const std::string preview = VirtualKeyName(static_cast<uint32_t>(selectedKey));
    c_keys* keyboard = mem.GetKeyboard();
    const bool captureAvailable =
        memoryGlobals::dmaConnected.load(std::memory_order_acquire) &&
        keyboard &&
        keyboard->IsReady();

    ImGui::PushID(label);

    const float rowStartX = ImGui::GetCursorPosX();
    const float rowWidth = ImGui::GetContentRegionAvail().x;
    const float controlX = menuLayout::ControlColumnX(rowStartX, rowWidth);
    const float customButtonWidth = ImGui::CalcTextSize("自定义").x +
        (ImGui::GetStyle().FramePadding.x * 2.0f);
    const float comboWidth = std::clamp(
        rowWidth - (controlX - rowStartX) - customButtonWidth - 8.0f,
        120.0f,
        220.0f);

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), controlX));
    ImGui::SetNextItemWidth(comboWidth);

    if (ImGui::BeginCombo("##selection", preview.c_str()))
    {
        for (const WindowsKey key : PresetKeys)
        {
            const bool isSelected = selectedKey == key;
            if (ImGui::Selectable(PresetKeyName(key), isSelected))
            {
                selectedKey = key;
                changed = true;
            }

            if (isSelected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    ImGui::SameLine(0.0f, 8.0f);
    ImGui::BeginDisabled(!captureAvailable);
    const bool customClicked = ImGui::Button("自定义");
    ImGui::EndDisabled();

    if (!captureAvailable &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("DMA 或输入管理器未连接");
    }

    if (customClicked)
    {
        keyboard->BeginKeyCapture();
        ImGui::OpenPopup("自定义快捷键##capture");
    }

    if (ImGui::BeginPopupModal(
        "自定义快捷键##capture",
        nullptr,
        ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted("请在主机上按下按键");
        ImGui::TextDisabled("绑定项：%s", label);
        ImGui::Spacing();

        if (captureAvailable)
        {
            ImGui::TextDisabled("等待按下新按键…");
            const uint32_t pressedKey = keyboard->GetFirstPressedKey();
            if (pressedKey != 0)
            {
                selectedKey = static_cast<WindowsKey>(pressedKey);
                changed = true;
                ImGui::CloseCurrentPopup();
            }
        }
        else
        {
            ImGui::TextColored(
                ImVec4(0.94f, 0.36f, 0.36f, 1.0f),
                "DMA 或输入管理器未连接");
        }

        ImGui::Spacing();
        if (ImGui::Button("取消"))
            ImGui::CloseCurrentPopup();

        ImGui::EndPopup();
    }

    ImGui::PopID();
    return changed;
}
