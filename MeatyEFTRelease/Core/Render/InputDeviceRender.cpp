#include "../InputDevice.h"
#include "../Makcu/Makcu.h"
#include "../Ferrum/Ferrum.h"
#include "../../UI/menuLayout.h"
#include "../../UI/render.h"
#include "../../external/imgui/imgui.h"
#include "../../Tarkov/Features/Aim/ReadOnlyAim.h"
#include "../../Tarkov/Features/Aim/FireportTracker.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
    void ShowSettingsTooltip(const char* text)
    {
        if (!ImGui::IsItemHovered())
            return;

        ImGui::BeginTooltip();
        ImGui::TextUnformatted(text);
        ImGui::EndTooltip();
    }

    std::string ToUpperAscii(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) { return static_cast<char>(std::toupper(character)); });
        return value;
    }

    std::string NormalizeComPort(std::string value)
    {
        const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char character) { return std::isspace(character) != 0; });
        if (first == value.end())
            return {};

        const auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char character) { return std::isspace(character) != 0; }).base();
        value.assign(first, last);
        value = ToUpperAscii(value);

        if (value.size() < 4 || value.rfind("COM", 0) != 0 ||
            !std::all_of(value.begin() + 3, value.end(), [](unsigned char character) { return std::isdigit(character) != 0; }))
        {
            return {};
        }
        return value;
    }

    void CopyStringToFixedBuffer(char* destination, std::size_t destinationSize, const std::string& source)
    {
        if (!destination || destinationSize == 0)
            return;

        const std::size_t copyCount = std::min(destinationSize - 1, source.size());
        std::memcpy(destination, source.data(), copyCount);
        destination[copyCount] = '\0';
    }

    std::string BuildPortLabel(const MakcuSerialPort& port)
    {
        std::string label = port.portName;
        if (!port.friendlyName.empty())
            label += "  -  " + port.friendlyName;
        if (port.isMakcuCandidate)
            label += "  [MAKCU candidate]";
        return label;
    }

    std::string BuildPortLabel(const FerrumSerialPort& port)
    {
        std::string label = port.portName;
        if (!port.friendlyName.empty())
            label += "  -  " + port.friendlyName;
        if (port.isFerrumCandidate)
            label += "  [Ferrum candidate]";
        return label;
    }

    template <typename Port>
    std::string GetSelectedPortPreview(const std::vector<Port>& ports, const char* configuredPort)
    {
        const std::string normalizedPort = NormalizeComPort(configuredPort ? configuredPort : "");
        for (const Port& port : ports)
        {
            if (port.portName == normalizedPort)
                return BuildPortLabel(port);
        }

        return normalizedPort.empty() ? "请选择 COM 端口" : normalizedPort + "  -  已保存的选择";
    }

    const char* BoneToString(boneListIndexes key) {
        switch (key) {
        case boneListIndexes::Head: return "头部";
        case boneListIndexes::Pelvis: return "骨盆";
        case boneListIndexes::Neck: return "颈部";
        case boneListIndexes::Spine: return "脊柱";
        case boneListIndexes::LForearm: return "左前臂";
        case boneListIndexes::LPalm: return "左手掌";
        case boneListIndexes::RForearm: return "右前臂";
        case boneListIndexes::RPalm: return "右手掌";
        case boneListIndexes::LThigh: return "左大腿";
        case boneListIndexes::LFoot: return "左脚";
        case boneListIndexes::RThigh: return "右大腿";
        case boneListIndexes::RFoot: return "右脚";
        default: return "未知";
        }
    }

    void DrawTargetDebugBlock(const char* title, const std::optional<TargetResult>& target)
    {
        ImGui::SeparatorText(title);

        if (!target.has_value())
        {
            ImGui::TextDisabled("没有有效目标");
            return;
        }

        const glm::vec2 aimRef = readOnlyAim.resolveAimReference().pos;

        const float errorX = target->screenPos.x - aimRef.x;
        const float errorY = target->screenPos.y - aimRef.y;

        ImGui::Text(
            "实例：0x%llX",
            static_cast<unsigned long long>(target->player.instance)
        );

        ImGui::Text(
            "目标类型：%s",
            target->player.isAi ? "AI" : "PMC / 玩家"
        );

        ImGui::Text(
            "所选骨骼：%s（%d）",
            BoneToString(target->selectedBone),
            static_cast<int>(target->selectedBone)
        );

        ImGui::Text(
            "骨骼世界坐标：%.2f, %.2f, %.2f",
            target->boneWorldPos.x,
            target->boneWorldPos.y,
            target->boneWorldPos.z
        );

        ImGui::Text(
            "骨骼屏幕坐标：%.1f, %.1f",
            target->screenPos.x,
            target->screenPos.y
        );

        ImGui::Text(
            "屏幕误差：X %.1f | Y %.1f 像素",
            errorX,
            errorY
        );

        ImGui::Text(
            "屏幕距离：%.1f 像素",
            std::sqrt(target->screenDistanceSq)
        );

        ImGui::Text(
            "世界距离：%.1f 米",
            std::sqrt(target->worldDistanceSq)
        );
    }

    constexpr std::array<boneListIndexes, 12> kSelectableAimBones =
    {
        boneListIndexes::Pelvis,
        boneListIndexes::Head,
        boneListIndexes::Neck,
        boneListIndexes::Spine,
        boneListIndexes::LForearm,
        boneListIndexes::LPalm,
        boneListIndexes::RForearm,
        boneListIndexes::RPalm,
        boneListIndexes::LThigh,
        boneListIndexes::LFoot,
        boneListIndexes::RThigh,
        boneListIndexes::RFoot
    };

    bool ShowBoneSelectionBox(boneListIndexes& bone, const char* label)
    {
        const auto currentIt = std::find(
            kSelectableAimBones.begin(),
            kSelectableAimBones.end(),
            bone);
        const int currentIndex = currentIt == kSelectableAimBones.end()
            ? 0
            : static_cast<int>(std::distance(kSelectableAimBones.begin(), currentIt));

        if (!ImGui::BeginCombo(label, BoneToString(kSelectableAimBones[currentIndex])))
            return false;

        bool changed = false;
        for (int i = 0; i < static_cast<int>(kSelectableAimBones.size()); ++i)
        {
            const bool selected = i == currentIndex;
            if (ImGui::Selectable(BoneToString(kSelectableAimBones[i]), selected))
            {
                bone = kSelectableAimBones[i];
                changed = true;
            }

            if (selected)
                ImGui::SetItemDefaultFocus();
        }

        ImGui::EndCombo();
        return changed;
    }

}

void RenderInputDeviceWindow(bool* pOpen, float backgroundAlpha, const std::function<void()>& onConfigChanged)
{
    enum class InputDevicePage : int { Connection, Aim, Diagnostics };
    static InputDevicePage activePage = InputDevicePage::Connection;
    static InputDeviceType selectedDevice = InputDeviceType::Makcu;

    if (!pOpen || !*pOpen)
        return;

    const ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoCollapse | menuLayout::WidgetMovementFlags(globals::inputDeviceWindow);

    static bool portsScanned = false;
    static std::vector<MakcuSerialPort> serialPorts;
    static std::vector<FerrumSerialPort> ferrumSerialPorts;

    if (!portsScanned)
    {
        serialPorts = MakcuController::EnumerateSerialPorts();
        ferrumSerialPorts = FerrumController::EnumerateSerialPorts();
        portsScanned = true;
    }

    const InputDeviceType connectedDevice = inputDevice.GetConnectedType();
    if (connectedDevice != InputDeviceType::None)
        selectedDevice = connectedDevice;
    else if (ferrumConfig.connectOnStartup && !makcuConfig.connectOnStartup)
        selectedDevice = InputDeviceType::Ferrum;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    menuLayout::PrepareRightToolbarWindow(globals::inputDeviceWindow, "MAKCU / FERRUM", ImVec2(680.0f, 640.0f), backgroundAlpha);
    ImGui::SetNextWindowSize(ImVec2(680.0f, 640.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(540.0f, 450.0f),
        ImVec2(viewport->Size.x - 40.0f, viewport->Size.y - 40.0f)
    );

    if (!ImGui::Begin("MAKCU / FERRUM", pOpen, windowFlags))
    {
        ImGui::End();
        return;
    }

    if (menuLayout::RenderWidgetTitleBarControls(globals::inputDeviceWindow) && onConfigChanged)
        onConfigChanged();

    ImGui::BeginChild("##inputDeviceNavigation", ImVec2(0.0f, 42.0f), false);
    const auto nav = [&](const char* icon, const char* label, InputDevicePage page)
    {
        if (menuLayout::TopTabButton(icon, label, activePage == page))
            activePage = page;
        ImGui::SameLine();
    };
    nav(ICON_FA_PLUG, "连接", InputDevicePage::Connection);
    nav(ICON_FA_CROSSHAIRS, "瞄准", InputDevicePage::Aim);
    nav(ICON_FA_BUG, "诊断", InputDevicePage::Diagnostics);
    ImGui::EndChild();
    ImGui::BeginChild("##inputDeviceContent", ImVec2(0.0f, 0.0f), false);
    menuLayout::PushContentInset();

        // Connection
        if (activePage == InputDevicePage::Connection)
        {
            bool configChanged = false;

            ImGui::SeparatorText("设备");
            constexpr float deviceButtonWidth = 190.0f;
            constexpr float deviceButtonGap = 16.0f;
            const float selectorWidth = (deviceButtonWidth * 2.0f) + deviceButtonGap;
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (ImGui::GetContentRegionAvail().x - selectorWidth) * 0.5f));

            const auto deviceButton = [&](const char* label, InputDeviceType device)
            {
                const bool selected = selectedDevice == device;
                const bool lockedByConnection = connectedDevice != InputDeviceType::None && connectedDevice != device;
                ImGui::BeginDisabled(lockedByConnection);
                if (selected)
                {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.12f, 0.14f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.65f, 0.16f, 0.18f, 1.0f));
                }
                if (ImGui::Button(label, ImVec2(deviceButtonWidth, 42.0f)) && !lockedByConnection)
                    selectedDevice = device;
                if (selected)
                    ImGui::PopStyleColor(2);
                ImGui::EndDisabled();
            };

            deviceButton("MAKCU", InputDeviceType::Makcu);
            ImGui::SameLine(0.0f, deviceButtonGap);
            deviceButton("FERRUM", InputDeviceType::Ferrum);

            if (connectedDevice != InputDeviceType::None)
                ImGui::TextDisabled("%s 已连接。选择其他设备前请先断开当前连接。", inputDevice.GetConnectedName());

            ImGui::Spacing();

            if (selectedDevice == InputDeviceType::Makcu)
            {

            ImGui::SeparatorText("串口");

            const std::string selectedPreview =
                GetSelectedPortPreview(
                    serialPorts,
                    makcuConfig.comPort
                );

            const std::string selectedPort = NormalizeComPort(makcuConfig.comPort);

            const bool hasSelectedPort = !selectedPort.empty();

            ImGui::SetNextItemWidth(310.0f);

            if (ImGui::BeginCombo(
                "COM 端口",
                selectedPreview.c_str()
            ))
            {
                for (const MakcuSerialPort& port : serialPorts)
                {
                    const bool selected = port.portName == selectedPort;

                    const std::string label = BuildPortLabel(port);

                    if (ImGui::Selectable(label.c_str(), selected))
                    {
                        CopyStringToFixedBuffer(
                            makcuConfig.comPort,
                            IM_ARRAYSIZE(makcuConfig.comPort),
                            port.portName
                        );

                        configChanged = true;
                    }

                    if (selected)
                        ImGui::SetItemDefaultFocus();
                }

                ImGui::EndCombo();
            }

            ImGui::Spacing();

            if (ImGui::Button("扫描端口"))
            {
                serialPorts = MakcuController::EnumerateSerialPorts();
            }

            if (serialPorts.empty())
            {
                ImGui::TextDisabled(
                    "未发现可用的串口。"
                );
            }
            else
            {
                const std::size_t makcuCandidates =
                    static_cast<std::size_t>(
                        std::count_if(
                            serialPorts.begin(),
                            serialPorts.end(),
                            [](const MakcuSerialPort& port)
                            {
                                return port.isMakcuCandidate;
                            }
                        )
                        );

                if (makcuCandidates > 0)
                {
                    ImGui::TextColored(
                        ImVec4(0.20f, 1.00f, 0.20f, 1.00f),
                        "发现 %zu 个 MAKCU USB 串口设备",
                        makcuCandidates
                    );
                }
            }

            if (hasSelectedPort)
            {
                ImGui::Spacing();
                ImGui::SeparatorText("连接偏好设置");

                if (ImGui::Checkbox("启动时自动连接", &makcuConfig.connectOnStartup))
                {
                    if (makcuConfig.connectOnStartup)
                        ferrumConfig.connectOnStartup = false;
                    configChanged = true;
                }

                ImGui::TextDisabled(
                    "应用程序启动时尝试连接到 %s。",
                    selectedPort.c_str()
                );
            }
            else
            {
                ImGui::Spacing();
                ImGui::TextDisabled(
                    "请选择 COM 端口以配置自动连接。"
                );
            }

            if (configChanged && onConfigChanged)
                onConfigChanged();

            ImGui::Spacing();
            ImGui::SeparatorText("原生连接");

            ImGui::TextUnformatted(
                "自动连接：先尝试 4M 波特率，再尝试 115200"
            );

            ImGui::TextDisabled(
                "波特率由程序内部自动处理。"
            );

            ImGui::Spacing();

            const bool connected = makcu.IsConnected();

            if (!connected)
            {
                ImGui::BeginDisabled(!hasSelectedPort);

                if (ImGui::Button(
                    "连接",
                    ImVec2(150.0f, 30.0f)
                ))
                {
                    inputDevice.ConnectMakcu();
                }

                ImGui::EndDisabled();
            }
            else
            {
                if (ImGui::Button(
                    "断开连接",
                    ImVec2(150.0f, 30.0f)
                ))
                {
                    makcu.Disconnect();
                }
            }

            ImGui::SameLine();

            if (connected)
            {
                ImGui::TextColored(
                    ImVec4(0.20f, 1.00f, 0.20f, 1.00f),
                    "已连接"
                );
            }
            else if (!hasSelectedPort)
            {
                ImGui::TextDisabled(
                    "请选择 COM 端口"
                );
            }
            else
            {
                ImGui::TextColored(
                    ImVec4(1.00f, 0.35f, 0.35f, 1.00f),
                    "未连接"
                );
            }

            }
            else
            {
                ImGui::SeparatorText("串口");

                const std::string selectedPreview = GetSelectedPortPreview(ferrumSerialPorts, ferrumConfig.comPort);
                const std::string selectedPort = NormalizeComPort(ferrumConfig.comPort);
                const bool hasSelectedPort = !selectedPort.empty();

                ImGui::SetNextItemWidth(310.0f);
                if (ImGui::BeginCombo("COM 端口", selectedPreview.c_str()))
                {
                    for (const FerrumSerialPort& port : ferrumSerialPorts)
                    {
                        const bool selected = port.portName == selectedPort;
                        const std::string label = BuildPortLabel(port);
                        if (ImGui::Selectable(label.c_str(), selected))
                        {
                            CopyStringToFixedBuffer(ferrumConfig.comPort, IM_ARRAYSIZE(ferrumConfig.comPort), port.portName);
                            configChanged = true;
                        }
                        if (selected)
                            ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }

                ImGui::Spacing();
                if (ImGui::Button("扫描端口"))
                    ferrumSerialPorts = FerrumController::EnumerateSerialPorts();

                if (ferrumSerialPorts.empty())
                {
                    ImGui::TextDisabled("未发现可用的串口。");
                }
                else
                {
                    const std::size_t ferrumCandidates = static_cast<std::size_t>(std::count_if(ferrumSerialPorts.begin(), ferrumSerialPorts.end(),
                        [](const FerrumSerialPort& port) { return port.isFerrumCandidate; }));
                    if (ferrumCandidates > 0)
                    {
                        ImGui::TextColored(ImVec4(0.20f, 1.00f, 0.20f, 1.00f), "发现 %zu 个 Ferrum USB 串口设备", ferrumCandidates);
                    }
                }

                if (hasSelectedPort)
                {
                    ImGui::Spacing();
                    ImGui::SeparatorText("连接偏好设置");
                    if (ImGui::Checkbox("启动时自动连接", &ferrumConfig.connectOnStartup))
                    {
                        if (ferrumConfig.connectOnStartup)
                            makcuConfig.connectOnStartup = false;
                        configChanged = true;
                    }
                    ImGui::TextDisabled("应用程序启动时尝试连接到 %s。", selectedPort.c_str());
                }
                else
                {
                    ImGui::Spacing();
                    ImGui::TextDisabled("请选择 COM 端口以配置自动连接。");
                }

                if (configChanged && onConfigChanged)
                    onConfigChanged();

                ImGui::Spacing();
                ImGui::SeparatorText("Ferrum 连接");
                ImGui::TextUnformatted("Ferrum 自动探测：依次尝试 115200、3M、4M 波特率");
                ImGui::TextDisabled("通过 km.version() 验证连接状态。");
                ImGui::Spacing();

                const bool connected = ferrum.IsConnected();
                if (!connected)
                {
                    ImGui::BeginDisabled(!hasSelectedPort || makcu.IsConnected());
                    if (ImGui::Button("连接", ImVec2(150.0f, 30.0f)))
                        inputDevice.ConnectFerrum();
                    ImGui::EndDisabled();
                }
                else if (ImGui::Button("断开连接", ImVec2(150.0f, 30.0f)))
                {
                    ferrum.Disconnect();
                }

                ImGui::SameLine();
                if (connected)
                    ImGui::TextColored(ImVec4(0.20f, 1.00f, 0.20f, 1.00f), "已连接");
                else if (!hasSelectedPort)
                    ImGui::TextDisabled("请选择 COM 端口");
                else
                    ImGui::TextColored(ImVec4(1.00f, 0.35f, 0.35f, 1.00f), "未连接");
            }

        }

        // Settings
        if (activePage == InputDevicePage::Aim)
        {
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 3.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(7.0f, 5.0f));
            bool configChanged = false;
            const bool configureFerrum = selectedDevice == InputDeviceType::Ferrum;
            const char* deviceName = configureFerrum ? "Ferrum" : "MAKCU";

            ImGui::SeparatorText("瞄准设置");

            configChanged |= ImGui::Checkbox("启用瞄准", &aimGlobals::aimEnabled);
            ImGui::SameLine(120.0f);
            configChanged |= ImGui::Checkbox("弹道预测", &aimGlobals::predictionEnabled);
            ShowSettingsTooltip(
                "根据测得的世界坐标移动速度预判目标，并结合当前装填弹药及武器/配件的速度修正参数补偿子弹下坠。"
            );

            ImGui::BeginDisabled(!aimGlobals::aimEnabled);
            ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.5f);

            if (aimGlobals::predictionEnabled)
            {
                const PlayerSnapshot predictionSnapshot =
                    registeredPlayers.getCacheSnapshot();
                const auto localPlayer = std::find_if(
                    predictionSnapshot->begin(),
                    predictionSnapshot->end(),
                    [](const Player& player)
                    {
                        return player.isLocal;
                    });

                if (localPlayer != predictionSnapshot->end() &&
                    localPlayer->observedHandsInfo.ballistics.IsValid())
                {
                    const BallisticsInfo& ballistics =
                        localPlayer->observedHandsInfo.ballistics;

                    ImGui::TextDisabled(
                        "弹道参数：%.0f 米/秒 | %.2f 克 | 弹道系数 %.3f | 直径 %.2f 毫米",
                        ballistics.bulletSpeed,
                        ballistics.bulletMassGrams,
                        ballistics.ballisticCoefficient,
                        ballistics.bulletDiameterMillimeters
                    );
                }
                else
                {
                    ImGui::TextColored(
                        ImVec4(1.0f, 0.55f, 0.31f, 1.0f),
                        "弹道预测正在等待有效的本地武器/弹药数据"
                    );
                }

                const std::optional<TargetResult> activeTarget =
                    readOnlyAim.getActiveTarget();

                if (activeTarget.has_value() &&
                    activeTarget->player.worldVelocityValid &&
                    activeTarget->player.lastWorldVelocityUpdate !=
                        std::chrono::steady_clock::time_point{} &&
                    std::chrono::steady_clock::now() -
                        activeTarget->player.lastWorldVelocityUpdate <=
                        std::chrono::milliseconds(250))
                {
                    ImGui::TextDisabled(
                        "预测速度：%.2f 米/秒（世界坐标移动）",
                        glm::length(activeTarget->player.worldVelocity)
                    );
                    if (activeTarget->player.velocityValid)
                        ImGui::TextDisabled("读取速度：%.2f 米/秒", glm::length(activeTarget->player.velocity));
                }
            }

            configChanged |= ImGui::DragFloat(
                "瞄准视野（FOV）",
                &aimGlobals::aimFOV,
                1.0f,
                1.0f,
                200.0f,
                "%.0f px"
            );
            ShowSettingsTooltip(
                "从投影后的枪口端点开始搜索目标时使用的最大屏幕像素半径。"
            );

            ImGui::SeparatorText("枪口参考点");
            const FireportPose fireport = g_fireport.snapshot();
            const AimReferencePoint fireportReference = readOnlyAim.resolveAimReference();

            if (fireportReference.valid && fireport.pathUsed)
            {
                ImGui::TextColored(
                    ImVec4(0.35f, 0.90f, 0.45f, 1.0f),
                    "枪口跟踪器：就绪 | 路径：%s",
                    fireport.pathUsed);
            }
            else
            {
                ImGui::TextColored(
                    ImVec4(1.0f, 0.55f, 0.31f, 1.0f),
                    "枪口跟踪器：运行中 | 正在等待有效的枪管射线");
            }

            ImGui::TextDisabled("%s 使用投影后的枪口端点。该端点不可用时，将暂停目标移动。", deviceName);

            configChanged |= ImGui::DragInt(
                "瞄准距离",
                &aimGlobals::aimDistance,
                1.0f,
                1,
                2000,
                "%d m"
            );
            ShowSettingsTooltip(
                "允许选择目标的最大世界距离。"
            );

            configChanged |= ImGui::DragFloat(
                "瞄准平滑度",
                &aimGlobals::aimSmooth,
                0.1f,
                1.0f,
                100.0f,
                "%.1f"
            );
            ShowSettingsTooltip(
                "响应除数。数值越低，响应越灵敏；独立的速度上限用于防止大幅跳动。"
            );

            configChanged |= ImGui::DragFloat(
                "瞄准速度",
                &aimGlobals::aimSpeedPixelsPerSecond,
                25.0f,
                50.0f,
                5000.0f,
                "%.0f px/s"
            );
            ShowSettingsTooltip(
                "每秒最大瞄准移动像素数。降低此值可减慢接近速度，而不会改变校准参数。"
            );

            configChanged |= ImGui::DragFloat(
                "瞄准死区",
                &aimGlobals::aimDeadzonePixels,
                0.25f,
                0.1f,
                25.0f,
                "%.1f px"
            );
            ShowSettingsTooltip(
                "目标点进入此半径后停止修正，允许保留少量浮动空间。"
            );

            ImGui::Spacing();
            ImGui::SeparatorText("目标选择");

            static constexpr const char* targetModeOptions[] =
            {
                "FOV - 最接近枪口端点",
                "CQB - 最接近本地玩家"
            };

            int targetModeIndex = static_cast<int>(aimGlobals::targetMode);

            targetModeIndex = std::clamp(
                targetModeIndex,
                0,
                IM_ARRAYSIZE(targetModeOptions) - 1
            );

            if (ImGui::Combo(
                "目标模式",
                &targetModeIndex,
                targetModeOptions,
                IM_ARRAYSIZE(targetModeOptions)
            ))
            {
                aimGlobals::targetMode =
                    static_cast<TargetMode>(
                        targetModeIndex
                        );

                configChanged = true;
            }
            ShowSettingsTooltip(
                "FOV 模式选择最接近枪口端点的目标；CQB 模式选择世界距离最近的目标。"
            );

            configChanged |= ImGui::Checkbox(
                "按住按键时锁定目标",
                &aimGlobals::targetLock
            );
            ShowSettingsTooltip(
                "启用后，第一个有效目标将持续被选中，直到松开按键或目标失效。"
            );

            ImGui::Spacing();
            ImGui::SeparatorText("目标骨骼");

            configChanged |= ImGui::Checkbox(
                "最近骨骼",
                &aimGlobals::aimClosestBoneToFireport);
            ShowSettingsTooltip(
                "使用距离投影枪口端点最近的有效玩家骨骼。关闭后，将使用下方选定的 AI 和 PMC 骨骼。"
            );

            ImGui::BeginDisabled(aimGlobals::aimClosestBoneToFireport);
            configChanged |= ImGui::Checkbox("按权重选择骨骼区域", &aimGlobals::aimWeightedBoneZones);
            ImGui::EndDisabled();
            ShowSettingsTooltip("根据权重选择目标区域，再瞄准该区域内距离枪口最近的有效骨骼。头部区域包括头和颈；中心区域包括骨盆、脊柱和手臂；下部区域包括腿和脚。");
            if (aimGlobals::aimWeightedBoneZones && !aimGlobals::aimClosestBoneToFireport)
            {
                configChanged |= ImGui::SliderInt("头部/颈部权重", &aimGlobals::headZonePercent, 0, 100);
                configChanged |= ImGui::SliderInt("中心区域权重", &aimGlobals::centerZonePercent, 0, 100);
                configChanged |= ImGui::SliderInt("下半身权重", &aimGlobals::lowerZonePercent, 0, 100);
            }

            const float boneComboWidth = ImGui::GetContentRegionAvail().x * 0.50f;
            ImGui::PushItemWidth(boneComboWidth);
            configChanged |= ShowBoneSelectionBox(aimGlobals::aiBone, "AI 目标骨骼");
            if (aimGlobals::aimClosestBoneToFireport)
            {
                ImGui::SameLine();
                configChanged |= ImGui::Checkbox("忽略最近骨骼##AI", &aimGlobals::aiIgnoreClosestBone);
            }
            ShowSettingsTooltip(
                "勾选“忽略最近骨骼”后，即使启用了“最近骨骼”，AI 和 Scav 目标仍会使用此处选择的骨骼。"
            );

            configChanged |= ShowBoneSelectionBox(aimGlobals::pmcBone, "PMC 目标骨骼");
            if (aimGlobals::aimClosestBoneToFireport)
            {
                ImGui::SameLine();
                configChanged |= ImGui::Checkbox("忽略最近骨骼##PMC", &aimGlobals::pmcIgnoreClosestBone);
            }
            ShowSettingsTooltip(
                "勾选“忽略最近骨骼”后，即使启用了“最近骨骼”，PMC 目标仍会使用此处选择的骨骼。"
            );
            ImGui::PopItemWidth();

            ImGui::PopItemWidth();
            ImGui::EndDisabled();

            ImGui::Spacing();
            ImGui::SeparatorText("渲染");
            constexpr float renderColourX = 280.0f;
            configChanged |= ImGui::Checkbox("显示瞄准视野圈", &aimGlobals::showAimFovRing);
            ImGui::SameLine();
            ImGui::SetCursorPosX(renderColourX);
            ImGui::SetNextItemWidth(90.0f);
            configChanged |= ImGui::ColorEdit4(
                "##FovRingColour",
                (float*)&coloursGlobals::fovCircle,
                ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf);
            ShowSettingsTooltip("启用瞄准且输入设备已连接时，在投影后的枪口端点周围绘制设定的视野圆圈。");

            configChanged |= ImGui::Checkbox("高亮当前瞄准目标", &aimGlobals::highlightTargetedPlayer);
            ImGui::SameLine();
            ImGui::SetCursorPosX(renderColourX);
            ImGui::SetNextItemWidth(90.0f);
            configChanged |= ImGui::ColorEdit4(
                "##TargetedPlayerColour",
                (float*)&aimGlobals::targetedPlayerColour,
                ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf);
            ShowSettingsTooltip("开启后，以指定颜色突出显示当前锁定的目标玩家。");

            if (configChanged && onConfigChanged)
                onConfigChanged();

            ImGui::PopStyleVar(2);

        }

        // Debug
        if (activePage == InputDevicePage::Diagnostics)
        {
            const bool showFerrum = selectedDevice == InputDeviceType::Ferrum;
            const MakcuDiagnostics makcuDiagnostics = makcu.GetDiagnostics();
            const FerrumDiagnostics ferrumDiagnostics = ferrum.GetDiagnostics();
            const bool connected = showFerrum ? ferrumDiagnostics.connected : makcuDiagnostics.connected;
            const std::string connectedPort = showFerrum ? ferrumDiagnostics.connectedPort : makcuDiagnostics.connectedPort;
            const std::uint32_t connectedBaudRate = showFerrum ? ferrumDiagnostics.connectedBaudRate : makcuDiagnostics.connectedBaudRate;
            const std::string firmwareVersion = showFerrum ? ferrumDiagnostics.firmwareVersion : makcuDiagnostics.firmwareVersion;
            const std::string lastReply = showFerrum ? ferrumDiagnostics.lastReply : makcuDiagnostics.lastReply;
            const std::string lastError = showFerrum ? ferrumDiagnostics.lastError : makcuDiagnostics.lastError;
            const char* deviceName = showFerrum ? "Ferrum" : "MAKCU";

            const std::optional<TargetResult> bestTarget =
                readOnlyAim.getLiveTarget();

            const std::optional<TargetResult> activeTarget =
                readOnlyAim.getActiveTarget();

            ImGui::SeparatorText("瞄准状态");

            ImGui::Text(
                "瞄准已启用：%s",
                aimGlobals::aimEnabled
                ? "是"
                : "否"
            );

            ImGui::Text(
                "目标锁定：%s",
                aimGlobals::targetLock
                ? "是"
                : "否"
            );

            ImGui::Text(
                "目标模式：%s",
                aimGlobals::targetMode == TargetMode::CQB
                ? "CQB"
                : "FOV"
            );

            ImGui::Text(
                "瞄准视野：%.0f 像素",
                aimGlobals::aimFOV
            );

            ImGui::Text(
                "瞄准距离：%d 米",
                aimGlobals::aimDistance
            );

            ImGui::Text("瞄准参考点：枪口位置（必需）");

            ImGui::Text(
                "瞄准平滑度：%.2f",
                aimGlobals::aimSmooth
            );

            ImGui::Text(
                "瞄准速度/死区：%.0f 像素/秒 | %.1f 像素",
                aimGlobals::aimSpeedPixelsPerSecond,
                aimGlobals::aimDeadzonePixels
            );

            ImGui::Text(
                "最近枪口骨骼：%s",
                aimGlobals::aimClosestBoneToFireport ? "已启用" : "已禁用");

            if (!aimGlobals::aimClosestBoneToFireport)
            {
                ImGui::Text(
                    "AI / Scav 骨骼：%s | PMC 骨骼：%s",
                    BoneToString(aimGlobals::aiBone),
                    BoneToString(aimGlobals::pmcBone));
            }

            ImGui::Spacing();

            DrawTargetDebugBlock(
                "最佳目标（实时）",
                bestTarget
            );

            ImGui::Spacing();

            DrawTargetDebugBlock(
                "当前目标",
                activeTarget
            );

            ImGui::Spacing();
            ImGui::SeparatorText(showFerrum ? "Ferrum 运行状态" : "MAKCU 运行状态");

            ImGui::Text(
                "连接状态：%s",
                connected
                ? "已连接"
                : "未连接"
            );

            if (connected)
            {
                ImGui::TextColored(
                    ImVec4(0.20f, 1.00f, 0.20f, 1.00f),
                    "已连接：%s @ %u 波特率",
                    connectedPort.c_str(),
                    connectedBaudRate
                );
            }
            else
            {
                ImGui::TextColored(
                    ImVec4(1.00f, 0.35f, 0.35f, 1.00f),
                    "没有活动的 %s 连接",
                    deviceName
                );
            }

            ImGui::Text(
                "固件版本：%s",
                firmwareVersion.empty()
                ? "尚未查询"
                : firmwareVersion.c_str()
            );

            if (ImGui::Button(
                "刷新诊断信息",
                ImVec2(170.0f, 28.0f)
            ))
            {
                if (connected)
                {
                    if (showFerrum)
                        ferrum.RefreshDiagnostics();
                    else
                        makcu.RefreshDiagnostics();
                }
            }

            static std::string mouseTestResult;

            ImGui::Spacing();
            ImGui::SeparatorText("鼠标移动测试");
            ImGui::TextDisabled(
                "发送一条随机 M 形路径：硬件单位约为 260-340 × 130-170。"
            );

            ImGui::BeginDisabled(!connected || aimGlobals::aimEnabled);
            if (ImGui::Button(
                "测试随机 M 形移动",
                ImVec2(220.0f, 28.0f)
            ))
            {
                const bool testSucceeded = showFerrum ? ferrum.TestMouseMovement() : makcu.TestMouseMovement();
                mouseTestResult = testSucceeded
                    ? "M 形移动测试完成"
                    : "M 形移动测试失败；请查看“上次错误”";
            }
            ImGui::EndDisabled();
            ShowSettingsTooltip(
                "仅在点击此按钮后移动鼠标。请先关闭瞄准功能，以便测试独占使用设备。"
            );

            if (aimGlobals::aimEnabled)
            {
                ImGui::TextDisabled("请先关闭瞄准功能，再运行鼠标移动测试。");
            }

            if (!mouseTestResult.empty())
            {
                const ImVec4 resultColour = mouseTestResult.ends_with("完成")
                    ? ImVec4(0.20f, 1.00f, 0.20f, 1.0f)
                    : ImVec4(1.00f, 0.35f, 0.35f, 1.0f);

                ImGui::TextColored(resultColour, "%s", mouseTestResult.c_str());
            }

            if (!lastError.empty())
            {
                ImGui::Spacing();
                ImGui::SeparatorText("上次错误");

                ImGui::TextWrapped(
                    "%s",
                    lastError.c_str()
                );
            }

            if (ImGui::CollapsingHeader(
                "设备最近回复",
                ImGuiTreeNodeFlags_DefaultOpen
            ))
            {
                ImGui::TextWrapped(
                    "%s",
                    lastReply.empty()
                    ? "尚未收到设备回复"
                    : lastReply.c_str()
                );
            }

        }

    menuLayout::PopContentInset();
    ImGui::EndChild();

    ImGui::End();
}

