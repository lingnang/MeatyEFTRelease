#include "FuserWidget.h"

#include "../includes.h"
#include "../config.h"
#include "../DxRenderWindow.h"
#include "../fuserRender.h"
#include "../globals.h"
#include "../menuLayout.h"

#include <algorithm>

namespace uiWidgets
{
static std::string WideToUtf8(const std::wstring& text)
{
    if (text.empty())
        return "";

    const int needed = WideCharToMultiByte(
        CP_UTF8,
        0,
        text.c_str(),
        -1,
        nullptr,
        0,
        nullptr,
        nullptr
    );

    if (needed <= 1)
        return "";

    std::string result(static_cast<size_t>(needed - 1), '\0');

    WideCharToMultiByte(
        CP_UTF8,
        0,
        text.c_str(),
        -1,
        result.data(),
        needed,
        nullptr,
        nullptr
    );

    return result;
}

static std::wstring Utf8ToWide(const std::string& text)
{
    if (text.empty())
        return L"";

    const int needed = MultiByteToWideChar(
        CP_UTF8,
        0,
        text.c_str(),
        -1,
        nullptr,
        0
    );

    if (needed <= 1)
        return L"";

    std::wstring result(static_cast<size_t>(needed - 1), L'\0');

    MultiByteToWideChar(
        CP_UTF8,
        0,
        text.c_str(),
        -1,
        result.data(),
        needed
    );

    return result;
}

static std::string BuildMonitorLabel(const DxMonitorInfo& monitor)
{
    std::string name = WideToUtf8(monitor.name);

    if (name.empty())
        name = WideToUtf8(monitor.deviceName);

    if (name.empty())
        name = "显示器";

    std::string label =
        name +
        " (" +
        std::to_string(monitor.x) +
        ", " +
        std::to_string(monitor.y) +
        ") " +
        std::to_string(monitor.width) +
        "x" +
        std::to_string(monitor.height) +
        " @" +
        std::to_string(monitor.refreshRate) +
        "Hz";

    if (monitor.primary)
        label += " [主显示器]";

    return label;
}

static int GetFontIndexFromName(const std::wstring& fontName)
{
    static const wchar_t* fonts[] =
    {
        L"Arial",
        L"Segoe UI",
        L"Tahoma",
        L"Verdana",
        L"Calibri"
    };

    for (int i = 0; i < IM_ARRAYSIZE(fonts); ++i)
    {
        if (_wcsicmp(fontName.c_str(), fonts[i]) == 0)
            return i;
    }

    return 0;
}

static const wchar_t* GetFontNameFromIndex(int index)
{
    static const wchar_t* fonts[] =
    {
        L"Arial",
        L"Segoe UI",
        L"Tahoma",
        L"Verdana",
        L"Calibri"
    };

    index = std::clamp(index, 0, IM_ARRAYSIZE(fonts) - 1);
    return fonts[index];
}

static const char* GetFontPreviewName(int index)
{
    static const char* fonts[] =
    {
        "Arial",
        "Segoe UI",
        "Tahoma",
        "Verdana",
        "Calibri"
    };

    index = std::clamp(index, 0, IM_ARRAYSIZE(fonts) - 1);
    return fonts[index];
}

static void RestartDxFuserWindow(DxWindowConfig& cfg)
{
    if (g_DxWindow.IsRunning())
        g_DxWindow.Stop();

    g_DxWindow.Init(cfg);
    g_DxWindow.Start();
}

static void ApplyAndSaveFuserConfig(DxWindowConfig& cfg)
{
    cfg.defaultFont.italic = false;

    g_DxWindow.SetConfig(cfg);
    configManager.SaveConfig();
}

static void RestartAndSaveFuserWindow(DxWindowConfig& cfg)
{
    cfg.defaultFont.italic = false;

    g_DxWindow.SetConfig(cfg);
    configManager.SaveConfig();

    RestartDxFuserWindow(cfg);
}

void renderFuserWindow()
{
    enum class FuserPage : int { Control, Window, Render, Diagnostics };
    static FuserPage activePage = FuserPage::Control;
    static bool firstLoad = true;

    if (firstLoad)
    {
        g_DxWindow.RefreshMonitorList();
        firstLoad = false;
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    menuLayout::PrepareRightToolbarWindow(globals::fuserSettingsWindow, "融合器", ImVec2(760.0f, 610.0f), globals::appWindowAlpha);
    ImGui::SetNextWindowSize(ImVec2(760.0f, 610.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(620.0f, 450.0f), ImVec2(viewport->Size.x - 40.0f, viewport->Size.y - 40.0f));

    const ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoCollapse | menuLayout::WidgetMovementFlags(globals::fuserSettingsWindow);
    if (!ImGui::Begin("融合器", &appMenu::appFuser, windowFlags))
    {
        ImGui::End();
        return;
    }

    if (menuLayout::RenderWidgetTitleBarControls(globals::fuserSettingsWindow))
        configManager.SaveConfig();

    DxWindowConfig editorConfig = g_DxWindow.GetConfig();
    ImGui::BeginChild("##fuserNavigation", ImVec2(0.0f, 42.0f), false);
    const auto nav = [&](const char* icon, const char* label, FuserPage page)
    {
        if (menuLayout::TopTabButton(icon, label, activePage == page))
            activePage = page;
        ImGui::SameLine();
    };
    nav(ICON_FA_DISPLAY, "控制", FuserPage::Control);
    nav(ICON_FA_DESKTOP, "窗口", FuserPage::Window);
    nav(ICON_FA_EYE, "渲染", FuserPage::Render);
    nav(ICON_FA_BUG, "诊断", FuserPage::Diagnostics);
    ImGui::EndChild();
    ImGui::BeginChild("##fuserContent", ImVec2(0.0f, 0.0f), false);
    menuLayout::PushContentInset();
    if (activePage == FuserPage::Control)
    {
        const bool running = g_DxWindow.IsRunning();
        if (menuLayout::Section("融合器窗口"))
        {
            if (ImGui::Button(running ? "停止" : "启动", ImVec2(130.0f, 30.0f)))
            {
                if (running)
                    g_DxWindow.Stop();
                else
                {
                    g_DxWindow.Init(editorConfig);
                    g_DxWindow.Start();
                }
            }
            ImGui::SameLine();
            ImGui::TextColored(
                running ? ImVec4(0.2f, 1.0f, 0.35f, 1.0f) : ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
                running ? "运行中" : "已停止"
            );
        }
    }
    else if (activePage == FuserPage::Window)
    {
        bool changed = false;
        if (menuLayout::Section("显示器"))
        {
            if (ImGui::Button("刷新显示器列表", ImVec2(150.0f, 26.0f)))
                g_DxWindow.RefreshMonitorList();

            std::vector<DxMonitorInfo> monitors = g_DxWindow.GetMonitors();
            if (monitors.empty())
            {
                g_DxWindow.RefreshMonitorList();
                monitors = g_DxWindow.GetMonitors();
            }
            if (monitors.empty())
            {
                ImGui::TextDisabled("未检测到显示器。");
            }
            else
            {
                if (editorConfig.monitorIndex < 0 || editorConfig.monitorIndex >= static_cast<int>(monitors.size()))
                {
                    editorConfig.monitorIndex = 0;
                    changed = true;
                }
                std::vector<std::string> labels;
                labels.reserve(monitors.size());
                for (const auto& monitor : monitors)
                    labels.push_back(BuildMonitorLabel(monitor));
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::BeginCombo("已选显示器", labels[editorConfig.monitorIndex].c_str()))
                {
                    for (int i = 0; i < static_cast<int>(labels.size()); ++i)
                    {
                        const bool selected = editorConfig.monitorIndex == i;
                        if (ImGui::Selectable(labels[i].c_str(), selected))
                        {
                            editorConfig.monitorIndex = i;
                            changed = true;
                        }
                        if (selected)
                            ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
            }
        }
        if (menuLayout::BeginTwoColumns("##fuserWindowColumns"))
        {
            menuLayout::NextColumn();
            if (menuLayout::Section("行为"))
            {
                changed |= menuLayout::ToggleRow("自动启动", "fuserAutoStart", &editorConfig.autoStart);
                changed |= menuLayout::ToggleRow("全屏", "fuserFullscreen", &editorConfig.fullscreen);
                if (editorConfig.fullscreen)
                {
                    editorConfig.borderless = true;
                    editorConfig.useMonitorSize = true;
                }
                else
                {
                    editorConfig.useMonitorSize = false;
                }
                changed |= menuLayout::ToggleRow("无边框", "fuserBorderless", &editorConfig.borderless);
                changed |= menuLayout::ToggleRow("窗口置顶", "fuserTopMost", &editorConfig.topMost);
                changed |= menuLayout::ToggleRow("在任务栏显示", "fuserTaskbar", &editorConfig.showInTaskbar);
                changed |= menuLayout::ToggleRow("显示帧率", "fuserShowFps", &editorConfig.showFPS);
            }
            menuLayout::NextColumn();
            if (menuLayout::Section("背景"))
            {
                changed |= menuLayout::ToggleRow("透明背景", "fuserTransparent", &editorConfig.transparentBackground);
                if (!editorConfig.transparentBackground)
                    changed |= menuLayout::ColourRow("颜色", "fuserBackground", (float*)&editorConfig.backgroundColour);
            }
            if (menuLayout::Section("叠加层对齐"))
            {
                changed |= menuLayout::SliderFloatRow(
                    "水平偏移（右侧为正）",
                    "fuserRenderOffsetX",
                    &editorConfig.renderOffsetX,
                    -100.0f,
                    100.0f,
                    "%.1f px");
                changed |= menuLayout::SliderFloatRow(
                    "垂直偏移（下方为正）",
                    "fuserRenderOffsetY",
                    &editorConfig.renderOffsetY,
                    -100.0f,
                    100.0f,
                    "%.1f px");

                if (ImGui::Button("重置对齐", ImVec2(150.0f, 26.0f)))
                {
                    editorConfig.renderOffsetX = 0.0f;
                    editorConfig.renderOffsetY = 0.0f;
                    changed = true;
                }

                ImGui::TextDisabled(
                    "以物理像素移动所有融合器绘制内容，不影响瞄准。");
            }
            menuLayout::EndTwoColumns();
        }
        if (changed)
            ApplyAndSaveFuserConfig(editorConfig);
        if (ImGui::Button("重启窗口", ImVec2(150.0f, 28.0f)))
            RestartAndSaveFuserWindow(editorConfig);
    }
    else if (activePage == FuserPage::Render)
    {
        bool changed = false;
        if (menuLayout::BeginTwoColumns("##fuserRenderColumns"))
        {
            menuLayout::NextColumn();
            if (menuLayout::Section("帧同步"))
            {
                changed |= menuLayout::ToggleRow("启用垂直同步", "fuserVsync", &editorConfig.useVSync);
                changed |= menuLayout::ToggleRow("跟随显示器刷新率", "fuserMonitorRefresh", &editorConfig.useMonitorRefreshRate);
                if (!editorConfig.useVSync && !editorConfig.useMonitorRefreshRate)
                    changed |= menuLayout::SliderIntRow("最高帧率", "fuserMaxFps", &editorConfig.maxFPS, 30, 360, "%d FPS");
            }
            menuLayout::NextColumn();
            if (menuLayout::Section("缩放与画质"))
            {
                changed |= menuLayout::ToggleRow("抗锯齿", "fuserAa", &editorConfig.antiAliasing);
                changed |= menuLayout::ToggleRow("使用 DPI 缩放", "fuserDpi", &editorConfig.useDpiScale);
                changed |= menuLayout::SliderFloatRow("渲染缩放", "fuserScale", &editorConfig.renderScale, 0.50f, 2.50f, "%.2fx");
                editorConfig.renderScale = std::clamp(editorConfig.renderScale, 0.05f, 5.0f);
            }
            menuLayout::EndTwoColumns();
        }
        if (menuLayout::Section("字体"))
        {
            int selectedFontIndex = GetFontIndexFromName(editorConfig.defaultFont.name);
            ImGui::SetNextItemWidth(220.0f);
            if (ImGui::BeginCombo("默认字体", GetFontPreviewName(selectedFontIndex)))
            {
                for (int i = 0; i < 5; ++i)
                {
                    const bool selected = selectedFontIndex == i;
                    if (ImGui::Selectable(GetFontPreviewName(i), selected))
                    {
                        editorConfig.defaultFont.name = GetFontNameFromIndex(i);
                        changed = true;
                    }
                    if (selected)
                        ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            changed |= menuLayout::ToggleRow("粗体", "fuserBold", &editorConfig.defaultFont.bold);
        }
        if (changed)
            ApplyAndSaveFuserConfig(editorConfig);
        if (ImGui::Button("立即应用", ImVec2(120.0f, 28.0f)))
            ApplyAndSaveFuserConfig(editorConfig);
        ImGui::SameLine();
        if (ImGui::Button("重启窗口", ImVec2(150.0f, 28.0f)))
            RestartAndSaveFuserWindow(editorConfig);
    }
    else
    {
        if (menuLayout::Section("测试场景"))
        {
            bool testScene = fuserRender::IsTestSceneEnabled();
            if (menuLayout::ToggleRow("渲染测试场景", "fuserTestScene", &testScene))
                fuserRender::SetTestSceneEnabled(testScene);
        }
        if (menuLayout::Section("已选显示器"))
        {
            const std::vector<DxMonitorInfo> monitors = g_DxWindow.GetMonitors();
            if (editorConfig.monitorIndex >= 0 && editorConfig.monitorIndex < static_cast<int>(monitors.size()))
            {
                const DxMonitorInfo& monitor = monitors[editorConfig.monitorIndex];
                ImGui::Text("名称：%s", WideToUtf8(monitor.name).c_str());
                ImGui::Text("设备：%s", WideToUtf8(monitor.deviceName).c_str());
                ImGui::Text("位置：%d，%d", monitor.x, monitor.y);
                ImGui::Text("尺寸：%d × %d，%d Hz", monitor.width, monitor.height, monitor.refreshRate);
            }
            else
            {
                ImGui::TextDisabled("没有已选显示器的数据。");
            }
        }
        if (menuLayout::Section("运行状态"))
        {
            ImGui::Text("窗口就绪：%s", g_DxWindow.IsWindowReady() ? "是" : "否");
            ImGui::Text("窗口尺寸：%d × %d", g_DxWindow.GetWindowWidth(), g_DxWindow.GetWindowHeight());
            ImGui::Text("最终缩放：%.2f", g_DxWindow.GetFinalRenderScale());
            ImGui::Text(
                "叠加层偏移：X %.1f 像素 | Y %.1f 像素",
                editorConfig.renderOffsetX,
                editorConfig.renderOffsetY);
            ImGui::Text("窗口句柄：%s", g_DxWindow.GetHWND() ? "有效" : "无");
        }
    }
    menuLayout::PopContentInset();
    ImGui::EndChild();
    ImGui::End();
}

}
