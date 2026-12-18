#include "includes.h"
#include "../memory/Memory.h"
#include "debug.h"
#include "globals.h"
#include "perfMonitor.h"
#include "SupportDiagnostics.h"

#include "../external/glm/glm.hpp"
#include "../external/glm/gtc/matrix_access.hpp"
#include "maps.h"
#include "../Tarkov/GameWorld/MainGame.h"
#include "../Tarkov/GameWorld/Loot/Loot.h"
#include "../Web/TarkovDev/TarkovDevClient.h"
#include "../Web/Web雷达/Web雷达.h"
#include "../Tarkov/GameWorld/RegisteredPlayers.h"
#include "draw.h"
#include "config.h"
#include "Appearance.h"
#include "DxRenderWindow.h"
#include "fuserRender.h"
#include "../Tarkov/GameWorld/Exits/Exfil.h"
#include "../Tarkov/GameWorld/QuestManager.h"
#include "../Tarkov/GameWorld/Loot/WishList.h"
#include "../Web/MeatyAPI/DogTagAPI.h"
#include "../Core/InputDevice.h"
#include "menuLayout.h"
#include "../Tarkov/GameWorld/Player/WatchList.h"
#include "aimview.h"
#include "Widgets/LootWidget.h"
#include "Widgets/MapWidget.h"
#include "Widgets/QuestWidget.h"
#include "Widgets/融合器Widget.h"
#include "../Tarkov/Features/Visibility/AtlasVisibility.h"
#include "../Tarkov/Features/Hideout/Hideout概览.h"
#include "../Tarkov/Features/Hideout/健身房.h"
#include "../Core/KeyManager/KeyManager.h"
#include "../Core/偏移量s/Eft偏移量Service.h"
#include "../Core/偏移量s/Unity偏移量Service.h"
#include "../resource.h"

#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <limits>
#include <sstream>
#include <unordered_set>

namespace
{
constexpr int 雷达FontFamilyCount = 4;
constexpr int 雷达FontWeightCount = 2;
constexpr float 雷达FontSize = 18.0f;
constexpr float 雷达CounterFontSize = 17.0f;
constexpr double 雷达否ticeHoldSeconds = 5.0;
constexpr double 雷达否ticeFadeSeconds = 0.75;

const char* const 雷达FontNames[雷达FontFamilyCount] = {"Segoe UI", "Arial", "Tahoma", "Microsoft YaHei"};

ImFont* radarFonts[雷达FontFamilyCount][雷达FontWeightCount] = {};

bool IsRaidActiveFor健身房()
{
    return appGlobals::runThreads.load(std::memory_order_acquire);
}

void Update健身房Diagnostics()
{
    static bool wasEnabled = false;
    static bool wasInRaid = false;
    static 健身房Snapshot previous状态{};

    const bool inRaid = IsRaidActiveFor健身房();
    const bool dmaReady = memoryGlobals::dma连接ed.load(std::memory_order_acquire) &&
                          memoryGlobals::processFound.load(std::memory_order_acquire) && !mem.IsInitRunning();
    const bool inputDeviceReady = inputDevice.Is连接ed();

    if (hideoutGlobals::gymAutoClick && !inputDeviceReady)
        hideoutGlobals::gymAutoClick = false;

    hideoutGlobals::gymEnabled = hideoutGlobals::gymAutoClick;
    const bool enabled = hideoutGlobals::gymEnabled;

    HIDEOUT_OVER视图.Configure(inRaid, dmaReady);
    GYM.Configure(enabled, enabled && inputDeviceReady, inRaid, dmaReady);
    const 健身房Snapshot state = GYM.GetSnapshot();

    if (!enabled)
    {
        if (wasEnabled)
            LOGS.logInfo("[健身房] Disabled");
        wasEnabled = false;
        wasInRaid = inRaid;
        previous状态 = {};
        return;
    }

    if (!wasEnabled)
        LOGS.logInfo("[健身房] Enabled");
    wasEnabled = true;

    if (inRaid)
    {
        if (!wasInRaid)
            LOGS.logInfo("[健身房] Suspended because raid became active");
        wasInRaid = true;
        previous状态 = {};
        return;
    }

    wasInRaid = false;

    if (!dmaReady)
    {
        previous状态 = {};
        return;
    }

    if (!previous状态.hideoutAreaValid && state.hideoutAreaValid)
        LOGS.logInfo("[健身房] Hideout marker found: ", state.hideoutClassName);
    if (!previous状态.controllerValid && state.controllerValid)
        LOGS.logInfo("[健身房] QTEController found");
    if (!previous状态.shrinkingCircleValid && state.shrinkingCircleValid)
        LOGS.logInfo("[健身房] ShrinkingCircleQTE candidate found via ", state.circle解析r);
    if (!previous状态.directObjectScanAttempted && state.directObjectScanAttempted)
        LOGS.logInfo("[健身房] 静态 QTE path unavailable; enabled Unity active-object fallback");
    if (previous状态.shrinkingCircleValid && !state.shrinkingCircleValid)
        LOGS.logInfo("[健身房] QTE ended");
    if (state.controllerValid && !state.spawnedListValid && (!previous状态.controllerValid || previous状态.spawnedListValid))
        LOGS.logWarn("[健身房] 解析r failed at spawnedQtes");

    previous状态 = state;
}

void 健身房数值Label(const char* label)
{
    ImGui::Table下一等级Row();
    ImGui::TableSetColumnIndex(0);
    ImGui::TextUnformatted(label);
    ImGui::TableSetColumnIndex(1);
}

void 健身房AddressRow(const char* label, std::uint64_t address)
{
    健身房数值Label(label);
    ImGui::Text("0x%016llX", static_cast<unsigned long long>(address));
}

void 健身房BoolRow(const char* label, bool value)
{
    健身房数值Label(label);
    ImGui::TextUnformatted(value ? "是" : "否");
}

void 健身房StageRow(const char* label, bool valid, bool waiting)
{
    健身房数值Label(label);
    const ImVec4 colour = valid ? ImVec4(0.20f, 1.00f, 0.35f, 1.00f)
                         : waiting ? ImVec4(1.00f, 0.75f, 0.20f, 1.00f)
                                   : ImVec4(1.00f, 0.25f, 0.25f, 1.00f);
    ImGui::TextColored(colour, "%s", valid ? "正常" : waiting ? "等待中" : "失败");
}

ImVec4 Hideout状态颜色(std::int32_t status)
{
    if (status == 9)
        return ImVec4(0.35f, 0.82f, 1.00f, 1.00f);
    if (status == 2 || status == 4 || status == 6 || status == 8)
        return ImVec4(0.20f, 1.00f, 0.35f, 1.00f);
    if (status == 3 || status == 7 || status == 10)
        return ImVec4(0.98f, 0.72f, 0.22f, 1.00f);
    return ImVec4(0.72f, 0.72f, 0.70f, 1.00f);
}

ImVec4 HideoutScan颜色(HideoutScan状态 state)
{
    switch (state)
    {
    case HideoutScan状态::已完成: return ImVec4(0.20f, 1.00f, 0.35f, 1.00f);
    case HideoutScan状态::Queued:
    case HideoutScan状态::Scanning: return ImVec4(1.00f, 0.75f, 0.20f, 1.00f);
    case HideoutScan状态::Failed:
    case HideoutScan状态::Unavailable: return ImVec4(1.00f, 0.30f, 0.28f, 1.00f);
    default: return ImVec4(0.62f, 0.62f, 0.60f, 1.00f);
    }
}

std::string HideoutNumber(std::int64_t value)
{
    std::string text = std::to_string(value);
    const std::size_t start = !text.empty() && text.front() == '-' ? 1 : 0;
    for (std::ptrdiff_t position = static_cast<std::ptrdiff_t>(text.size()) - 3; position > static_cast<std::ptrdiff_t>(start); position -= 3)
        text.insert(static_cast<std::size_t>(position), 1, ',');
    return text;
}

std::string HideoutJoin区域s(const std::vector<std::string>& zones)
{
    std::string result;
    for (const std::string& zone : zones)
    {
        if (!result.empty())
            result += ", ";
        result += zone;
    }
    return result;
}

std::string Hideout需求Description(const Hideout需求Info& requirement)
{
    std::ostringstream text;
    switch (requirement.kind)
    {
    case Hideout需求类型::Item:
    case Hideout需求类型::Tool:
        text << requirement.itemName;
        break;
    case Hideout需求类型::Area:
        text << HideoutAreaName(requirement.requiredArea) << " level " << requirement.required等级;
        break;
    case Hideout需求类型::Skill:
        text << (requirement.skillName.empty() ? "Skill" : requirement.skillName) << " level " << requirement.skill等级;
        break;
    case Hideout需求类型::TraderLoyalty:
        text << (requirement.traderId.empty() ? "Trader" : requirement.traderId) << " loyalty " << requirement.loyalty等级;
        break;
    case Hideout需求类型::TraderUnlock:
        text << (requirement.traderId.empty() ? "Trader unlocked" : requirement.traderId);
        break;
    default:
        text << (requirement.runtimeClass.empty() ? Hideout需求类型Name(requirement.kind) : requirement.runtimeClass);
        break;
    }
    return text.str();
}

void HideoutMetricCard(const char* id, const char* label, const std::string& value, const ImVec4& accent, float width)
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(accent.x * 0.12f, accent.y * 0.12f, accent.z * 0.12f, 0.82f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(accent.x, accent.y, accent.z, 0.45f));
    ImGui::BeginChild(id, ImVec2(width, 66.0f), true);
    ImGui::TextDisabled("%s", label);
    ImGui::TextColored(accent, "%s", value.c_str());
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
}

void DrawHideout需求s(const Hideout区域Info& zone)
{
    if (zone.max等级)
    {
        ImGui::TextColored(ImVec4(0.35f, 0.82f, 1.00f, 1.00f), "该区域已达到最高等级。");
        return;
    }
    if (!zone.nextStageValid)
    {
        ImGui::TextDisabled("否 readable next-stage data was found for this zone.");
        return;
    }
    if (zone.requirements.empty())
    {
        ImGui::TextDisabled("下一阶段没有列出的需求。");
        return;
    }

    if (ImGui::BeginTable("##zone需求s", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp |
                                                    ImGuiTableFlags_ScrollY, ImVec2(0.0f, 300.0f)))
    {
        ImGui::TableSetupColumn("状态", ImGuiTableColumnFlags_WidthFixed, 62.0f);
        ImGui::TableSetupColumn("类型", ImGuiTableColumnFlags_WidthFixed, 96.0f);
        ImGui::TableSetupColumn("需求", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("拥有", ImGuiTableColumnFlags_WidthFixed, 62.0f);
        ImGui::TableSetupColumn("需要", ImGuiTableColumnFlags_WidthFixed, 70.0f);
        ImGui::TableHeadersRow();
        for (const Hideout需求Info& requirement : zone.requirements)
        {
            ImGui::Table下一等级Row();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(requirement.fulfilled ? ImVec4(0.20f, 1.00f, 0.35f, 1.00f) : ImVec4(1.00f, 0.48f, 0.25f, 1.00f),
                               "%s", requirement.fulfilled ? "已满足" : "缺少");
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(Hideout需求类型Name(requirement.kind));
            ImGui::TableSetColumnIndex(2);
            const std::string description = Hideout需求Description(requirement);
            ImGui::TextUnformatted(description.c_str());
            if (!requirement.itemTemplateId.empty() && ImGui::IsItemHovered())
                ImGui::SetTooltip("模板：%s\n运行时：%s\n地址：0x%016llX", requirement.itemTemplateId.c_str(), requirement.runtimeClass.c_str(),
                                  static_cast<unsigned long long>(requirement.address));
            ImGui::TableSetColumnIndex(3);
            if (requirement.kind == Hideout需求类型::Item || requirement.kind == Hideout需求类型::Tool)
                ImGui::Text("%d", requirement.currentCount);
            else
                ImGui::TextUnformatted("-");
            ImGui::TableSetColumnIndex(4);
            if (requirement.kind == Hideout需求类型::Item || requirement.kind == Hideout需求类型::Tool)
                ImGui::Text("%d", requirement.requiredCount);
            else
                ImGui::TextUnformatted("-");
        }
        ImGui::EndTable();
    }
}

ImFont* GetSelected雷达Font()
{
    const int fontIndex = std::clamp(radarGlobals::fontIndex, 0, 雷达FontFamilyCount - 1);
    const int weightIndex = radarGlobals::fontBold ? 1 : 0;
    return radarFonts[fontIndex][weightIndex];
}

void Apply雷达WindowSettings(HWND window)
{
    if (window == nullptr)
        return;

    LONG_PTR style = ::GetWindowLongPtrW(window, GWL_STYLE);
    style |= WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    if (globals::appHideTitlebar)
        style &= ~WS_CAPTION;
    else
        style |= WS_CAPTION;

    ::SetWindowLongPtrW(window, GWL_STYLE, style);
    ::SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    ::ShowWindow(window, globals::appMaximizeWindow ? SW_MAXIMIZE : SW_RESTORE);
}

std::string fit雷达否ticeLine(ImFont* font, float fontSize, std::string text, float maxWidth, bool addEllipsis)
{
    const char* suffix = addEllipsis ? "..." : "";
    while (!text.empty() && font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, (text + suffix).c_str()).x > maxWidth)
    {
        std::size_t eraseAt = text.size() - 1;
        while (eraseAt > 0 && (static_cast<unsigned char>(text[eraseAt]) & 0xC0) == 0x80)
            --eraseAt;
        text.erase(eraseAt);
    }
    return text + suffix;
}

std::string wrap雷达否tice(ImFont* font, float fontSize, const std::string& text, float maxWidth)
{
    std::istringstream words(text);
    std::vector<std::string> lines(1);
    std::string word;
    bool truncated = false;

    while (words >> word)
    {
        std::string& line = lines.back();
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, candidate.c_str()).x <= maxWidth)
        {
            line = candidate;
            continue;
        }

        if (line.empty())
        {
            line = fit雷达否ticeLine(font, fontSize, word, maxWidth, false);
            truncated = line != word;
            if (truncated)
                break;
            continue;
        }

        if (lines.size() == 1)
        {
            lines.emplace_back();
            lines.back() = fit雷达否ticeLine(font, fontSize, word, maxWidth, false);
            truncated = lines.back() != word;
            if (truncated)
                break;
            continue;
        }

        truncated = true;
        break;
    }

    if (lines.front().empty())
        return {};
    if (truncated)
        lines.back() = fit雷达否ticeLine(font, fontSize, lines.back(), maxWidth, true);
    return lines.size() == 1 ? lines.front() : lines.front() + "\n" + lines.back();
}

void render雷达否tice()
{
    const std::optional<雷达否tice> notice = LOGS.get雷达否tice(雷达否ticeHoldSeconds + 雷达否ticeFadeSeconds);
    if (!notice || notice->ageSeconds < 0.0 || notice->ageSeconds >= 雷达否ticeHoldSeconds + 雷达否ticeFadeSeconds)
        return;

    ImFont* font = GetSelected雷达Font();
    if (font == nullptr)
        font = ImGui::GetFont();

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float fontSize = font->FontSize;
    const float maxTextWidth = std::max(40.0f, std::min(760.0f, viewport->WorkSize.x - 64.0f));
    const std::string displayText = wrap雷达否tice(font, fontSize, notice->text, maxTextWidth);
    if (displayText.empty())
        return;

    float opacity = 1.0f;
    if (notice->ageSeconds > 雷达否ticeHoldSeconds)
        opacity = 1.0f - static_cast<float>((notice->ageSeconds - 雷达否ticeHoldSeconds) / 雷达否ticeFadeSeconds);

    const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, displayText.c_str());
    const ImVec2 boxSize(textSize.x + 36.0f, textSize.y + 24.0f);
    const ImVec2 boxMin(viewport->WorkPos.x + (viewport->WorkSize.x - boxSize.x) * 0.5f, viewport->WorkPos.y + viewport->WorkSize.y - boxSize.y - 10.0f);
    const ImVec2 boxMax(boxMin.x + boxSize.x, boxMin.y + boxSize.y);
    const ImVec2 textPos(boxMin.x + 18.0f, boxMin.y + 12.0f);
    ImDrawList* drawList = ImGui::GetForegroundDrawList(viewport);
    ImU32 text颜色 = IM_COL32(255, 255, 255, static_cast<int>(255.0f * opacity));

    if (notice->colour == 否tice颜色::RED)
        text颜色 = IM_COL32(255, 62, 68, static_cast<int>(255.0f * opacity));
    else if (notice->colour == 否tice颜色::GREEN)
        text颜色 = IM_COL32(74, 222, 128, static_cast<int>(255.0f * opacity));

    drawList->AddRectFilled(boxMin, boxMax, IM_COL32(54, 5, 9, static_cast<int>(230.0f * opacity)), 9.0f);
    drawList->AddRect(boxMin, boxMax, IM_COL32(255, 44, 55, static_cast<int>(255.0f * opacity)), 9.0f, 0, 2.0f);
    drawList->AddText(font, fontSize, textPos, text颜色, displayText.c_str());
}

void render雷达PlayerCounts()
{
    struct PlayerCounts
    {
        size_t pmcs{};
        size_t playerScavs{};
        size_t scavs{};
        size_t bosses{};
        size_t usecs{};
        size_t blackDivision{};
    } counts;

    const PlayerSnapshot cacheSnapshot = registeredPlayers.getCacheSnapshot();

    for (const Player& player : *cacheSnapshot)
    {
        if (!Utils::valid_pointer(player.instance) || player.isLocal || player.isDead || player.hasExfiled)
        {
            continue;
        }

        if (player.isBlackDivision)
        {
            ++counts.blackDivision;
            continue;
        }

        if (player.isBoss)
        {
            ++counts.bosses;
            continue;
        }

        if (player.isPlayerScav)
        {
            ++counts.playerScavs;
            continue;
        }

        if (player.isAi && player.name == "Usec")
        {
            ++counts.usecs;
            continue;
        }

        if (player.isAi && !player.isBTR)
        {
            ++counts.scavs;
            continue;
        }

        if (player.isPlayer && !player.isAi)
            ++counts.pmcs;
    }

    struct Counter
    {
        size_t count{};
        const char* tooltip{};
        glm::vec4 colour{};
    };

    const Counter counters[] = {
        {counts.pmcs, "PMC Players", coloursGlobals::playerPMC},  {counts.playerScavs, "Player Scav", coloursGlobals::playerScav},
        {counts.scavs, "Scav", coloursGlobals::playerAI},         {counts.bosses, "Boss", coloursGlobals::playerBoss},
        {counts.usecs, "USEC Raiders", coloursGlobals::playerAI}, {counts.blackDivision, "Black Division", coloursGlobals::playerBlackDiv}};

    constexpr float boxWidth = 34.0f;
    constexpr float boxHeight = 28.0f;
    constexpr float boxSpacing = 2.0f;
    constexpr float topMargin = 12.0f;
    constexpr ImU32 boxBackground = IM_COL32(17, 19, 22, 235);
    constexpr ImU32 boxBorder = IM_COL32(71, 74, 74, 235);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const ImVec2 windowPosition = ImGui::GetWindowPos();
    const ImVec2 windowSize = ImGui::GetWindowSize();
    const float totalWidth = (boxWidth * IM_ARRAYSIZE(counters)) + (boxSpacing * (IM_ARRAYSIZE(counters) - 1));
    const float startX = windowPosition.x + ((windowSize.x - totalWidth) * 0.5f);
    const float topY = windowPosition.y + topMargin;

    for (int index = 0; index < IM_ARRAYSIZE(counters); ++index)
    {
        const Counter& counter = counters[index];
        const ImVec2 boxMin(startX + (index * (boxWidth + boxSpacing)), topY);
        const ImVec2 boxMax(boxMin.x + boxWidth, boxMin.y + boxHeight);
        const std::string value = std::to_string(counter.count);
        const ImVec2 textSize = font->CalcTextSizeA(雷达CounterFontSize, FLT_MAX, 0.0f, value.c_str());
        const ImU32 text颜色 = ImColor(counter.colour.x, counter.colour.y, counter.colour.z, counter.colour.w);

        drawList->AddRectFilled(boxMin, boxMax, boxBackground, 3.0f);
        drawList->AddRect(boxMin, boxMax, boxBorder, 3.0f);
        drawList->AddText(font, 雷达CounterFontSize, ImVec2(boxMin.x + ((boxWidth - textSize.x) * 0.5f), boxMin.y + ((boxHeight - textSize.y) * 0.5f)),
                          text颜色, value.c_str());

        if (ImGui::IsMouseHoveringRect(boxMin, boxMax))
        {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(counter.tooltip);
            ImGui::EndTooltip();
        }
    }
}

void renderRosterMismatchWarning()
{
    const PlayerRoster状态 status = registeredPlayers.getRoster状态();
    if (!status.possibleMissingEntities)
        return;

    ImFont* font = GetSelected雷达Font();
    if (font == nullptr)
        font = ImGui::GetFont();

    const std::string text = "POSSIBLE MISSING ENTITIES  Registered: " + std::to_string(status.registeredCount) +
        " | Cached: " + std::to_string(status.cachedRegisteredCount);
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    constexpr float fontSize = 15.0f;
    const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str());
    const ImVec2 boxSize(textSize.x + 24.0f, textSize.y + 14.0f);
    const ImVec2 boxMin(viewport->WorkPos.x + (viewport->WorkSize.x - boxSize.x) * 0.5f, viewport->WorkPos.y + 8.0f);
    const ImVec2 boxMax(boxMin.x + boxSize.x, boxMin.y + boxSize.y);
    const ImVec2 textPosition(boxMin.x + 12.0f, boxMin.y + 7.0f);
    ImDrawList* drawList = ImGui::GetForegroundDrawList(viewport);

    drawList->AddRectFilled(boxMin, boxMax, IM_COL32(48, 32, 3, 238), 5.0f);
    drawList->AddRect(boxMin, boxMax, IM_COL32(255, 184, 46, 255), 5.0f, 0, 2.0f);
    drawList->AddText(font, fontSize, textPosition, IM_COL32(255, 220, 128, 255), text.c_str());
}
} // namespace

// select what window to not close on run
// settings,lootfilters,players,fuser
void closeSettingWindows(std::string dont关闭)
{
    if (dont关闭 != "settings")
        appMenu::appSettings = false;
    if (dont关闭 != "lootfilters")
        appMenu::appLootFilters = false;
    if (dont关闭 != "quests")
        appMenu::appQuests = false;
    if (dont关闭 != "fuser")
        appMenu::app融合器 = false;
    if (dont关闭 != "inputdevice")
        appMenu::appInputDevice = false;
    if (dont关闭 != "watchlist")
        appMenu::appWatchList = false;
}

boneListIndexes IndexToBoneList(int index)
{
    switch (index)
    {
    case 0:
        return boneListIndexes::Pelvis;
    case 1:
        return boneListIndexes::Head;
    case 2:
        return boneListIndexes::Neck;
    case 3:
        return boneListIndexes::Spine;
    case 4:
        return boneListIndexes::LForearm;
    case 5:
        return boneListIndexes::LPalm;
    case 6:
        return boneListIndexes::RForearm;
    case 7:
        return boneListIndexes::RPalm;
    case 8:
        return boneListIndexes::LThigh;
    case 9:
        return boneListIndexes::LFoot;
    case 10:
        return boneListIndexes::RThigh;
    case 11:
        return boneListIndexes::RFoot;
    }
}

bool showResSelectionBox()
{
    if (espGlobals::gameRes.x == 3840 && espGlobals::gameRes.y == 2160)
    {
        espGlobals::gameResInt = RES_3840X2160;
    }
    else if (espGlobals::gameRes.x == 3440 && espGlobals::gameRes.y == 1440)
    {
        espGlobals::gameResInt = RES_3440X1440;
    }
    else if (espGlobals::gameRes.x == 2560 && espGlobals::gameRes.y == 1440)
    {
        espGlobals::gameResInt = RES_1440P;
    }
    else
    {
        espGlobals::gameResInt = RES_1080P;
    }

    // Resolution options
    const char* resolutionOptions[] = {"1920x1080", "2560x1440", "3440x1440", "3840x2160"};

    const float rowStartX = ImGui::GetCursorPosX();
    const float controlX = menuLayout::ControlColumnX(rowStartX, ImGui::GetContentRegionAvail().x);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("游戏分辨率");
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), controlX));
    ImGui::Set下一等级ItemWidth(std::clamp(ImGui::GetContentRegionAvail().x, 120.0f, 220.0f));

    if (ImGui::Combo("##gameResolution", &espGlobals::gameResInt, resolutionOptions, IM_ARRAYSIZE(resolutionOptions)))
    {
        // Update resolution based on selection
        switch (espGlobals::gameResInt)
        {
        case RES_1080P:
            espGlobals::gameRes = {1920, 1080};
            break;

        case RES_1440P:
            espGlobals::gameRes = {2560, 1440};
            break;

        case RES_3440X1440:
            espGlobals::gameRes = {3440, 1440};
            break;

        case RES_3840X2160:
            espGlobals::gameRes = {3840, 2160};
            break;

        default:
            espGlobals::gameResInt = RES_1080P;
            espGlobals::gameRes = {1920, 1080};
            break;
        }
        return true;
    }
    return false;
}

bool LoadTextureFromFile(const char* filename, PDIRECT3DTEXTURE9* out_texture, int* out_width, int* out_height)
{
    // Load texture from disk
    PDIRECT3DTEXTURE9 texture;
    HRESULT hr = D3DXCreateTextureFromFile(g_pd3dDevice, filename, &texture);
    if (hr != S_正常)
        return false;

    // Retrieve description of the texture surface so we can access its size
    D3DSURFACE_DESC my_image_desc;
    texture->Get等级Desc(0, &my_image_desc);
    *out_texture = texture;
    *out_width = (int)my_image_desc.Width;
    *out_height = (int)my_image_desc.Height;
    return true;
}

namespace
{
constexpr double HolidaySleighCycleSeconds = 180.0;
constexpr double HolidaySleighTravelSeconds = 28.0;
constexpr double HolidaySleighFrameSeconds = 0.13;
constexpr float HolidaySleighSourceWidth = 1086.0f;
constexpr float HolidaySleighSourceHeight = 241.0f;
constexpr size_t WaitingSnowflakeCount = 150;
constexpr std::array<int, 6> HolidaySleighResourceIds = {IDR_HOLIDAY_SLEIGH_FRAME_0, IDR_HOLIDAY_SLEIGH_FRAME_1, IDR_HOLIDAY_SLEIGH_FRAME_2,
                                                         IDR_HOLIDAY_SLEIGH_FRAME_3, IDR_HOLIDAY_SLEIGH_FRAME_4, IDR_HOLIDAY_SLEIGH_FRAME_5};

std::array<PDIRECT3DTEXTURE9, HolidaySleighResourceIds.size()> holidaySleighFrames{};

struct WaitingSnowflake
{
    float x = 0.0f;
    float y = 0.0f;
    float speed = 0.0f;
    float drift = 0.0f;
    float radius = 0.0f;
    float phase = 0.0f;
    ImU8 alpha = 0;
};

float SnowRandom(std::uint32_t& state)
{
    state = state * 1664525u + 1013904223u;
    return static_cast<float>((state >> 8) & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

void RenderWaitingSnow(bool active)
{
    static std::array<WaitingSnowflake, WaitingSnowflakeCount> snowflakes{};
    static bool initialized = false;
    static float elapsed = 0.0f;

    if (!active)
    {
        initialized = false;
        elapsed = 0.0f;
        return;
    }

    const ImVec2 windowPosition = ImGui::GetWindowPos();
    const ImVec2 windowSize = ImGui::GetWindowSize();
    if (windowSize.x <= 1.0f || windowSize.y <= 1.0f)
        return;

    if (!initialized)
    {
        std::uint32_t random状态 = 0x534E4F57u;
        for (WaitingSnowflake& snowflake : snowflakes)
        {
            snowflake.x = SnowRandom(random状态) * windowSize.x;
            snowflake.y = SnowRandom(random状态) * windowSize.y;
            snowflake.speed = 22.0f + SnowRandom(random状态) * 42.0f;
            snowflake.drift = 5.0f + SnowRandom(random状态) * 13.0f;
            snowflake.radius = 0.8f + SnowRandom(random状态) * 1.9f;
            snowflake.phase = SnowRandom(random状态) * 6.2831853f;
            snowflake.alpha = static_cast<ImU8>(90.0f + SnowRandom(random状态) * 125.0f);
        }
        initialized = true;
    }

    const float deltaTime = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.05f);
    elapsed += deltaTime;
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->PushClipRect(windowPosition, ImVec2(windowPosition.x + windowSize.x, windowPosition.y + windowSize.y), true);

    const float snowbankDepth = std::clamp(44.0f * globals::appTextScale, 38.0f, 66.0f);
    const float snowbankTop = windowPosition.y + windowSize.y - snowbankDepth;
    const ImU32 snowbank颜色 = IM_COL32(245, 249, 255, 255);
    drawList->AddRectFilled(
        ImVec2(windowPosition.x, snowbankTop),
        ImVec2(windowPosition.x + windowSize.x, windowPosition.y + windowSize.y),
        snowbank颜色);

    for (int moundIndex = 0, x = -28; static_cast<float>(x) < windowSize.x + 50.0f; ++moundIndex, x += 42)
    {
        const float radius = 28.0f + static_cast<float>((moundIndex * 17) % 18);
        const float centreY = snowbankTop + radius * (0.36f + static_cast<float>((moundIndex * 7) % 5) * 0.025f);
        drawList->AddCircleFilled(
            ImVec2(windowPosition.x + static_cast<float>(x), centreY),
            radius,
            snowbank颜色,
            18);
    }

    for (size_t index = 0; index < snowflakes.size(); ++index)
    {
        WaitingSnowflake& snowflake = snowflakes[index];
        snowflake.y += snowflake.speed * deltaTime;
        snowflake.x += std::sin(elapsed * 0.7f + snowflake.phase) * snowflake.drift * deltaTime;

        if (snowflake.y > windowSize.y + snowflake.radius)
        {
            std::uint32_t random状态 = static_cast<std::uint32_t>(index * 2654435761u) ^ static_cast<std::uint32_t>(elapsed * 1000.0f);
            snowflake.x = SnowRandom(random状态) * windowSize.x;
            snowflake.y = -snowflake.radius;
        }
        if (snowflake.x < -snowflake.radius)
            snowflake.x = windowSize.x + snowflake.radius;
        else if (snowflake.x > windowSize.x + snowflake.radius)
            snowflake.x = -snowflake.radius;

        drawList->AddCircleFilled(
            ImVec2(windowPosition.x + snowflake.x, windowPosition.y + snowflake.y),
            snowflake.radius,
            IM_COL32(245, 249, 255, snowflake.alpha),
            8);
    }

    drawList->PopClipRect();
}

void ReleaseHolidaySleighAnimation()
{
    for (PDIRECT3DTEXTURE9& texture : holidaySleighFrames)
    {
        if (texture != nullptr)
        {
            texture->Release();
            texture = nullptr;
        }
    }
}

bool LoadHolidaySleighAnimation()
{
    ReleaseHolidaySleighAnimation();
    HMODULE module = GetModuleHandleW(nullptr);

    for (size_t frameIndex = 0; frameIndex < HolidaySleighResourceIds.size(); ++frameIndex)
    {
        HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(HolidaySleighResourceIds[frameIndex]), MAKEINTRESOURCEW(10));
        if (resource == nullptr)
        {
            ReleaseHolidaySleighAnimation();
            return false;
        }

        HGLOBAL loadedResource = LoadResource(module, resource);
        const void* data = loadedResource != nullptr ? LockResource(loadedResource) : nullptr;
        const DWORD dataSize = SizeofResource(module, resource);
        if (data == nullptr || dataSize == 0 || 失败ED(D3DXCreateTextureFromFileInMemory(g_pd3dDevice, data, dataSize, &holidaySleighFrames[frameIndex])))
        {
            ReleaseHolidaySleighAnimation();
            return false;
        }
    }

    return true;
}

void RenderHolidaySleigh()
{
    if (holidaySleighFrames.front() == nullptr)
        return;

    static const auto animationStarted = std::chrono::steady_clock::now();
    const double elapsedSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - animationStarted).count();
    const double cycleElapsed = std::fmod(elapsedSeconds, HolidaySleighCycleSeconds);
    if (cycleElapsed >= HolidaySleighTravelSeconds)
        return;

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float imageHeight = std::clamp(57.2f * globals::appTextScale, 46.8f, 85.8f);
    const float imageWidth = imageHeight * (HolidaySleighSourceWidth / HolidaySleighSourceHeight);
    const float travelProgress = static_cast<float>(cycleElapsed / HolidaySleighTravelSeconds);
    const float imageX = viewport->WorkPos.x - imageWidth + travelProgress * (viewport->WorkSize.x + imageWidth);
    const float imageY = viewport->WorkPos.y + viewport->WorkSize.y - imageHeight;
    const double animationDuration = HolidaySleighFrameSeconds * static_cast<double>(holidaySleighFrames.size());
    const size_t frameIndex = std::min(static_cast<size_t>(std::fmod(cycleElapsed, animationDuration) / HolidaySleighFrameSeconds), holidaySleighFrames.size() - 1);
    ImDrawList* drawList = ImGui::GetForegroundDrawList(viewport);

    drawList->PushClipRect(viewport->WorkPos, ImVec2(viewport->WorkPos.x + viewport->WorkSize.x, viewport->WorkPos.y + viewport->WorkSize.y), true);
    drawList->AddImage(holidaySleighFrames[frameIndex], ImVec2(imageX, imageY), ImVec2(imageX + imageWidth, imageY + imageHeight));
    drawList->PopClipRect();
}
} // namespace

static glm::vec4* GetMarkerEditor颜色(MarkerCategory category, int player类型)
{
    if (category == MarkerCategory::Player)
    {
        glm::vec4* player颜色s[] = {
            &coloursGlobals::playerPMC,
            &coloursGlobals::playerScav,
            &coloursGlobals::playerAI,
            &coloursGlobals::playerBoss,
            &coloursGlobals::playerBlackDiv,
            &coloursGlobals::playerLocal,
            &coloursGlobals::playerFriendly,
            &coloursGlobals::playerWatched,
            &coloursGlobals::aiBTR
        };
        return player颜色s[std::clamp(player类型, 0, IM_ARRAYSIZE(player颜色s) - 1)];
    }

    switch (category)
    {
    case MarkerCategory::Loot: return &coloursGlobals::valueLoot颜色;
    case MarkerCategory::Quest: return &coloursGlobals::questMarker;
    case MarkerCategory::Exfil: return &coloursGlobals::exfils;
    case MarkerCategory::Grenade: return &coloursGlobals::grenades;
    case MarkerCategory::Tripwire: return &coloursGlobals::tripwires;
    case MarkerCategory::Corpse: return &coloursGlobals::playerCorpse;
    case MarkerCategory::Container: return &coloursGlobals::container颜色;
    case MarkerCategory::GroupLine: return &coloursGlobals::playerGroupLine;
    case MarkerCategory::Crosshair: return &coloursGlobals::crosshair;
    case MarkerCategory::FovCircle: return &coloursGlobals::fovCircle;
    default: return &coloursGlobals::playerPMC;
    }
}

static glm::vec4 GetMarkerEditorExfil颜色(int status, MarkerView view)
{
    switch (status)
    {
    case 1: return view == MarkerView::雷达 ? glm::vec4(0.0f, 1.0f, 0.0f, 1.0f) : glm::vec4(0.2f, 1.0f, 0.2f, 1.0f);
    case 2: return view == MarkerView::雷达 ? glm::vec4(1.0f, 0.0f, 0.0f, 1.0f) : glm::vec4(1.0f, 0.2f, 0.2f, 1.0f);
    case 3: return view == MarkerView::雷达 ? glm::vec4(1.0f, 0.5f, 0.0f, 1.0f) : glm::vec4(1.0f, 0.65f, 0.0f, 1.0f);
    case 4: return glm::vec4(0.85f, 0.35f, 1.0f, 1.0f);
    case 5: return glm::vec4(0.2f, 0.8f, 1.0f, 1.0f);
    default: return coloursGlobals::exfils;
    }
}

static void DrawMarkerEditorPreviewShape(ImDrawList* drawList, const ImVec2& centre, const MarkerViewStyle& view, const MarkerStyle& style, const glm::vec4& colour)
{
    Draw雷达MarkerShape(drawList, centre, -IM_PI * 0.5f, style, view.shape, view.size, colour);
}

static void DrawMarkerEditorCrosshairPreview(ImDrawList* drawList, const ImVec2& centre, const MarkerViewStyle& view, const MarkerStyle& style,
    const glm::vec4& colour)
{
    DrawCrosshairShape(drawList, centre, view, style, colour);
}

static void DrawMarkerEditorPreviewText(ImDrawList* drawList, const ImVec2& position, const MarkerViewStyle& view, const MarkerStyle& style,
    const glm::vec4& marker颜色, const char* text, bool centered = true)
{
    if (!text || text[0] == '\0')
        return;

    const glm::vec4 text颜色 = GetMarkerText颜色(style, marker颜色);
    const ImU32 draw颜色 = ImGui::ColorConvertFloat4ToU32(ImVec4(text颜色.r, text颜色.g, text颜色.b, text颜色.a));
    const ImU32 effect颜色 = ImGui::ColorConvertFloat4ToU32(ImVec4(style.textOutline颜色.r, style.textOutline颜色.g,
        style.textOutline颜色.b, style.textOutline颜色.a * marker颜色.a));
    ImVec2 drawPosition = position;
    if (centered)
        drawPosition.x -= ImGui::GetFont()->CalcTextSizeA(view.fontSize, FLT_MAX, 0.0f, text).x * 0.5f;

    if (style.textShadow)
        drawList->AddText(ImGui::GetFont(), view.fontSize, ImVec2(drawPosition.x + style.shadow偏移量, drawPosition.y + style.shadow偏移量), effect颜色, text);
    if (style.textOutline)
    {
        drawList->AddText(ImGui::GetFont(), view.fontSize, ImVec2(drawPosition.x - 1.0f, drawPosition.y), effect颜色, text);
        drawList->AddText(ImGui::GetFont(), view.fontSize, ImVec2(drawPosition.x + 1.0f, drawPosition.y), effect颜色, text);
        drawList->AddText(ImGui::GetFont(), view.fontSize, ImVec2(drawPosition.x, drawPosition.y - 1.0f), effect颜色, text);
        drawList->AddText(ImGui::GetFont(), view.fontSize, ImVec2(drawPosition.x, drawPosition.y + 1.0f), effect颜色, text);
    }
    drawList->AddText(ImGui::GetFont(), view.fontSize, drawPosition, draw颜色, text);
}

static void DrawMarkerEditorPreviewBackground(ImDrawList* drawList, const ImVec2& minimum, const ImVec2& maximum, MarkerView viewMode)
{
    drawList->PushClipRect(minimum, maximum, true);
    if (viewMode == MarkerView::雷达)
    {
        drawList->AddRectFilled(minimum, maximum, IM_COL32(27, 34, 31, 255));
        for (float x = minimum.x; x < maximum.x; x += 24.0f)
            drawList->AddLine(ImVec2(x, minimum.y), ImVec2(x, maximum.y), IM_COL32(83, 101, 91, 42));
        for (float y = minimum.y; y < maximum.y; y += 24.0f)
            drawList->AddLine(ImVec2(minimum.x, y), ImVec2(maximum.x, y), IM_COL32(83, 101, 91, 42));
        drawList->AddLine(ImVec2(minimum.x - 12.0f, maximum.y - 42.0f), ImVec2(maximum.x + 18.0f, minimum.y + 35.0f), IM_COL32(99, 105, 99, 125), 11.0f);
        drawList->AddLine(ImVec2(minimum.x - 12.0f, maximum.y - 42.0f), ImVec2(maximum.x + 18.0f, minimum.y + 35.0f), IM_COL32(48, 55, 52, 255), 7.0f);
        drawList->AddRectFilled(ImVec2(minimum.x + 18.0f, minimum.y + 20.0f), ImVec2(minimum.x + 82.0f, minimum.y + 60.0f), IM_COL32(49, 59, 55, 255));
        drawList->AddRect(ImVec2(minimum.x + 18.0f, minimum.y + 20.0f), ImVec2(minimum.x + 82.0f, minimum.y + 60.0f), IM_COL32(108, 121, 114, 135));
    }
    else
    {
        const float horizon = minimum.y + (maximum.y - minimum.y) * 0.52f;
        drawList->AddRectFilled(minimum, ImVec2(maximum.x, horizon), IM_COL32(47, 58, 67, 255));
        drawList->AddRectFilled(ImVec2(minimum.x, horizon), maximum, IM_COL32(30, 35, 31, 255));
        drawList->AddCircleFilled(ImVec2(maximum.x - 38.0f, minimum.y + 34.0f), 17.0f, IM_COL32(224, 190, 122, 48), 24);
        drawList->AddRectFilled(ImVec2(minimum.x + 12.0f, horizon - 34.0f), ImVec2(minimum.x + 78.0f, horizon), IM_COL32(24, 29, 32, 255));
        drawList->AddRectFilled(ImVec2(maximum.x - 92.0f, horizon - 50.0f), ImVec2(maximum.x - 20.0f, horizon), IM_COL32(24, 29, 32, 255));
        for (int index = 0; index < 5; ++index)
        {
            const float y = horizon + 18.0f + static_cast<float>(index) * 22.0f;
            drawList->AddLine(ImVec2(minimum.x, y), ImVec2(maximum.x, y), IM_COL32(93, 101, 92, 28));
        }
    }
    drawList->PopClipRect();
}

static void DrawMarkerEditorPlayerPreview(ImDrawList* drawList, const ImVec2& centre, MarkerView viewMode, const MarkerViewStyle& view,
    const MarkerStyle& style, const glm::vec4& colour, int player类型)
{
    const ImU32 player颜色 = ImGui::ColorConvertFloat4ToU32(ImVec4(colour.r, colour.g, colour.b, colour.a));
    const ImU32 reference颜色 = IM_COL32(190, 198, 202, 48);
    if (player类型 == static_cast<int>(PlayerMarker类型::Btr) && viewMode == MarkerView::融合器)
    {
        for (int index = 0; index < 3; ++index)
        {
            const ImVec2 passenger(centre.x - 8.0f + static_cast<float>(index) * 8.0f, centre.y);
            drawList->AddCircleFilled(passenger, 3.5f, IM_COL32(0, 0, 0, 245), 12);
            drawList->AddCircleFilled(passenger, 2.4f, player颜色, 12);
        }
        DrawMarkerEditorPreviewText(drawList, ImVec2(centre.x, centre.y - 28.0f), view, style, colour, "BTR");
        return;
    }

    if (viewMode == MarkerView::雷达)
    {
        const int configuredAimLine = player类型 == 5
            ? radarGlobals::localAimLine
            : (player类型 == 6 ? radarGlobals::friendAimLine : radarGlobals::enemyAimLine);
        if (configuredAimLine > 0 && player类型 != static_cast<int>(PlayerMarker类型::Btr))
        {
            const float previewLength = std::clamp(static_cast<float>(configuredAimLine) * 0.35f, 18.0f, 78.0f);
            drawList->AddLine(centre, ImVec2(centre.x, centre.y - previewLength), player颜色, 2.0f);
        }
        DrawMarkerEditorPreviewShape(drawList, centre, view, style, colour);
        DrawMarkerEditorPreviewText(drawList, ImVec2(centre.x, centre.y + view.size + 8.0f), view, style, colour,
            PlayerMarker类型Name(static_cast<PlayerMarker类型>(player类型)));
        return;
    }

    const float headY = centre.y - 65.0f;
    const float pelvisY = centre.y + 18.0f;
    const ImVec2 head(centre.x, headY);
    const ImVec2 neck(centre.x, headY + 17.0f);
    const ImVec2 pelvis(centre.x, pelvisY);
    const ImVec2 leftHand(centre.x - 30.0f, centre.y - 7.0f);
    const ImVec2 rightHand(centre.x + 30.0f, centre.y - 7.0f);
    const ImVec2 leftFoot(centre.x - 17.0f, centre.y + 68.0f);
    const ImVec2 rightFoot(centre.x + 17.0f, centre.y + 68.0f);

    drawList->AddCircle(head, 9.0f, reference颜色, 18, 1.0f);
    drawList->AddLine(neck, pelvis, reference颜色, 1.0f);
    drawList->AddLine(neck, leftHand, reference颜色, 1.0f);
    drawList->AddLine(neck, rightHand, reference颜色, 1.0f);
    drawList->AddLine(pelvis, leftFoot, reference颜色, 1.0f);
    drawList->AddLine(pelvis, rightFoot, reference颜色, 1.0f);

    if (espGlobals::drawSkeletons)
    {
        drawList->AddCircle(head, 9.0f, player颜色, 18, 1.5f);
        drawList->AddLine(neck, pelvis, player颜色, 1.5f);
        drawList->AddLine(neck, leftHand, player颜色, 1.5f);
        drawList->AddLine(neck, rightHand, player颜色, 1.5f);
        drawList->AddLine(pelvis, leftFoot, player颜色, 1.5f);
        drawList->AddLine(pelvis, rightFoot, player颜色, 1.5f);
    }

    const ImVec2 boxMin(centre.x - 38.0f, headY - 12.0f);
    const ImVec2 boxMax(centre.x + 38.0f, centre.y + 72.0f);
    if (espGlobals::drawBoxPlayers)
    {
        constexpr float corner = 15.0f;
        drawList->AddLine(boxMin, ImVec2(boxMin.x + corner, boxMin.y), player颜色, 1.5f);
        drawList->AddLine(boxMin, ImVec2(boxMin.x, boxMin.y + corner), player颜色, 1.5f);
        drawList->AddLine(ImVec2(boxMax.x, boxMin.y), ImVec2(boxMax.x - corner, boxMin.y), player颜色, 1.5f);
        drawList->AddLine(ImVec2(boxMax.x, boxMin.y), ImVec2(boxMax.x, boxMin.y + corner), player颜色, 1.5f);
        drawList->AddLine(ImVec2(boxMin.x, boxMax.y), ImVec2(boxMin.x + corner, boxMax.y), player颜色, 1.5f);
        drawList->AddLine(ImVec2(boxMin.x, boxMax.y), ImVec2(boxMin.x, boxMax.y - corner), player颜色, 1.5f);
        drawList->AddLine(boxMax, ImVec2(boxMax.x - corner, boxMax.y), player颜色, 1.5f);
        drawList->AddLine(boxMax, ImVec2(boxMax.x, boxMax.y - corner), player颜色, 1.5f);
    }
    if (espGlobals::drawHeadDot)
        drawList->AddCircleFilled(ImVec2(head.x, head.y - 2.0f), (std::max)(2.0f, espGlobals::headDotSize), player颜色, 16);
    if (espGlobals::drawHealthPlayers)
    {
        drawList->AddRectFilled(ImVec2(boxMin.x - 8.0f, boxMin.y), ImVec2(boxMin.x - 4.0f, boxMax.y), IM_COL32(0, 0, 0, 210));
        drawList->AddRectFilled(ImVec2(boxMin.x - 7.0f, boxMin.y + 18.0f), ImVec2(boxMin.x - 5.0f, boxMax.y - 1.0f), IM_COL32(47, 224, 83, 255));
    }
    const std::string playerLabel = std::string(PlayerMarker类型Name(static_cast<PlayerMarker类型>(player类型))) + " [84m]";
    DrawMarkerEditorPreviewText(drawList, ImVec2(centre.x, boxMax.y + 7.0f), view, style, colour, playerLabel.c_str());
}

static void RenderMarkerEditorPanel()
{
    static AppearanceConfig draft = appearanceManager.GetConfig();
    static MarkerCategory category = MarkerCategory::Player;
    static MarkerView viewMode = MarkerView::雷达;
    static int player类型 = 0;
    static int exfilPreview状态 = 1;

    if (category == MarkerCategory::GroupLine)
        category = MarkerCategory::Player;

    if (ImGui::BeginTabBar("##marker类型s", ImGuiTabBarFlags_FittingPolicyScroll))
    {
        for (int index = 0; index < static_cast<int>(MarkerCategory::Count); ++index)
        {
            const MarkerCategory candidate = static_cast<MarkerCategory>(index);
            if (candidate == MarkerCategory::GroupLine)
                continue;
            if (ImGui::BeginTabItem(MarkerCategoryName(candidate)))
            {
                category = candidate;
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }

    MarkerStyle& style = draft.markers[static_cast<size_t>(category)];
    bool changed = false;
    const float previewWidth = 300.0f;
    constexpr float panelHeight = 435.0f;
    ImGui::BeginChild("##markerControls", ImVec2(ImGui::GetContentRegionAvail().x - previewWidth - 10.0f, panelHeight), false);
    const float rowStartX = ImGui::GetCursorPosX();
    const float controlX = rowStartX + 142.0f;
    constexpr float controlWidth = 170.0f;
    const auto beginRow = [&](const char* label)
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine();
        ImGui::SetCursorPosX(controlX);
    };
    const auto colourButton = [&](const char* id, glm::vec4* colour)
    {
        ImGui::PushID(id);
        const bool colourChanged = ImGui::ColorEdit4("##colour", &colour->x,
            ImGuiColorEditFlags_Float | ImGuiColorEditFlags_否Inputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf);
        ImGui::PopID();
        return colourChanged;
    };

    ImGui::TextDisabled("视图");
    if (category == MarkerCategory::Crosshair || category == MarkerCategory::FovCircle)
    {
        viewMode = MarkerView::融合器;
        ImGui::TextUnformatted("仅融合器");
    }
    else
    {
        if (ImGui::RadioButton("雷达", viewMode == MarkerView::雷达))
            viewMode = MarkerView::雷达;
        ImGui::SameLine();
        if (ImGui::RadioButton("融合器", viewMode == MarkerView::融合器))
            viewMode = MarkerView::融合器;
    }

    ImGui::Spacing();
    glm::vec4 exfilPreview颜色 = GetMarkerEditorExfil颜色(exfilPreview状态, viewMode);
    glm::vec4* marker颜色 = GetMarkerEditor颜色(category, player类型);
    if (category == MarkerCategory::Player)
    {
        static constexpr const char* Player类型s[] = {"PMC", "Player scav", "AI", "Boss", "Black Division", "Local player", "Friendly", "Watched", "BTR"};
        beginRow("Player type");
        ImGui::Set下一等级ItemWidth(105.0f);
        ImGui::Combo("##player类型", &player类型, Player类型s, IM_ARRAYSIZE(Player类型s));
        marker颜色 = GetMarkerEditor颜色(category, player类型);
        ImGui::SameLine(0.0f, 8.0f);
        ImGui::TextDisabled("颜色");
        ImGui::SameLine(0.0f, 6.0f);
        changed |= colourButton("player颜色", marker颜色);
    }
    else if (category == MarkerCategory::Exfil)
    {
        static constexpr const char* Exfil状态es[] = {"Default", "Open", "关闭d", "Pending / required", "Secret", "Transit"};
        beginRow("Preview status");
        ImGui::Set下一等级ItemWidth(120.0f);
        ImGui::Combo("##exfil状态", &exfilPreview状态, Exfil状态es, IM_ARRAYSIZE(Exfil状态es));
        exfilPreview颜色 = GetMarkerEditorExfil颜色(exfilPreview状态, viewMode);
        marker颜色 = &exfilPreview颜色;
        ImGui::SameLine(0.0f, 8.0f);
        ImGui::TextDisabled("状态颜色");
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::ColorButton("##exfil状态颜色", ImVec4(marker颜色->r, marker颜色->g, marker颜色->b, marker颜色->a),
            ImGuiColorEditFlags_否Tooltip | ImGuiColorEditFlags_AlphaPreviewHalf);
    }
    else
    {
        beginRow("颜色");
        changed |= colourButton("marker颜色", marker颜色);
    }

    MarkerViewStyle& baseView = GetMarkerViewStyle(style, viewMode);
    PlayerMarkerStyle* playerMarker = category == MarkerCategory::Player
        ? &draft.playerMarkers[static_cast<size_t>(std::clamp(player类型, 0, static_cast<int>(PlayerMarker类型::Count) - 1))]
        : nullptr;
    MarkerViewStyle view = baseView;
    if (playerMarker && viewMode == MarkerView::雷达)
    {
        view.shape = playerMarker->shape;
        view.size = playerMarker->size;
    }
    const bool player融合器 = category == MarkerCategory::Player && viewMode == MarkerView::融合器;
    const bool specializedMarker = player融合器 || category == MarkerCategory::Grenade || category == MarkerCategory::Tripwire ||
        category == MarkerCategory::GroupLine || category == MarkerCategory::FovCircle;
    ImGui::SeparatorText(player融合器 ? "Player ESP" : (category == MarkerCategory::Crosshair ? "Crosshair" : "Marker"));
    if (!specializedMarker)
    {
        static constexpr MarkerShape StandardShapes[] = {MarkerShape::Circle, MarkerShape::Square, MarkerShape::Triangle, MarkerShape::Diamond, MarkerShape::Cross, MarkerShape::X};
        static constexpr MarkerShape BtrShapes[] = {MarkerShape::Circle, MarkerShape::Square, MarkerShape::Triangle, MarkerShape::Diamond, MarkerShape::Cross, MarkerShape::X, MarkerShape::Tank};
        static constexpr MarkerShape CorpseShapes[] = {MarkerShape::Circle, MarkerShape::Square, MarkerShape::Triangle, MarkerShape::Diamond, MarkerShape::Cross, MarkerShape::X, MarkerShape::SkullCrossbones};
        const bool btrMarker = playerMarker && player类型 == static_cast<int>(PlayerMarker类型::Btr);
        const MarkerShape* availableShapes = category == MarkerCategory::Corpse ? CorpseShapes : (btrMarker ? BtrShapes : StandardShapes);
        const int availableShapeCount = category == MarkerCategory::Corpse ? IM_ARRAYSIZE(CorpseShapes) : (btrMarker ? IM_ARRAYSIZE(BtrShapes) : IM_ARRAYSIZE(StandardShapes));
        beginRow("Shape");
        ImGui::Set下一等级ItemWidth(controlWidth);
        if (ImGui::BeginCombo("##shape", MarkerShapeName(view.shape)))
        {
            for (int index = 0; index < availableShapeCount; ++index)
            {
                const MarkerShape candidate = availableShapes[index];
                const bool selected = view.shape == candidate;
                if (ImGui::Selectable(MarkerShapeName(candidate), selected))
                {
                    if (playerMarker)
                        playerMarker->shape = candidate;
                    else
                        baseView.shape = candidate;
                    changed = true;
                }
                if (selected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        beginRow("Size");
        ImGui::Set下一等级ItemWidth(controlWidth);
        changed |= ImGui::SliderFloat("##size", playerMarker ? &playerMarker->size : &baseView.size, 3.0f, 30.0f, "%.1f px");
        if (category != MarkerCategory::Crosshair)
        {
            beginRow("Fill opacity");
            ImGui::Set下一等级ItemWidth(controlWidth);
            changed |= ImGui::SliderFloat("##fill", &style.fillOpacity, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        }
        if (category == MarkerCategory::Crosshair)
        {
            beginRow("Line thickness");
            ImGui::Set下一等级ItemWidth(controlWidth);
            changed |= ImGui::SliderFloat("##outlineThickness", &style.markerOutlineThickness, 0.5f, 5.0f, "%.1f px");
        }
        else
        {
            beginRow("Marker outline");
            changed |= ImGui::Checkbox("##markerOutline", &style.markerOutline);
            if (style.markerOutline)
            {
                beginRow("Outline thickness");
                ImGui::Set下一等级ItemWidth(controlWidth);
                changed |= ImGui::SliderFloat("##outlineThickness", &style.markerOutlineThickness, 0.5f, 5.0f, "%.1f px");
                beginRow("Outline colour");
                changed |= colourButton("outline颜色", &style.markerOutline颜色);
            }
        }
    }
    else if (player融合器)
    {
        PlayerMarkerStyle& silhouetteStyle = draft.playerMarkers[static_cast<size_t>(std::clamp(player类型, 0, static_cast<int>(PlayerMarker类型::Count) - 1))];
        beginRow("Entity silhouette");
        changed |= ImGui::Checkbox("##entitySilhouette", &silhouetteStyle.entitySilhouette);
        if (silhouetteStyle.entitySilhouette)
        {
            beginRow("Model");
            ImGui::Set下一等级ItemWidth(controlWidth);
            int model = static_cast<int>(silhouetteStyle.silhouetteModel);
            if (ImGui::Combo("##silhouetteModel", &model, "经典\0人形\0"))
            {
                silhouetteStyle.silhouetteModel = static_cast<SilhouetteModel>(model);
                changed = true;
            }
            beginRow("Fill opacity");
            ImGui::Set下一等级ItemWidth(controlWidth);
            changed |= ImGui::SliderFloat("##silhouetteOpacity", &silhouetteStyle.silhouetteOpacity, 0.05f, 0.8f, "%.2f");
        }
        ImGui::TextWrapped("经典 uses the original rounded silhouette. 人形 adds shaped limbs, a fitted torso, hands and feet. Both follow projected bones; neither is a hitbox.");
    }
    else if (category == MarkerCategory::Tripwire)
    {
        ImGui::TextWrapped("绊线保留锚点至终点的连线，并显示紧凑的已布设终点标记。");
    }
    else if (category == MarkerCategory::GroupLine)
    {
        ImGui::TextWrapped("玩家小队成员之间仍以连线表示。");
    }
    else if (category == MarkerCategory::FovCircle)
    {
        beginRow("Line thickness");
        ImGui::Set下一等级ItemWidth(controlWidth);
        changed |= ImGui::SliderFloat("##fovThickness", &style.markerOutlineThickness, 0.5f, 5.0f, "%.1f px");
        ImGui::TextWrapped("半径继续跟随瞄准视野（FOV）设置。");
    }
    else
    {
        ImGui::TextWrapped("手雷继续显示雷达危险范围和融合器警告标签。");
    }

    const bool hasLabel = category != MarkerCategory::Crosshair && category != MarkerCategory::FovCircle && category != MarkerCategory::GroupLine;
    if (hasLabel)
    {
        ImGui::SeparatorText("Label");
        if (category == MarkerCategory::Corpse)
        {
            beginRow("Show corpse text");
            changed |= ImGui::Checkbox("##showCorpseText", &baseView.showText);
        }
        if (category != MarkerCategory::Corpse || baseView.showText)
        {
            beginRow("Font size");
            ImGui::Set下一等级ItemWidth(controlWidth);
            changed |= ImGui::SliderFloat("##fontSize", &baseView.fontSize, 8.0f, 32.0f, "%.0f px");
            beginRow("Use marker colour");
            changed |= ImGui::Checkbox("##useMarker颜色", &style.useMarker颜色ForText);
            if (!style.useMarker颜色ForText)
            {
                beginRow("Text colour");
                changed |= colourButton("text颜色", &style.text颜色);
            }
            beginRow("Text outline");
            changed |= ImGui::Checkbox("##textOutline", &style.textOutline);
            beginRow("Text shadow");
            changed |= ImGui::Checkbox("##textShadow", &style.textShadow);
            if (style.textOutline || style.textShadow)
            {
                beginRow("Effect colour");
                changed |= colourButton("effect颜色", &style.textOutline颜色);
            }
            if (style.textShadow)
            {
                beginRow("Shadow offset");
                ImGui::Set下一等级ItemWidth(controlWidth);
                changed |= ImGui::SliderFloat("##shadow偏移量", &style.shadow偏移量, 1.0f, 6.0f, "%.1f px");
            }
        }
    }

    ImGui::Spacing();
    ImGui::SetCursorPosX(controlX);
    if (ImGui::Button("重置", ImVec2(controlWidth, 26.0f)))
    {
        if (playerMarker)
            appearanceManager.重置PlayerMarkerStyle(draft, static_cast<PlayerMarker类型>(player类型));
        else
            appearanceManager.重置Style(draft, category);
        changed = true;
    }
    ImGui::EndChild();

    view = baseView;
    if (playerMarker)
    {
        view.shape = playerMarker->shape;
        view.size = playerMarker->size;
    }

    if (changed)
    {
        if (category == MarkerCategory::Crosshair)
        {
            espGlobals::crosshairSize = static_cast<int>(std::round(view.size));
            if (view.shape == MarkerShape::Circle || view.shape == MarkerShape::Cross)
                espGlobals::crosshair类型 = view.shape == MarkerShape::Cross ? 1 : 0;
        }
        appearanceManager.Apply(draft);
        configManager.SaveConfig();
    }

    ImGui::SameLine();
    ImGui::BeginChild("##markerPreviewPanel", ImVec2(0.0f, panelHeight), true);
    ImGui::TextDisabled("LIVE PRE视图");
    ImGui::Text("%s  /  %s", MarkerCategoryName(category), viewMode == MarkerView::雷达 ? "雷达" : "融合器");
    const ImVec2 canvasMin = ImGui::GetCursorScreenPos();
    const ImVec2 canvasSize(ImGui::GetContentRegionAvail().x, 300.0f);
    const ImVec2 canvasMax(canvasMin.x + canvasSize.x, canvasMin.y + canvasSize.y);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    DrawMarkerEditorPreviewBackground(drawList, canvasMin, canvasMax, viewMode);
    drawList->AddRect(canvasMin, canvasMax, IM_COL32(54, 62, 72, 255), 7.0f);

    const ImVec2 centre((canvasMin.x + canvasMax.x) * 0.5f, canvasMin.y + 132.0f);
    drawList->PushClipRect(canvasMin, canvasMax, true);
    if (category == MarkerCategory::Player)
    {
        DrawMarkerEditorPlayerPreview(drawList, centre, viewMode, view, style, *marker颜色, player类型);
    }
    else if (category == MarkerCategory::Tripwire)
    {
        const ImU32 line颜色 = ImGui::ColorConvertFloat4ToU32(ImVec4(marker颜色->r, marker颜色->g, marker颜色->b, marker颜色->a));
        const ImVec2 start(canvasMin.x + 35.0f, canvasMin.y + 80.0f);
        const ImVec2 end(canvasMax.x - 36.0f, canvasMax.y - 82.0f);
        drawList->AddLine(start, end, line颜色, 2.0f);
        drawList->AddCircleFilled(end, 4.0f, line颜色, 12);
        drawList->AddCircle(end, 5.0f, IM_COL32(0, 0, 0, 220), 12, 1.0f);
        if (viewMode == MarkerView::融合器)
            DrawMarkerEditorPreviewText(drawList, ImVec2(end.x, end.y + 9.0f), view, style, *marker颜色, "TRIPWIRE 18m");
    }
    else if (category == MarkerCategory::Grenade)
    {
        if (viewMode == MarkerView::雷达)
        {
            const ImU32 grenade颜色 = ImGui::ColorConvertFloat4ToU32(ImVec4(marker颜色->r, marker颜色->g, marker颜色->b, marker颜色->a));
            drawList->AddCircleFilled(centre, 5.0f, grenade颜色, 18);
            drawList->AddCircle(centre, 15.0f, grenade颜色, 32, 1.0f);
        }
        else
        {
            DrawMarkerEditorPreviewText(drawList, centre, view, style, *marker颜色, "NADE");
        }
    }
    else if (category == MarkerCategory::GroupLine)
    {
        const ImU32 line颜色 = ImGui::ColorConvertFloat4ToU32(ImVec4(marker颜色->r, marker颜色->g, marker颜色->b, marker颜色->a));
        const ImVec2 start(canvasMin.x + 42.0f, canvasMax.y - 72.0f);
        const ImVec2 end(canvasMax.x - 42.0f, canvasMin.y + 72.0f);
        drawList->AddCircleFilled(start, 5.0f, line颜色, 16);
        drawList->AddCircleFilled(end, 5.0f, line颜色, 16);
        drawList->AddLine(start, end, line颜色, 2.0f);
    }
    else if (category == MarkerCategory::Crosshair)
    {
        DrawMarkerEditorCrosshairPreview(drawList, centre, view, style, *marker颜色);
    }
    else if (category == MarkerCategory::FovCircle)
    {
        const ImU32 ring颜色 = ImGui::ColorConvertFloat4ToU32(ImVec4(marker颜色->r, marker颜色->g, marker颜色->b, marker颜色->a));
        drawList->AddCircle(centre, 68.0f, ring颜色, 64, style.markerOutlineThickness);
    }
    else if (category == MarkerCategory::Exfil)
    {
        static constexpr const char* ExfilPreviewLabels[] = {"EXFIL", "EXFIL [Open]", "EXFIL [关闭d]", "EXFIL [Pending]", "SECRET EXFIL", "TRANSIT"};
        DrawMarkerEditorPreviewShape(drawList, centre, view, style, *marker颜色);
        DrawMarkerEditorPreviewText(drawList, ImVec2(centre.x, centre.y + view.size + 8.0f), view, style, *marker颜色,
            ExfilPreviewLabels[std::clamp(exfilPreview状态, 0, IM_ARRAYSIZE(ExfilPreviewLabels) - 1)]);
    }
    else
    {
        DrawMarkerEditorPreviewShape(drawList, centre, view, style, *marker颜色);
        if (category != MarkerCategory::Corpse || view.showText)
            DrawMarkerEditorPreviewText(drawList, ImVec2(centre.x, centre.y + view.size + 8.0f), view, style, *marker颜色, MarkerCategoryName(category));
    }
    drawList->PopClipRect();
    ImGui::Dummy(canvasSize);

    ImGui::Spacing();
    ImGui::TextWrapped("Preview uses the real marker rules for the selected view. 雷达 and fuser label sizing remain independent.");
    ImGui::EndChild();
}

static void renderMenuSettings()
{
    enum class SettingsPage : int
    {
        App,
        Settings,
        Hideout,
        Appearance,
        Keybinds,
        Updates,
        Advanced
    };

    static SettingsPage activePage = SettingsPage::App;
    static char apiKeyBuffer[256]{};
    static bool apiKeyLoaded = false;
    static bool apiKeyChecked = false;
    static bool apiKeyValid = false;
    static std::string apiKey状态 = "否t checked";
    static std::string apiKeyError;

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    menuLayout::PrepareRightToolbarWindow(globals::settingsWindow, "Meaty 设置", ImVec2(900.0f, 720.0f), globals::appWindowAlpha);
    ImGui::Set下一等级WindowSize(ImVec2(900.0f, 720.0f), ImGuiCond_FirstUseEver);
    ImGui::Set下一等级WindowSizeConstraints(ImVec2(720.0f, 500.0f), ImVec2(viewport->Size.x - 40.0f, viewport->Size.y - 40.0f));

    const ImGuiWindowFlags windowFlags = ImGuiWindowFlags_否Collapse | menuLayout::WidgetMovementFlags(globals::settingsWindow);
    if (!ImGui::Begin("Meaty 设置", &appMenu::appSettings, windowFlags))
    {
        ImGui::End();
        return;
    }

    if (menuLayout::RenderWidgetTitleBarControls(globals::settingsWindow))
        configManager.SaveConfig();

    const auto saveIfChanged = [](bool changed)
    {
        if (changed)
            configManager.SaveConfig();
    };

    ImGui::BeginChild("##settingsNavigation", ImVec2(0.0f, 42.0f), false);

    const auto navigationItem = [&](const char* icon, const char* label, SettingsPage page)
    {
        if (menuLayout::TopTabButton(icon, label, activePage == page))
            activePage = page;
        ImGui::SameLine();
    };

    navigationItem(ICON_FA_DISPLAY, "App", SettingsPage::App);
    navigationItem(ICON_FA_GEARS, "Settings", SettingsPage::Settings);
    navigationItem(ICON_FA_DUMBBELL, "Hideout", SettingsPage::Hideout);
    navigationItem(ICON_FA_PALETTE, "Appearance", SettingsPage::Appearance);
    navigationItem(ICON_FA_KEY, "Keybinds", SettingsPage::Keybinds);
    navigationItem(ICON_FA_ARROWS_ROTATE, "Updates", SettingsPage::Updates);
    navigationItem(ICON_FA_SLIDERS, "Advanced", SettingsPage::Advanced);
    ImGui::EndChild();
    ImGui::BeginChild("##settingsContent", ImVec2(0.0f, 0.0f), false);
    menuLayout::PushContentInset();
    if (activePage == SettingsPage::App)
    {
        const bool dma连接ed = memoryGlobals::dma连接ed.load(std::memory_order_acquire);
        const bool processFound = memoryGlobals::processFound.load(std::memory_order_acquire);
        const bool working = mem.IsInitRunning();
        const bool stopping = mem.Is断开连接Requested();

        if (menuLayout::BeginTwoColumns("##appColumns"))
        {
            menuLayout::下一等级Column();
            if (menuLayout::Section("DMA 连接ion"))
            {
                if (working)
                {
                    ImGui::BeginDisabled();
                    ImGui::Button(stopping ? "正在停止…" : "处理中…", ImVec2(130.0f, 28.0f));
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    if (!stopping && ImGui::Button("断开连接", ImVec2(130.0f, 28.0f)))
                        mem.doDMA断开连接();
                }
                else if (!dma连接ed)
                {
                    if (ImGui::Button("连接", ImVec2(130.0f, 28.0f)))
                        mem.doDMA连接();
                }
                else
                {
                    if (ImGui::Button("断开连接", ImVec2(130.0f, 28.0f)))
                        mem.doDMA断开连接();
                    ImGui::SameLine();
                    if (processFound && ImGui::Button("软重启", ImVec2(130.0f, 28.0f)))
                        registeredPlayers.softRestart();
                }

                if (!dma连接ed)
                {
                    saveIfChanged(menuLayout::ToggleRow("连接 automatically", "auto连接", &memoryGlobals::dmaAuto连接));
                    saveIfChanged(menuLayout::ToggleRow("关闭 connections", "close连接ions", &memoryGlobals::dma关闭All));
                }
                saveIfChanged(menuLayout::ToggleRow("Show connection stats", "showStats", &memoryGlobals::dmaShowStats));
            }

            if (menuLayout::Section("Application"))
            {
                saveIfChanged(menuLayout::SliderFloatRow("Window opacity", "windowAlpha", &globals::appWindowAlpha, 0.25f, 1.0f, "%.2f"));

                bool windowSettingsChanged = false;
                windowSettingsChanged |= menuLayout::ToggleRow("Maximize window", "maximizeWindow", &globals::appMaximizeWindow);
                windowSettingsChanged |= menuLayout::ToggleRow("Hide titlebar", "hideTitlebar", &globals::appHideTitlebar);
                if (windowSettingsChanged)
                {
                    Apply雷达WindowSettings(static_cast<HWND>(viewport->PlatformHandleRaw));
                    configManager.SaveConfig();
                }

                saveIfChanged(menuLayout::ToggleRow("Use Meaty JSON mirror", "useMeatyJsonMirror", &globals::useMeatyJsonMirror));
                ImGui::TextWrapped(
                    "When disabled, item and task JSON is downloaded directly from Tarkov.dev. "
                    "The selected source is used the next time the local JSON cache needs refreshing.");
            }

            if (menuLayout::Section("Web雷达"))
            {
                if (web雷达.IsRunning())
                {
                    if (ImGui::Button("Stop Web雷达", ImVec2(150.0f, 28.0f)))
                        web雷达.Stop();
                    else
                    {
                        ImGui::SameLine();
                        if (ImGui::Button("Web雷达 info", ImVec2(150.0f, 28.0f)))
                            ImGui::OpenPopup("Web雷达 info");
                    }
                }
                else
                {
                    if (ImGui::Button("Start Web雷达", ImVec2(150.0f, 28.0f)))
                    {
                        if (web雷达.Start())
                            ImGui::OpenPopup("Web雷达 info");
                    }
                    const std::string error = web雷达.LastError();
                    if (!error.empty())
                        ImGui::TextWrapped("%s", error.c_str());
                }

                bool privacyEnabled = web雷达.PrivacyEnabled();
                if (menuLayout::ToggleRow("Protect local/friend identities", "web雷达Privacy", &privacyEnabled))
                    web雷达.SetPrivacyEnabled(privacyEnabled);
                ImGui::TextWrapped("When on, Web雷达 hides local and friendly names and excludes their corpses from shared loot and the radar corpse list while sharing.");

                ImGui::Set下一等级WindowSize(ImVec2(460.0f, 0.0f), ImGuiCond_Appearing);
                if (ImGui::BeginPopupModal("Web雷达 info", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
                {
                    ImGui::TextUnformatted("Remote Web雷达 link");
                    ImGui::Separator();
                    const std::string externalLink = web雷达.PublicSharePath();
                    if (!externalLink.empty())
                    {
                        ImGui::TextWrapped("%s", externalLink.c_str());
                        if (ImGui::Button("复制外部链接", ImVec2(160.0f, 28.0f)))
                            ImGui::SetClipboardText(externalLink.c_str());
                    }
                    else
                        ImGui::TextWrapped("%s", web雷达.PublicIp状态().c_str());
                    ImGui::Spacing();
                    ImGui::TextWrapped("远程访问需要通过 8742 端口连接此电脑，或使用 HTTPS 隧道。直接使用 HTTP 会在传输过程中暴露访问令牌。任何获得链接的人都可以查看实时雷达。");
                    if (ImGui::Button("关闭", ImVec2(100.0f, 28.0f)))
                        ImGui::关闭CurrentPopup();
                    ImGui::EndPopup();
                }
            }

            menuLayout::下一等级Column();
            if (menuLayout::Section("雷达 Window"))
            {
                saveIfChanged(menuLayout::SliderFloatRow("雷达 max FPS", "radarMaxFps", &globals::app雷达MaxFPS, 15.0f, 240.0f, "%.0f FPS"));
                saveIfChanged(menuLayout::SliderFloatRow("雷达 text scale", "radarText", &radarGlobals::textScale, 0.75f, 2.0f, "%.2fx"));
                saveIfChanged(menuLayout::SliderFloatRow("雷达 marker scale", "radarMarkers", &radarGlobals::markerScale, 0.75f, 2.0f, "%.2fx"));
                saveIfChanged(menuLayout::ComboToggleRow("雷达 font", "radarFont", &radarGlobals::fontIndex, 雷达FontNames, IM_ARRAYSIZE(雷达FontNames), "Bold",
                                                          &radarGlobals::fontBold));
            }

            if (menuLayout::Section("Game Settings"))
            {
                if (showResSelectionBox())
                    configManager.SaveConfig();
            }
            menuLayout::EndTwoColumns();
        }

        if (menuLayout::Section("Dogtag Cloud API"))
        {
            ImGui::PushStyleColor(ImGuiCol_TextLink, ImVec4(0.30f, 0.68f, 1.00f, 1.00f));
            ImGui::TextLinkOpenURL("在此获取 API 访问密钥", "https://apicloud.meatyradar.co.uk/");
            ImGui::PopStyleColor();

            if (!apiKeyLoaded)
            {
                strncpy_s(apiKeyBuffer, globals::dogTagAPIKey.c_str(), sizeof(apiKeyBuffer) - 1);
                apiKeyLoaded = true;
            }

            ImGui::Set下一等级ItemWidth(-FLT_MIN);
            ImGui::InputText("API 密钥", apiKeyBuffer, IM_ARRAYSIZE(apiKeyBuffer), ImGuiInputTextFlags_Password);
            if (ImGui::Button("保存密钥", ImVec2(120.0f, 28.0f)))
            {
                globals::dogTagAPIKey = apiKeyBuffer;
                g_DogTagAPI.setApiKey(globals::dogTagAPIKey);
                configManager.SaveConfig();
                apiKeyChecked = false;
                apiKey状态 = "Saved â€” not checked";
                apiKeyError.clear();
            }
            ImGui::SameLine();
            if (ImGui::Button("检查状态", ImVec2(120.0f, 28.0f)))
            {
                g_DogTagAPI.setApiKey(apiKeyBuffer);
                apiKeyChecked = true;
                apiKeyValid = false;
                apiKey状态 = "Checking...";
                apiKeyError.clear();
                const auto status = g_DogTagAPI.getKey状态();
                if (status && status->valid)
                {
                    apiKeyValid = true;
                    apiKey状态 = "Active";
                }
                else
                {
                    apiKey状态 = "Invalid, disabled or unavailable";
                    apiKeyError = status && !status->error.empty() ? status->error : "Could not verify the API 密钥.";
                }
            }
            if (!globals::dogTagAPIKey.empty())
            {
                ImGui::SameLine();
                if (ImGui::Button("清除", ImVec2(80.0f, 28.0f)))
                {
                    memset(apiKeyBuffer, 0, sizeof(apiKeyBuffer));
                    globals::dogTagAPIKey.clear();
                    g_DogTagAPI.clearApiKey();
                    configManager.SaveConfig();
                    apiKeyChecked = false;
                    apiKey状态 = "否 key set";
                    apiKeyError.clear();
                }
            }

            const ImVec4 status颜色 = !apiKeyChecked ? ImVec4(1.0f, 0.75f, 0.2f, 1.0f)
                                        : apiKeyValid  ? ImVec4(0.2f, 1.0f, 0.35f, 1.0f)
                                                       : ImVec4(1.0f, 0.25f, 0.25f, 1.0f);
            ImGui::TextColored(status颜色, "状态：%s", apiKey状态.c_str());
            if (!apiKeyError.empty())
                ImGui::TextColored(ImVec4(1.0f, 0.25f, 0.25f, 1.0f), "%s", apiKeyError.c_str());
        }
    }
    else if (activePage == SettingsPage::Updates)
    {
        auto& offsetService = Eft偏移量Service::Instance();
        auto& unity偏移量Service = Unity偏移量Service::Instance();
        const bool eftResolving = offsetService.IsResolving();
        const bool unityResolving = unity偏移量Service.IsResolving();
        const bool resolving = eftResolving || unityResolving;
        const bool dma连接ed = memoryGlobals::dma连接ed.load(std::memory_order_acquire);
        const bool dmaWorking = mem.IsInitRunning();
        const bool dmaOperational = mem.IsDmaOperational();

        if (menuLayout::Section("Full offset scan"))
        {
            ImGui::BeginDisabled(resolving || !dmaOperational || dmaWorking);
            if (ImGui::Button("解析全部偏移量", ImVec2(200.0f, 30.0f)))
                ImGui::OpenPopup("解析全部偏移量?");
            ImGui::EndDisabled();

            if (offsetService.Has解析Log())
            {
                ImGui::SameLine();
                if (ImGui::Button("查看解析日志", ImVec2(160.0f, 30.0f)))
                    ImGui::OpenPopup("完整偏移量扫描日志");
            }

            if (resolving)
                ImGui::TextUnformatted("正在执行完整偏移量扫描…");
            else if (!dmaOperational || dmaWorking)
                ImGui::TextDisabled(dma连接ed ? "请等待目标进程就绪" : "连接 DMA first");

            ImGui::Set下一等级WindowSize(ImVec2(540.0f, 0.0f), ImGuiCond_Appearing);
            if (ImGui::BeginPopupModal("解析全部偏移量?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            {
                ImGui::TextWrapped(
                    "Make sure DMA is connected and EscapeFromTarkov.exe is in a fully loaded active raid. Meaty will use the existing shared DMA session "
                    "to resolve and live-validate the Unity offsets, signature-resolve the IL2CPP 类型Info table, resolve all wanted SDK fields, update "
                    "configs/offsets.json and load everything into memory.");
                ImGui::Spacing();
                if (ImGui::Button("解析", ImVec2(120.0f, 28.0f)))
                {
                    offsetService.Start解析();
                    ImGui::关闭CurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("取消", ImVec2(120.0f, 28.0f)))
                    ImGui::关闭CurrentPopup();
                ImGui::EndPopup();
            }

            ImGui::Set下一等级WindowSize(ImVec2(780.0f, 520.0f), ImGuiCond_Appearing);
            if (ImGui::BeginPopupModal("完整偏移量扫描日志", nullptr, ImGuiWindowFlags_否Resize))
            {
                const std::string resolveLog = offsetService.解析Log();
                if (ImGui::Button("复制日志", ImVec2(120.0f, 28.0f)))
                    ImGui::SetClipboardText(resolveLog.c_str());
                ImGui::SameLine();
                if (ImGui::Button("关闭", ImVec2(120.0f, 28.0f)))
                    ImGui::关闭CurrentPopup();
                ImGui::Spacing();
                ImGui::BeginChild("##full偏移量ScanLog", ImVec2(0.0f, 0.0f), true, ImGuiWindowFlags_HorizontalScrollbar);
                ImGui::TextUnformatted(resolveLog.c_str());
                ImGui::EndChild();
                ImGui::EndPopup();
            }

            const std::string status = offsetService.状态();
            const std::string error = offsetService.LastError();
            ImGui::TextWrapped("完整扫描：%s", status.c_str());
            if (!error.empty())
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.30f, 1.0f), "%s", error.c_str());

            const std::string unity状态 = unity偏移量Service.状态();
            const std::string unityError = unity偏移量Service.LastError();
            ImGui::TextWrapped("Unity 阶段：%s", unity状态.c_str());
            if (!unityError.empty())
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.30f, 1.0f), "%s", unityError.c_str());
            ImGui::TextDisabled("文件：%s", offsetService.FilePath().string().c_str());
        }

        if (menuLayout::Section("Loaded active-raid offsets"))
        {
            const auto unityEntries = unity偏移量Service.Entries();
            if (unityEntries.empty())
                ImGui::TextDisabled("否 active-raid offsets are loaded. Built-in Unity defaults remain active.");
            else
            {
                std::vector<std::string> groups;
                for (const auto& entry : unityEntries)
                    if (std::find(groups.begin(), groups.end(), entry.group) == groups.end())
                        groups.push_back(entry.group);

                for (const auto& group : groups)
                {
                    const auto count = std::count_if(unityEntries.begin(), unityEntries.end(), [&](const auto& entry) { return entry.group == group; });
                    const std::string label = group + " (" + std::to_string(count) + ")###unity偏移量Group_" + group;
                    if (!ImGui::Tree否deEx(label.c_str(), ImGuiTree否deFlags_SpanAvailWidth | ImGuiTree否deFlags_DefaultOpen))
                        continue;

                    const std::string tableId = "##unity偏移量Table_" + group;
                    if (ImGui::BeginTable(tableId.c_str(), 5,
                                          ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_RowBg |
                                              ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp))
                    {
                        ImGui::TableSetupColumn("偏移量", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                        ImGui::TableSetupColumn("数值", ImGuiTableColumnFlags_WidthFixed, 90.0f);
                        ImGui::TableSetupColumn("类型", ImGuiTableColumnFlags_WidthFixed, 70.0f);
                        ImGui::TableSetupColumn("验证", ImGuiTableColumnFlags_WidthFixed, 90.0f);
                        ImGui::TableSetupColumn("方法", ImGuiTableColumnFlags_WidthStretch, 1.8f);
                        ImGui::TableHeadersRow();
                        for (const auto& entry : unityEntries)
                        {
                            if (entry.group != group)
                                continue;
                            ImGui::Table下一等级Row();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::TextUnformatted(entry.name.c_str());
                            ImGui::TableSetColumnIndex(1);
                            ImGui::Text("0x%llX", static_cast<unsigned long long>(entry.value));
                            ImGui::TableSetColumnIndex(2);
                            ImGui::TextUnformatted(entry.kind.c_str());
                            ImGui::TableSetColumnIndex(3);
                            ImGui::TextColored(entry.runtimeValidated ? ImVec4(0.25f, 1.0f, 0.40f, 1.0f) : ImVec4(1.0f, 0.75f, 0.2f, 1.0f),
                                               "%s", entry.runtimeValidated ? "Validated" : "Loaded");
                            ImGui::TableSetColumnIndex(4);
                            ImGui::TextWrapped("%s", entry.method.c_str());
                        }
                        ImGui::EndTable();
                    }
                    ImGui::TreePop();
                }
            }
        }

        if (menuLayout::Section("Loaded EFT SDK offsets"))
        {
            static ImGuiTextFilter offsetFilter;
            static int setAllClassesOpen = -1;
            offsetFilter.Draw("Filter class, group or field", -FLT_MIN);
            const auto entries = offsetService.Entries();

            if (ImGui::Button("全部展开", ImVec2(105.0f, 26.0f)))
                setAllClassesOpen = 1;
            ImGui::SameLine();
            if (ImGui::Button("全部折叠", ImVec2(105.0f, 26.0f)))
                setAllClassesOpen = 0;
            ImGui::SameLine();
            ImGui::TextDisabled("已解析 %zu 个数值", entries.size());

            struct 偏移量ClassGroup
            {
                std::string className;
                std::vector<const Eft偏移量View*> entries;
            };
            std::vector<偏移量ClassGroup> classes;
            for (const auto& entry : entries)
            {
                const std::string key = entry.group + "." + entry.name;
                const std::string target = entry.typeIndex ? entry.className : entry.className + "::" + entry.fieldName;
                if (!offsetFilter.PassFilter(key.c_str()) && !offsetFilter.PassFilter(target.c_str()))
                    continue;

                auto group = std::find_if(classes.begin(), classes.end(), [&](const 偏移量ClassGroup& value)
                {
                    return value.className == entry.className;
                });
                if (group == classes.end())
                {
                    classes.push_back({entry.className, {}});
                    group = std::prev(classes.end());
                }
                group->entries.push_back(&entry);
            }

            for (const auto& offsetClass : classes)
            {
                if (setAllClassesOpen >= 0)
                    ImGui::Set下一等级ItemOpen(setAllClassesOpen == 1, ImGuiCond_Always);
                else if (offsetFilter.IsActive())
                    ImGui::Set下一等级ItemOpen(true, ImGuiCond_Always);

                const std::string classLabel = offsetClass.className + " (" + std::to_string(offsetClass.entries.size()) + ")###eft偏移量Class_" + offsetClass.className;
                if (!ImGui::Tree否deEx(classLabel.c_str(), ImGuiTree否deFlags_SpanAvailWidth))
                    continue;

                const std::string tableId = "##eft偏移量Table_" + offsetClass.className;
                if (ImGui::BeginTable(tableId.c_str(), 4,
                                      ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_RowBg |
                                          ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp))
                {
                    ImGui::TableSetupColumn("偏移量", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                    ImGui::TableSetupColumn("字段", ImGuiTableColumnFlags_WidthStretch, 1.35f);
                    ImGui::TableSetupColumn("数值", ImGuiTableColumnFlags_WidthFixed, 90.0f);
                    ImGui::TableSetupColumn("类型", ImGuiTableColumnFlags_WidthFixed, 70.0f);
                    ImGui::TableHeadersRow();
                    for (const auto* entry : offsetClass.entries)
                    {
                        const std::string key = entry->group + "." + entry->name;
                        ImGui::Table下一等级Row();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted(key.c_str());
                        ImGui::TableSetColumnIndex(1);
                        ImGui::TextUnformatted(entry->typeIndex ? "类型Info table index" : entry->fieldName.c_str());
                        ImGui::TableSetColumnIndex(2);
                        ImGui::Text("0x%llX", static_cast<unsigned long long>(entry->value));
                        ImGui::TableSetColumnIndex(3);
                        ImGui::TextUnformatted(entry->typeIndex ? "类型" : entry->static字段 ? "静态" : "字段");
                    }
                    ImGui::EndTable();
                }
                ImGui::TreePop();
            }
            setAllClassesOpen = -1;

            if (ImGui::Tree否de("原始 offsets.json"))
            {
                const std::string json = offsetService.JsonText();
                if (json.empty())
                    ImGui::TextDisabled("否 offsets.json is loaded yet.");
                else
                {
                    if (ImGui::Button("复制 JSON", ImVec2(110.0f, 26.0f)))
                        ImGui::SetClipboardText(json.c_str());
                    ImGui::BeginChild("##offsetJson", ImVec2(0.0f, 260.0f), true, ImGuiWindowFlags_HorizontalScrollbar);
                    ImGui::TextUnformatted(json.c_str());
                    ImGui::EndChild();
                }
                ImGui::TreePop();
            }
        }
    }
    else if (activePage == SettingsPage::Settings)
    {
        auto& aimviewConfig = g_AimViewWidget.GetConfig();
        if (menuLayout::BeginTwoColumns("##featureColumns"))
        {
            menuLayout::下一等级Column();
            if (menuLayout::Section("雷达 Draw"))
            {
                saveIfChanged(menuLayout::ToggleRow("Grenades", "radarGrenades", &radarGlobals::drawGrenades));
                saveIfChanged(menuLayout::AlignedTogglePairRow("Tripwires", "radarTripwires", &radarGlobals::drawTripwires, "Tripwire lines",
                                                               "radarTripwireLines", &radarGlobals::drawTripwireLine, true, radarGlobals::drawTripwires));
                saveIfChanged(menuLayout::ToggleRow("Loot", "radarLoot", &radarGlobals::drawLoot));
                saveIfChanged(menuLayout::ToggleRow("Quest helper", "radarQuest", &radarGlobals::drawQuestHelper));
                saveIfChanged(menuLayout::AlignedTogglePairRow("Player Equip", "radarPlayerEquip", &radarGlobals::drawPlayerEquip, "Hand Item", "radarHandItem",
                                                               &radarGlobals::drawHandItem, radarGlobals::getPlayerEquip));
                saveIfChanged(menuLayout::ToggleRow("Aim view", "aimView", &aimviewConfig.enabled));
                saveIfChanged(menuLayout::ToggleRow("雷达 min view", "radarMinView", &radarGlobals::minimalView));
            }
            if (menuLayout::Section("雷达 AimLines"))
            {
                saveIfChanged(menuLayout::SliderIntRow("Local length", "localAimLine", &radarGlobals::localAimLine, 4, 500, "%d px"));
                saveIfChanged(menuLayout::SliderIntRow("Friends length", "friendAimLine", &radarGlobals::friendAimLine, 4, 500, "%d px"));
                saveIfChanged(menuLayout::SliderIntRow("Enemies length", "enemyAimLine", &radarGlobals::enemyAimLine, 4, 500, "%d px"));
                saveIfChanged(menuLayout::ToggleFloatSliderRow("Extend aimlines", "aimLineTargets", &radarGlobals::drawAimLineTargets, "Target angle",
                                                               &radarGlobals::aimLineTargetAngle, 1.0f, 20.0f, "%.1fÂ°", true));

                ImGui::BeginDisabled(!radarGlobals::drawAimLineTargets);
                saveIfChanged(menuLayout::SliderIntRow("Looking at you range", "aimTargetRange", &radarGlobals::aimLineTargetMaxDistance, 10, 2000, "%d m"));

                static const char* const aimOverlayAlertOptions[] = {"Off", "All", "Players"};

                saveIfChanged(menuLayout::ComboRow("融合器 edge alert", "aimOverlayAlert", &espGlobals::aimOverlayAlert, aimOverlayAlertOptions,
                                                   IM_ARRAYSIZE(aimOverlayAlertOptions)));
                ImGui::EndDisabled();
            }

            if (menuLayout::Section("雷达 Exfils"))
            {
                saveIfChanged(menuLayout::ToggleRow("Draw extracts", "radarExtracts", &radarGlobals::drawExfils));
                bool radarExfilOptionsChanged = false;
                if (!radarGlobals::drawExfils)
                {
                    radarExfilOptionsChanged |= radarGlobals::drawSecretExfils;
                    radarExfilOptionsChanged |= radarGlobals::drawTransitExfils;
                    radarGlobals::drawSecretExfils = false;
                    radarGlobals::drawTransitExfils = false;
                }
                radarExfilOptionsChanged |=
                    menuLayout::AlignedTogglePairRow("Secret extracts", "radarSecretExtracts", &radarGlobals::drawSecretExfils, "Transits", "radarTransits",
                                                     &radarGlobals::drawTransitExfils, radarGlobals::drawExfils, radarGlobals::drawExfils);
                saveIfChanged(radarExfilOptionsChanged);
            }

            if (menuLayout::Section("Player data"))
            {
                static const char* const tarkovDevDataModes[] = {"PVP", "PVP-SEASONAL"};

                bool changed = menuLayout::ToggleRow("Read Player Equipment", "readPlayerEquipment", &radarGlobals::getPlayerEquip);
                changed |= menuLayout::InlineToggle("Use Tarkov.dev Data", "tarkovDevInfo", &radarGlobals::getPlayerStats);
                ImGui::BeginDisabled(!radarGlobals::getPlayerStats);
                ImGui::SameLine(0.0f, 12.0f);
                ImGui::Set下一等级ItemWidth(145.0f);
                changed |= ImGui::Combo("##tarkovDevDataMode", &radarGlobals::tarkovDevDataMode, tarkovDevDataModes, IM_ARRAYSIZE(tarkovDevDataModes));
                ImGui::EndDisabled();
                saveIfChanged(changed);
            }

            menuLayout::下一等级Column();
            if (menuLayout::Section("ESP Draw & Distances"))
            {
                saveIfChanged(menuLayout::ToggleIntSliderRow("Grenades", "espGrenades", &espGlobals::drawGrenades, "Range", &espGlobals::drawGrenadesDist, 10,
                                                             400, "%d m", true));
                saveIfChanged(menuLayout::ToggleIntSliderRow("Tripwires", "espTripwires", &espGlobals::drawTripwires, "Range", &espGlobals::drawTripwiresDist,
                                                             10, 400, "%d m", true));
                saveIfChanged(
                    menuLayout::ToggleIntSliderRow("Loot", "espLoot", &espGlobals::drawLoot, "Loose", &espGlobals::drawLootDist, 5, 400, "%d m", true));
                ImGui::BeginDisabled(!espGlobals::drawLoot);
                saveIfChanged(menuLayout::RightIntSliderRow("Containers", "espContainersDist", &espGlobals::drawContainerDist, 5, 1000, "%d m"));
                saveIfChanged(menuLayout::RightIntSliderRow("Quest", "espQuestLootDist", &espGlobals::drawQuestLootDist, 5, 1000, "%d m"));
                saveIfChanged(menuLayout::RightIntSliderRow("Wishlist", "espWishlistLootDist", &espGlobals::drawWishlistLootDist, 5, 1000, "%d m"));
                saveIfChanged(menuLayout::RightIntSliderRow("数值", "esp数值LootDist", &espGlobals::draw数值LootDist, 5, 1000, "%d m"));
                ImGui::EndDisabled();
                saveIfChanged(menuLayout::ToggleIntSliderRow("Corpses", "espCorpses", &espGlobals::drawCorpse, "Range", &espGlobals::drawCorpseDist, 5, 400,
                                                             "%d m", true));
                saveIfChanged(menuLayout::ToggleRow("Quest helper", "espQuest", &espGlobals::drawQuestHelper));
            }
            if (menuLayout::Section("ESP Players Draw & Distances"))
            {
                saveIfChanged(menuLayout::AlignedTogglePairRow("Player Equip", "espPlayerEquip", &espGlobals::drawPlayerEquip, "Hand Item", "espHandItem",
                                                               &espGlobals::drawHandItem, radarGlobals::getPlayerEquip));
                saveIfChanged(
                    menuLayout::AlignedTogglePairRow("Boxes", "espBoxes", &espGlobals::drawBoxPlayers, "Skeleton", "espSkeleton", &espGlobals::drawSkeletons));
                saveIfChanged(menuLayout::ToggleFloatSliderRow("Head dot", "espHeadDot", &espGlobals::drawHeadDot, "Size", &espGlobals::headDotSize, 0.5f,
                                                               10.0f, "%.1f", true, true));
                saveIfChanged(menuLayout::LeftLabelRightIntSliderRow("Players Distances", "PMC", "espPmcDist", &espGlobals::drawPmcDist, 10, 1000, "%d m"));
                saveIfChanged(menuLayout::RightIntSliderRow("PScav", "espPScavDist", &espGlobals::drawPScavDist, 10, 1000, "%d m", true));
                saveIfChanged(menuLayout::RightIntSliderRow("Scav", "espScavDist", &espGlobals::drawScavDist, 10, 1000, "%d m", true));
                saveIfChanged(menuLayout::RightIntSliderRow("Boss", "espBossDist", &espGlobals::drawBossDist, 10, 1000, "%d m", true));
                saveIfChanged(menuLayout::RightIntSliderRow("Usec", "espUsecDist", &espGlobals::drawUsecDist, 10, 1000, "%d m", true));
            }
            if (menuLayout::Section("ESP Local"))
            {
                saveIfChanged(menuLayout::ToggleRow("Crosshair", "espCrosshair", &espGlobals::drawCrosshair));
                saveIfChanged(menuLayout::ToggleRow("Draw Fireport Line", "drawFireportLine", &espGlobals::drawFireportLine));
            }

            if (menuLayout::Section("ESP Exfils"))
            {
                saveIfChanged(menuLayout::ToggleRow("Draw extracts", "espExtracts", &espGlobals::drawExfil));
                bool espExfilOptionsChanged = false;
                if (!espGlobals::drawExfil)
                {
                    espExfilOptionsChanged |= espGlobals::drawSecretExfils;
                    espExfilOptionsChanged |= espGlobals::drawTransitExfils;
                    espGlobals::drawSecretExfils = false;
                    espGlobals::drawTransitExfils = false;
                }
                espExfilOptionsChanged |=
                    menuLayout::AlignedTogglePairRow("Secret extracts", "espSecretExtracts", &espGlobals::drawSecretExfils, "Transits", "espTransits",
                                                     &espGlobals::drawTransitExfils, espGlobals::drawExfil, espGlobals::drawExfil);
                saveIfChanged(espExfilOptionsChanged);
                saveIfChanged(menuLayout::SliderIntRow("Extract range", "espExtractRange", &espGlobals::drawExfilDist, 5, 1000, "%d m", espGlobals::drawExfil));
            }
            menuLayout::EndTwoColumns();
        }
    }
    else if (activePage == SettingsPage::Hideout)
    {
        const bool inRaid = IsRaidActiveFor健身房();
        const bool dmaReady = memoryGlobals::dma连接ed.load(std::memory_order_acquire) &&
                              memoryGlobals::processFound.load(std::memory_order_acquire) && !mem.IsInitRunning();
        const 健身房Snapshot state = GYM.GetSnapshot();
        const Hideout概览Snapshot overview = HIDEOUT_OVER视图.GetSnapshot();
        const std::vector<std::int32_t> selectedHideoutArea类型s = HIDEOUT_OVER视图.GetSelectedArea类型s();
        const std::unordered_set<std::int32_t> selectedHideoutAreas(selectedHideoutArea类型s.begin(), selectedHideoutArea类型s.end());
        const std::vector<Hideout还需edItem> selectedHideoutItems = HIDEOUT_OVER视图.GetSelected还需edItems();
        const bool inHideout = state.hideoutAreaValid || Utils::valid_pointer(overview.hideoutController);
        const bool inputDeviceReady = inputDevice.Is连接ed();
        const bool resolverReady = state.resolverReady;
        const bool canEnable自动按压 = dmaReady && inputDeviceReady && !inRaid;

        std::string status = "健身房 自动按压 is off";
        std::string nextAction = Utils::valid_pointer(overview.hideoutController)
            ? "Enable 健身房 自动按压; the Hideout scan has already prepared its controller."
            : "Run 扫描藏身处, then enable 健身房 自动按压.";
        ImVec4 status颜色(0.48f, 0.48f, 0.46f, 1.0f);
        if (!dmaReady)
        {
            status = "健身房 自动按压 unavailable";
            nextAction = "连接 DMA and start Escape from Tarkov.";
            status颜色 = ImVec4(1.00f, 0.75f, 0.20f, 1.00f);
        }
        else if (!inputDeviceReady)
        {
            status = "健身房 自动按压 unavailable";
            nextAction = "连接 MAKCU or Ferrum before enabling 自动按压.";
            status颜色 = ImVec4(1.00f, 0.75f, 0.20f, 1.00f);
        }
        else if (inRaid)
        {
            status = "健身房 自动按压 paused during raids";
            nextAction = "Leave the raid and enter the Hideout.";
            status颜色 = ImVec4(1.00f, 0.25f, 0.25f, 1.00f);
        }
        else if (hideoutGlobals::gymAutoClick && !inHideout)
        {
            status = "Preparing 1/2 - locating the Hideout controller";
            nextAction = "Stay in the Hideout, or run 扫描藏身处 to prepare it immediately.";
            status颜色 = ImVec4(1.00f, 0.75f, 0.20f, 1.00f);
        }
        else if (hideoutGlobals::gymAutoClick && !state.controllerValid)
        {
            status = "Preparing 2/2 - connecting to QTEController";
            nextAction = "Open 调试 to see the 健身房 controller stage.";
            status颜色 = ImVec4(1.00f, 0.75f, 0.20f, 1.00f);
        }
        else if (hideoutGlobals::gymAutoClick && !resolverReady)
        {
            status = "健身房 resolver is not ready";
            nextAction = "Open 调试 to see which live resolver stage is waiting.";
            status颜色 = ImVec4(1.00f, 0.75f, 0.20f, 1.00f);
        }
        else if (hideoutGlobals::gymAutoClick && state.workoutActive)
        {
            status = state.circleScaleValid
                ? (state.autoClick状态.empty() ? "Workout detected - watching the success window" : state.autoClick状态)
                : "Workout detected - resolving the circle scale";
            nextAction = state.circleScaleValid
                ? "Continue the workout; 自动按压 will click once inside the success window."
                : "否 action needed; 自动按压 is resolving the live circle.";
            status颜色 = state.predictedSuccess ? ImVec4(0.20f, 1.00f, 0.35f, 1.00f) : ImVec4(0.35f, 0.82f, 1.00f, 1.00f);
        }
        else if (hideoutGlobals::gymAutoClick && state.spawnedListValid && state.spawnedCount > 0)
        {
            status = "Spawned QTE present - resolving live component";
            nextAction = "调试 shows the spawned object's components and resolution status.";
            status颜色 = ImVec4(1.00f, 0.75f, 0.20f, 1.00f);
        }
        else if (hideoutGlobals::gymAutoClick)
        {
            status = "Armed - waiting for a 健身房 workout";
            nextAction = "Start the workout; 自动按压 is watching the spawned QTE list.";
            status颜色 = ImVec4(0.20f, 1.00f, 0.35f, 1.00f);
        }

        const auto draw状态 = [&]()
        {
            ImGui::TextColored(status颜色, "%s", status.c_str());
            ImGui::TextWrapped("下一等级: %s", nextAction.c_str());
        };

        if (ImGui::BeginTabBar("##hideoutTabs", ImGuiTabBarFlags_FittingPolicyResizeDown))
        {
            if (ImGui::BeginTabItem("概览"))
            {
                if (menuLayout::Section("Hideout Scanner"))
                {
                    const bool scanning = overview.state == HideoutScan状态::Queued || overview.state == HideoutScan状态::Scanning;
                    ImGui::BeginDisabled(inRaid || !dmaReady || scanning);
                    if (ImGui::Button(scanning ? "扫描中…" : "扫描藏身处", ImVec2(150.0f, 0.0f)))
                        HIDEOUT_OVER视图.RequestScan();
                    ImGui::EndDisabled();
                    ImGui::TextColored(HideoutScan颜色(overview.state), "%s", overview.message.c_str());
                    if (!overview.diagnostics.empty() && ImGui::CollapsingHeader("Scanner diagnostics"))
                    {
                        if (ImGui::SmallButton("复制诊断信息"))
                        {
                            std::string diagnosticsText;
                            for (const std::string& line : overview.diagnostics)
                            {
                                diagnosticsText += line;
                                diagnosticsText.push_back('\n');
                            }
                            ImGui::SetClipboardText(diagnosticsText.c_str());
                        }
                        ImGui::SameLine();
                        ImGui::TextDisabled("%zu 行", overview.diagnostics.size());
                        ImGui::BeginChild("##hideoutScannerDiagnostics", ImVec2(0.0f, 220.0f), true, ImGuiWindowFlags_HorizontalScrollbar);
                        for (const std::string& line : overview.diagnostics)
                            ImGui::TextUnformatted(line.c_str());
                        if (scanning)
                            ImGui::SetScrollHereY(1.0f);
                        ImGui::EndChild();
                    }
                }

                if (overview.state == HideoutScan状态::已完成 && !overview.zones.empty())
                {
                    const float cardSpacing = ImGui::GetStyle().ItemSpacing.x;
                    const float cardWidth = (ImGui::GetContentRegionAvail().x - cardSpacing * 3.0f) * 0.25f;
                    HideoutMetricCard("##zonesCard", "ZONES FOUND", HideoutNumber(overview.zones.size()), ImVec4(0.35f, 0.82f, 1.00f, 1.00f), cardWidth);
                    ImGui::SameLine();
                    HideoutMetricCard("##readyCard", "已满足 / MAX", HideoutNumber(overview.ready区域s) + " / " + HideoutNumber(overview.max等级区域s),
                                      ImVec4(0.20f, 1.00f, 0.35f, 1.00f), cardWidth);
                    ImGui::SameLine();
                    HideoutMetricCard("##missingCard", "MISSING ITEMS", HideoutNumber(overview.missingItemCount), ImVec4(1.00f, 0.56f, 0.22f, 1.00f), cardWidth);
                    ImGui::SameLine();
                    HideoutMetricCard("##valueCard", "EST. FLEA VALUE", HideoutNumber(overview.estimatedMissing数值) + " RUB", ImVec4(0.92f, 0.72f, 0.22f, 1.00f), cardWidth);

                    const float requirementProgress = overview.total需求s > 0
                        ? static_cast<float>(overview.fulfilled需求s) / static_cast<float>(overview.total需求s)
                        : 1.0f;
                    const std::string progressText = std::to_string(overview.fulfilled需求s) + " / " + std::to_string(overview.total需求s) + " next-level requirements ready";
                    ImGui::ProgressBar(requirementProgress, ImVec2(-FLT_MIN, 0.0f), progressText.c_str());
                    ImGui::TextDisabled("解析d through GameObjectManager and read %d area entries in %.1f ms.", overview.dictionaryCount, overview.scanMilliseconds);

                    if (ImGui::BeginTabBar("##hideout概览区域Tabs", ImGuiTabBarFlags_FittingPolicyScroll))
                    {
                        if (ImGui::BeginTabItem("摘要"))
                        {
                            if (ImGui::BeginTable("##hideout区域s", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp |
                                                                          ImGuiTableFlags_ScrollY, ImVec2(0.0f, 340.0f)))
                            {
                                ImGui::TableSetupColumn("区域", ImGuiTableColumnFlags_WidthStretch);
                                ImGui::TableSetupColumn("等级", ImGuiTableColumnFlags_WidthFixed, 54.0f);
                                ImGui::TableSetupColumn("下一等级", ImGuiTableColumnFlags_WidthFixed, 54.0f);
                                ImGui::TableSetupColumn("状态", ImGuiTableColumnFlags_WidthStretch);
                                ImGui::TableSetupColumn("需求s", ImGuiTableColumnFlags_WidthFixed, 104.0f);
                                ImGui::TableSetupColumn("下一等级 stage", ImGuiTableColumnFlags_WidthFixed, 76.0f);
                                ImGui::TableHeadersRow();
                                for (const Hideout区域Info& zone : overview.zones)
                                {
                                    const int fulfilled = static_cast<int>(std::count_if(zone.requirements.begin(), zone.requirements.end(),
                                        [](const Hideout需求Info& requirement) { return requirement.fulfilled; }));
                                    ImGui::Table下一等级Row();
                                    ImGui::TableSetColumnIndex(0);
                                    ImGui::TextUnformatted(HideoutAreaName(zone.area类型));
                                    ImGui::TableSetColumnIndex(1);
                                    ImGui::Text("%d", zone.current等级);
                                    ImGui::TableSetColumnIndex(2);
                                    if (zone.max等级) ImGui::TextUnformatted("-"); else ImGui::Text("%d", zone.current等级 + 1);
                                    ImGui::TableSetColumnIndex(3);
                                    ImGui::TextColored(Hideout状态颜色(zone.status), "%s", HideoutArea状态Name(zone.status));
                                    ImGui::TableSetColumnIndex(4);
                                    if (zone.max等级) ImGui::TextUnformatted("已完成");
                                    else ImGui::Text("%d / %d", fulfilled, static_cast<int>(zone.requirements.size()));
                                    ImGui::TableSetColumnIndex(5);
                                    ImGui::TextColored(zone.nextStageValid || zone.max等级 ? ImVec4(0.20f, 1.00f, 0.35f, 1.00f) : ImVec4(1.00f, 0.48f, 0.25f, 1.00f),
                                                       "%s", zone.max等级 ? "MAX" : zone.nextStageValid ? "正常" : "NO DATA");
                                }
                                ImGui::EndTable();
                            }

                            if (ImGui::Tree否de("解析r details"))
                            {
                                if (ImGui::BeginTable("##hideout解析rDetails", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
                                {
                                    健身房AddressRow("HideoutController", overview.hideoutController);
                                    健身房AddressRow("Area dictionary", overview.areasDictionary);
                                    健身房数值Label("Area entries");
                                    ImGui::Text("%d", overview.dictionaryCount);
                                    ImGui::EndTable();
                                }
                                ImGui::TreePop();
                            }
                            ImGui::EndTabItem();
                        }

                        if (ImGui::BeginTabItem("所需物品"))
                        {
                            if (menuLayout::Section("Loot Scan Filter"))
                            {
                                bool filterChanged = menuLayout::ToggleRow("Mark needed items as wanted", "hideout还需edLootFilter", &hideoutGlobals::neededLootFilterEnabled);
                                filterChanged |= menuLayout::颜色Row("Wanted colour", "hideout还需edLoot颜色", (float*)&hideoutGlobals::neededLootFilter颜色);
                                if (filterChanged)
                                    configManager.SaveConfig();

                                ImGui::TextDisabled("Uses %zu item types from %zu selected areas.", selectedHideoutItems.size(), selectedHideoutArea类型s.size());
                                if (overview.neededItems.empty())
                                    ImGui::TextDisabled("Run 扫描藏身处 to populate this filter.");
                            }

                            ImGui::SeparatorText("Areas included in the parts filter");
                            ImGui::TextDisabled("仅勾选你希望收集材料的升级项目。区域选择会保留到程序关闭。");
                            if (ImGui::Button("全选缺少材料的项目"))
                            {
                                for (const Hideout区域Info& zone : overview.zones)
                                {
                                    const bool hasMissingParts = std::any_of(zone.requirements.begin(), zone.requirements.end(), [](const Hideout需求Info& requirement)
                                    {
                                        return (requirement.kind == Hideout需求类型::Item || requirement.kind == Hideout需求类型::Tool) &&
                                            requirement.requiredCount > requirement.currentCount;
                                    });
                                    if (hasMissingParts)
                                        HIDEOUT_OVER视图.SetAreaSelected(zone.area类型, true);
                                }
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("清除 selection"))
                            {
                                for (const std::int32_t area类型 : selectedHideoutArea类型s)
                                    HIDEOUT_OVER视图.SetAreaSelected(area类型, false);
                            }

                            if (ImGui::BeginTable("##hideoutAreaFilterSelection", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame))
                            {
                                int areaColumn = 0;
                                for (const Hideout区域Info& zone : overview.zones)
                                {
                                    const int missingPart类型s = static_cast<int>(std::count_if(zone.requirements.begin(), zone.requirements.end(), [](const Hideout需求Info& requirement)
                                    {
                                        return (requirement.kind == Hideout需求类型::Item || requirement.kind == Hideout需求类型::Tool) &&
                                            requirement.requiredCount > requirement.currentCount;
                                    }));
                                    if (missingPart类型s == 0)
                                        continue;

                                    if (areaColumn % 3 == 0)
                                        ImGui::Table下一等级Row();
                                    ImGui::TableSetColumnIndex(areaColumn % 3);
                                    bool selected = selectedHideoutAreas.contains(zone.area类型);
                                    ImGui::PushID(zone.area类型);
                                    if (ImGui::Checkbox("##selected", &selected))
                                        HIDEOUT_OVER视图.SetAreaSelected(zone.area类型, selected);
                                    ImGui::SameLine();
                                    ImGui::Text("%s", HideoutAreaName(zone.area类型));
                                    ImGui::SameLine();
                                    ImGui::TextDisabled("(%d)", missingPart类型s);
                                    ImGui::PopID();
                                    ++areaColumn;
                                }
                                ImGui::EndTable();
                            }

                            ImGui::SeparatorText("Selected upgrade parts");
                            ImGui::TextDisabled("Shared stash counts are de-duplicated by item ID. 还需 uses the largest shortage across the selected area upgrades.");
                            if (selectedHideoutArea类型s.empty())
                            {
                                ImGui::TextDisabled("Select one or more areas above to populate the parts filter.");
                            }
                            else if (selectedHideoutItems.empty())
                            {
                                ImGui::TextColored(ImVec4(0.20f, 1.00f, 0.35f, 1.00f), "否 missing item or tool requirements were found for the selected upgrades.");
                            }
                            else if (ImGui::BeginTable("##hideout还需edItems", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                                                                   ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY, ImVec2(0.0f, 360.0f)))
                            {
                                ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch);
                                ImGui::TableSetupColumn("已有", ImGuiTableColumnFlags_WidthFixed, 55.0f);
                                ImGui::TableSetupColumn("需要", ImGuiTableColumnFlags_WidthFixed, 68.0f);
                                ImGui::TableSetupColumn("还需", ImGuiTableColumnFlags_WidthFixed, 55.0f);
                                ImGui::TableSetupColumn("跳蚤市场单价", ImGuiTableColumnFlags_WidthFixed, 88.0f);
                                ImGui::TableSetupColumn("预计总价", ImGuiTableColumnFlags_WidthFixed, 96.0f);
                                ImGui::TableSetupColumn("用于", ImGuiTableColumnFlags_WidthStretch);
                                ImGui::TableHeadersRow();
                                for (const Hideout还需edItem& item : selectedHideoutItems)
                                {
                                    const std::int64_t total = static_cast<std::int64_t>(item.still还需ed) * item.marketPrice;
                                    ImGui::Table下一等级Row();
                                    ImGui::TableSetColumnIndex(0);
                                    ImGui::TextUnformatted(item.itemName.c_str());
                                    if (ImGui::IsItemHovered())
                                        ImGui::SetTooltip("Template ID: %s", item.itemTemplateId.c_str());
                                    ImGui::TableSetColumnIndex(1);
                                    ImGui::Text("%d", item.currentCount);
                                    ImGui::TableSetColumnIndex(2);
                                    ImGui::Text("%d", item.requiredCount);
                                    ImGui::TableSetColumnIndex(3);
                                    ImGui::TextColored(ImVec4(1.00f, 0.48f, 0.25f, 1.00f), "%d", item.still还需ed);
                                    ImGui::TableSetColumnIndex(4);
                                    ImGui::Text("%s", item.marketPrice > 0 ? HideoutNumber(item.marketPrice).c_str() : "-");
                                    ImGui::TableSetColumnIndex(5);
                                    ImGui::Text("%s", total > 0 ? HideoutNumber(total).c_str() : "-");
                                    ImGui::TableSetColumnIndex(6);
                                    const std::string zones = HideoutJoin区域s(item.zones);
                                    ImGui::TextWrapped("%s", zones.c_str());
                                }
                                ImGui::EndTable();
                            }
                            ImGui::EndTabItem();
                        }

                        for (const Hideout区域Info& zone : overview.zones)
                        {
                            const std::string tabLabel = std::string(HideoutAreaName(zone.area类型)) + "##zone" + std::to_string(zone.area类型);
                            if (!ImGui::BeginTabItem(tabLabel.c_str()))
                                continue;
                            ImGui::PushID(zone.area类型);
                            ImGui::TextColored(Hideout状态颜色(zone.status), "%s", HideoutArea状态Name(zone.status));
                            ImGui::SameLine();
                            if (zone.max等级)
                                ImGui::Text("| 等级 %d | 已完成", zone.current等级);
                            else
                                ImGui::Text("| 等级 %d -> %d", zone.current等级, zone.current等级 + 1);

                            const int fulfilled = static_cast<int>(std::count_if(zone.requirements.begin(), zone.requirements.end(),
                                [](const Hideout需求Info& requirement) { return requirement.fulfilled; }));
                            const float zoneProgress = zone.requirements.empty() ? (zone.max等级 ? 1.0f : 0.0f)
                                : static_cast<float>(fulfilled) / static_cast<float>(zone.requirements.size());
                            const std::string zoneProgressText = zone.max等级 ? "Maximum level" : std::to_string(fulfilled) + " / " +
                                std::to_string(zone.requirements.size()) + " requirements ready";
                            ImGui::ProgressBar(zoneProgress, ImVec2(-FLT_MIN, 0.0f), zoneProgressText.c_str());

                            DrawHideout需求s(zone);

                            if (ImGui::Tree否de("内存详情"))
                            {
                                if (ImGui::BeginTable("##zoneMemory", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
                                {
                                    健身房AddressRow("Area", zone.area);
                                    健身房AddressRow("Data", zone.data);
                                    健身房AddressRow("等级s", zone.levels);
                                    健身房AddressRow("下一等级 level", zone.next等级);
                                    健身房AddressRow("Stage", zone.stage);
                                    健身房数值Label("Area enum");
                                    ImGui::Text("%d", zone.area类型);
                                    健身房数值Label("状态 enum");
                                    ImGui::Text("%d", zone.status);
                                    ImGui::EndTable();
                                }
                                ImGui::TreePop();
                            }
                            ImGui::PopID();
                            ImGui::EndTabItem();
                        }
                        ImGui::EndTabBar();
                    }
                }
                else if (overview.state == HideoutScan状态::Idle)
                {
                    if (menuLayout::Section("What the scan collects"))
                    {
                        ImGui::BulletText("All Hideout zones, current levels and construction / upgrade states");
                        ImGui::BulletText("The next level for every zone and all readable requirements");
                        ImGui::BulletText("拥有 versus required item counts, with item names and flea estimates");
                        ImGui::BulletText("A combined shopping list shared across every zone upgrade");
                    }
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("健身房"))
            {
                if (ImGui::BeginTabBar("##gymTabs", ImGuiTabBarFlags_FittingPolicyResizeDown))
                {
                    if (ImGui::BeginTabItem("自动按压"))
                    {
                        if (menuLayout::Section("健身房 自动按压"))
                        {
                            ImGui::BeginDisabled(!hideoutGlobals::gymAutoClick && !canEnable自动按压);
                            const bool changed = menuLayout::ToggleRow("Enable 健身房 自动按压", "gym自动按压Enabled", &hideoutGlobals::gymAutoClick);
                            ImGui::EndDisabled();

                            if (changed)
                            {
                                hideoutGlobals::gymEnabled = hideoutGlobals::gymAutoClick;
                                GYM.Configure(hideoutGlobals::gymEnabled, hideoutGlobals::gymAutoClick && inputDeviceReady, inRaid, dmaReady);
                            }

                            ImGui::TextDisabled("Arms a one-click watcher for the next 健身房 QTE. It only clicks when the shrinking circle enters the success window.");
                        }

                        if (menuLayout::Section("状态"))
                        {
                            draw状态();
                            if (ImGui::BeginTable("##gymReadiness", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
                            {
                                健身房StageRow("DMA / game process", dmaReady, true);
                                健身房StageRow("MAKCU / Ferrum", inputDeviceReady, dmaReady);
                                健身房StageRow("Hideout prepared", inHideout, hideoutGlobals::gymAutoClick && dmaReady && inputDeviceReady);
                                健身房StageRow("Live QTE watcher", resolverReady, hideoutGlobals::gymAutoClick && inHideout);
                                ImGui::EndTable();
                            }
                        }

                        ImGui::EndTabItem();
                    }

                    if (ImGui::BeginTabItem("调试"))
                    {
                        draw状态();

                        if (menuLayout::Section("Preparation"))
                        {
                            if (ImGui::BeginTable("##gymPreparation", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
                            {
                                健身房StageRow("DMA / game process", dmaReady, true);
                                健身房StageRow("Input device", inputDeviceReady, dmaReady);
                                健身房StageRow("HideoutController", Utils::valid_pointer(state.hideoutController), hideoutGlobals::gymAutoClick && dmaReady);
                                健身房StageRow("健身房 area", state.hideoutAreaValid && Utils::valid_pointer(state.hideoutController), true);
                                健身房StageRow("QTEController", state.controllerValid, true);
                                健身房StageRow("Circle class", state.shrinkingCircleClassValid, state.typeInfoValid);
                                健身房StageRow("Live QTE list", state.spawnedListValid, state.controllerValid);
                                健身房StageRow("Live QTE resolved", state.workoutActive, true);
                                健身房BoolRow("Scale movement observed", state.circleAnimating);
                                健身房StageRow("Circle scale readable", state.workoutActive && state.circleScaleValid, true);
                                ImGui::EndTable();
                            }
                        }

                        if (menuLayout::Section("Controller chain"))
                        {
                            if (ImGui::BeginTable("##gymControllerChain", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
                            {
                                健身房AddressRow("HideoutController", state.hideoutController);
                                健身房AddressRow("健身房 area", state.hideoutArea);
                                健身房AddressRow("WorkoutBehaviour", state.workoutBehaviour);
                                健身房AddressRow("QTEController", state.qteController);
                                健身房AddressRow("ShrinkingCircle class", state.shrinkingCircleClass);
                                健身房数值Label("QTE templates");
                                ImGui::Text("%d entries / %d action pointers", state.qteTemplateCount, state.qteTemplateCircleActions);
                                健身房数值Label("Template resolver");
                                ImGui::TextWrapped("%s", state.qteTemplate状态.empty() ? "-" : state.qteTemplate状态.c_str());
                                健身房AddressRow("Template action (diagnostic only)", state.templateCircle);
                                健身房AddressRow("Template native component", state.templateNative);
                                健身房数值Label("Component link");
                                ImGui::TextWrapped("%s", state.componentLink状态.empty() ? "Waiting for template" : state.componentLink状态.c_str());
                                健身房数值Label("Component link log");
                                ImGui::TextWrapped("%s", state.componentLinkLog.empty() ? "-" : state.componentLinkLog.c_str());
                                健身房数值Label("QTE data");
                                ImGui::Text("%d records / %d 健身房 / %d events", state.qteDataCount, state.gymQteDataCount, state.quickTimeEventCount);
                                健身房数值Label("QTE data details");
                                ImGui::TextWrapped("%s", state.qteData状态.empty() ? "-" : state.qteData状态.c_str());
                                健身房数值Label("解析r stage");
                                ImGui::TextWrapped("%s", state.controller解析r.empty() ? "-" : state.controller解析r.c_str());
                                ImGui::EndTable();
                            }
                        }

                        if (menuLayout::Section("Live QTE"))
                        {
                            if (ImGui::BeginTable("##gymLiveQte", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
                            {
                                健身房AddressRow("spawnedQtes", state.spawnedQtes);
                                健身房数值Label("Collection type");
                                ImGui::TextUnformatted(state.spawnedCollection类型.empty() ? "-" : state.spawnedCollection类型.c_str());
                                健身房数值Label("Collection layout");
                                ImGui::TextUnformatted(state.spawnedCollectionLayout.empty() ? "-" : state.spawnedCollectionLayout.c_str());
                                健身房数值Label("QTE list entries");
                                ImGui::Text("%d", state.spawnedCount);
                                健身房数值Label("Spawned classes");
                                ImGui::TextWrapped("%s", state.spawnedClassNames.empty() ? "-" : state.spawnedClassNames.c_str());
                                健身房数值Label("Child search");
                                ImGui::TextWrapped("%s", state.childSearch状态.empty() ? "-" : state.childSearch状态.c_str());
                                健身房数值Label("Recent GOM checked");
                                ImGui::Text("%d", state.directObjectScanCount);
                                健身房数值Label("Last update");
                                ImGui::Text("%.1f ms", state.updateMilliseconds);
                                健身房数值Label("Scale sample interval");
                                ImGui::Text("%.1f ms", state.sampleIntervalMilliseconds);
                                健身房BoolRow("Validated component reused", state.liveComponentCached);
                                健身房AddressRow("Live ShrinkingCircleQTE", state.shrinkingCircleValid ? state.shrinkingCircle : 0);
                                健身房数值Label("Live selection");
                                ImGui::TextUnformatted(state.workoutActive ? "解析d from spawned list" : state.spawnedCount > 0 ? "Resolving spawned component" : "否 spawned QTE");
                                健身房数值Label("Circle source");
                                ImGui::TextUnformatted(state.circle解析r.empty() ? "-" : state.circle解析r.c_str());
                                健身房数值Label("Scale source");
                                ImGui::TextUnformatted(state.scale解析r.empty() ? "-" : state.scale解析r.c_str());
                                健身房数值Label("Current scale");
                                if (state.circleScaleValid)
                                    ImGui::Text("%.6f", state.circleScale.x);
                                else
                                    ImGui::TextDisabled("N/A");
                                健身房数值Label("Dynamic outer scale");
                                if (state.outerCircleScaleValid)
                                    ImGui::Text("%.6f, %.6f, %.6f", state.outerCircleScale.x, state.outerCircleScale.y, state.outerCircleScale.z);
                                else
                                    ImGui::TextUnformatted("unavailable");
                                健身房数值Label("Initial outer scale");
                                ImGui::Text("%.6f, %.6f, %.6f", state.initialDynamicOuterScale.x, state.initialDynamicOuterScale.y, state.initialDynamicOuterScale.z);
                                健身房BoolRow("Initial state cached", state.initial状态Cached);
                                健身房数值Label("Dynamic image fill probe");
                                if (state.dynamicImageFillValid)
                                    ImGui::Text("%.6f", state.dynamicImageFill);
                                else
                                    ImGui::TextUnformatted("unavailable");
                                健身房数值Label("Success window");
                                ImGui::Text("%.6f - %.6f", state.successWindowMinimum, state.successWindowMaximum);
                                健身房BoolRow("Calculated window", state.calculatedSuccessWindow);
                                健身房BoolRow("Inside success window", state.predictedSuccess);
                                ImGui::EndTable();
                            }
                        }

                        if (ImGui::CollapsingHeader("Fallback diagnostics"))
                        {
                            if (ImGui::BeginTable("##gymFallback", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
                            {
                                健身房AddressRow("GameObjectManager", state.gameObjectManager);
                                健身房数值Label("GOM objects checked");
                                ImGui::Text("%d", state.directObjectScanCount);
                                健身房数值Label("Worker updates");
                                ImGui::Text("%llu", static_cast<unsigned long long>(state.updateSerial));
                                ImGui::EndTable();
                            }
                        }

                        if (menuLayout::Section("自动按压 activity"))
                        {
                            if (ImGui::BeginTable("##gym自动按压Activity", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
                            {
                                健身房BoolRow("Enabled", state.autoClickEnabled);
                                健身房BoolRow("Input connected", state.inputDevice连接ed);
                                健身房数值Label("Clicks sent");
                                ImGui::Text("%llu", static_cast<unsigned long long>(state.autoClickCount));
                                健身房BoolRow("Last input dispatch succeeded", state.lastAutoClickSucceeded);
                                健身房数值Label("Last scale read to click call");
                                ImGui::Text("%.2f ms", state.lastClickSampleAgeMilliseconds);
                                健身房数值Label("Last click call (includes hold/release)");
                                ImGui::Text("%.1f ms", state.lastClickDurationMilliseconds);
                                健身房数值Label("Current activity");
                                ImGui::TextWrapped("%s", state.autoClick状态.empty() ? "-" : state.autoClick状态.c_str());
                                健身房数值Label("Last click event");
                                ImGui::TextWrapped("%s", state.lastAutoClickEvent.empty() ? "-" : state.lastAutoClickEvent.c_str());
                                健身房数值Label("Last completed circle");
                                ImGui::TextWrapped("%s", state.lastCircleTiming.empty() ? "Waiting for a completed circle" : state.lastCircleTiming.c_str());
                                健身房数值Label("Circle timing log");
                                ImGui::TextWrapped("%s", state.circleTimingLog.empty() ? "Disabled" : state.circleTimingLog.c_str());
                                ImGui::EndTable();
                            }
                        }
                        ImGui::EndTabItem();
                    }
                    ImGui::EndTabBar();
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    else if (activePage == SettingsPage::Appearance)
    {
        if (menuLayout::Section("Appearance Editor"))
            RenderMarkerEditorPanel();

        if (menuLayout::Section("融合器 distance fading"))
        {
            bool fadeChanged = menuLayout::ToggleRow("Enable fading", "fuserDistanceFadeEnabled", &espGlobals::fuserDistanceFadeEnabled);
            fadeChanged |= menuLayout::SliderIntRow("Fade starts", "fuserFadeStartDistance", &espGlobals::fuserFadeStartDistance, 0, 999, "%d m", espGlobals::fuserDistanceFadeEnabled);
            fadeChanged |= menuLayout::SliderIntRow("Fade reaches minimum", "fuserFadeEndDistance", &espGlobals::fuserFadeEndDistance, 1, 1000, "%d m", espGlobals::fuserDistanceFadeEnabled);
            fadeChanged |= menuLayout::SliderIntRow("Minimum opacity", "fuserFadeMinimumOpacity", &espGlobals::fuserFadeMinimumOpacity, 0, 100, "%d%%", espGlobals::fuserDistanceFadeEnabled);

            espGlobals::fuserFadeStartDistance = std::clamp(espGlobals::fuserFadeStartDistance, 0, 999);
            espGlobals::fuserFadeEndDistance = std::clamp(espGlobals::fuserFadeEndDistance, espGlobals::fuserFadeStartDistance + 1, 1000);
            espGlobals::fuserFadeMinimumOpacity = std::clamp(espGlobals::fuserFadeMinimumOpacity, 0, 100);
            saveIfChanged(fadeChanged);
            ImGui::TextDisabled("Players, loot, quests, tripwires and extracts only.");
        }
    }
    else if (activePage == SettingsPage::Keybinds)
    {
        if (menuLayout::Section("Controls"))
        {
            if (keyManager::DrawKeyBindingRow(keyGlobals::aimKey, "Aim key"))
                configManager.SaveConfig();
            if (keyManager::DrawKeyBindingRow(keyGlobals::toggleFollow, "Toggle follow"))
                configManager.SaveConfig();
            if (keyManager::DrawKeyBindingRow(keyGlobals::followPlayerInFov, "Follow player in FOV"))
                configManager.SaveConfig();
            if (keyManager::DrawKeyBindingRow(keyGlobals::battleMode, "Battle mode"))
                configManager.SaveConfig();
            if (keyManager::DrawKeyBindingRow(keyGlobals::toggle雷达MinView, "Toggle radar min view"))
                configManager.SaveConfig();
        }
    }
    else
    {
        if (menuLayout::Section("Advanced DMA Settings"))
        {
            bool changed = false;
            changed |= menuLayout::SliderIntRow("Loot Init Speed", "lootInitSpeed", &memoryGlobals::lootInitSpeed, 1, 5, "%d");
            changed |= menuLayout::SliderIntRow("Loot Update Speed", "lootUpdateSpeed", &memoryGlobals::lootUpdateSpeed, 1, 5, "%d");

            memoryGlobals::lootInitSpeed = std::clamp(memoryGlobals::lootInitSpeed, 1, 5);
            memoryGlobals::lootUpdateSpeed = std::clamp(memoryGlobals::lootUpdateSpeed, 1, 5);

            if (changed)
            {
                memoryGlobals::applyLootUpdateSpeed();
                Loot.requestImmediateRefresh();
                configManager.SaveConfig();
            }

        }

        if (menuLayout::Section("静态 visibility (Factory)"))
        {
            bool changed = false;
            changed |= menuLayout::ToggleRow("Enable collision visibility", "atlasVisibilityEnabled", &atlasVisibilityGlobals::enabled);

            ImGui::BeginDisabled(!atlasVisibilityGlobals::enabled);
            changed |= menuLayout::SliderIntRow("Maximum range", "atlasVisibilityRange", &atlasVisibilityGlobals::maxDistance, 10, 500, "%d m");
            ImGui::EndDisabled();

            ImGui::TextDisabled("%s", atlasVisibility.get状态Text().c_str());
            saveIfChanged(changed);
        }
    }

    menuLayout::PopContentInset();
    ImGui::EndChild();
    ImGui::End();
}

std::string formatDataRate(size_t bytes)
{
    const char* suffix[] = {"B/s", "KB/s", "MB/s", "GB/s", "TB/s"};
    size_t i = 0;
    double dblBytes = static_cast<double>(bytes);

    while (dblBytes >= 1024 && i < 4)
    {
        dblBytes /= 1024;
        i++;
    }

    char formatted[32];
    snprintf(formatted, sizeof(formatted), "%.2f %s", dblBytes, suffix[i]);
    return std::string(formatted);
}

static void renderBottomInfo()
{
    // view port
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const bool waitingSnowVisible = !appGlobals::run雷达.load(std::memory_order_acquire);
    if (waitingSnowVisible)
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.02f, 0.03f, 0.05f, 1.0f));

    // Render our app version always
    ImGui::SetCursorPos(ImVec2(viewport->Size.x - 150, viewport->Size.y - 30));
    ImGui::Text("MeatyEFT: %s", globals::appVersion);

    // Render DMA Stats if selected
    // Data
    if (memoryGlobals::dmaShowStats)
    {
        ImGui::SetCursorPos(ImVec2(viewport->Size.x - viewport->Size.x + 20, viewport->Size.y - 30));
        ImGui::Text(mem.GetTrafficStatsString().c_str());
    }

    if (waitingSnowVisible)
        ImGui::PopStyleColor();
}
// Helper function to convert Message等级 to string
std::string message等级ToString(Message等级 level)
{
    switch (level)
    {
    case Message等级::INFO:
        return "INFO";
    case Message等级::NOTICE:
        return "NOTICE";
    case Message等级::WARN:
        return "WARN";
    case Message等级::ERR:
        return "ERROR";
    default:
        return "UNKNOWN";
    }
}

int Count否nZeroEntries(const uint64_t* buffer, int size)
{
    int count = 0;
    for (int i = 0; i < size; ++i)
    {
        if (buffer[i] != 0)
        {
            ++count;
        }
    }
    return count;
}

// Function to convert glm::mat4 to string
std::string Mat4ToString(const glm::highp_mat4& mat)
{
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2);
    for (int i = 0; i < 4; ++i)
    {
        const glm::vec4& row = glm::row(mat, i);
        oss << "[" << row.x << ", " << row.y << ", " << row.z << ", " << row.w << "]\n";
    }
    return oss.str();
}

// Function to display matrix as tooltip in ImGui
void ShowMatrixTooltip(const glm::highp_mat4& mat)
{
    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(Mat4ToString(mat).c_str());
        ImGui::EndTooltip();
    }
}

// helpers for debug camera
static const char* BoolText(bool v)
{
    return v ? "TRUE" : "FALSE";
}

static void 调试TextBool(const char* label, bool value)
{
    ImGui::Text("%s: %s", label, BoolText(value));
}

static void 调试TextPtr(const char* label, uint64_t ptr)
{
    const bool valid = Utils::valid_pointer(ptr);

    ImGui::Text("%s: 0x%llX  [%s]", label, static_cast<unsigned long long>(ptr), valid ? "VALID" : "INVALID");
}

static bool 调试MatrixLooksValid(const glm::highp_mat4& m)
{
    constexpr float kMaxElement数值 = 100000.0f;
    constexpr float k否nZeroEpsilon = 0.00001f;
    std::array<bool, 4> populatedColumns{};
    std::array<bool, 4> populatedRows{};

    for (int c = 0; c < 4; ++c)
    {
        for (int r = 0; r < 4; ++r)
        {
            const float v = m[c][r];

            if (!std::isfinite(v))
                return false;

            const float av = std::fabs(v);

            if (av > kMaxElement数值)
                return false;

            if (av > k否nZeroEpsilon)
            {
                populatedColumns[static_cast<std::size_t>(c)] = true;
                populatedRows[static_cast<std::size_t>(r)] = true;
            }
        }
    }

    return std::all_of(populatedColumns.begin(), populatedColumns.end(), [](bool populated) { return populated; }) &&
           std::all_of(populatedRows.begin(), populatedRows.end(), [](bool populated) { return populated; });
}

static void 调试Matrix摘要(const char* label, const glm::highp_mat4& m)
{
    const bool valid = 调试MatrixLooksValid(m);

    ImGui::Text("%s: %s  (hover)", label, valid ? "VALID" : "INVALID");

    if (ImGui::IsItemHovered())
        ShowMatrixTooltip(m);
}

static void render调试Window()
{
    enum class 调试Page : int
    {
        概览,
        Console,
        Performance,
        Memory,
        Map,
        Support
    };
    static 调试Page activePage = 调试Page::概览;
    std::string windowNameMain = "调试";
    const ImGuiWindowFlags flagss = ImGuiWindowFlags_否Collapse | menuLayout::WidgetMovementFlags(globals::debugWindow);

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    menuLayout::PrepareRightToolbarWindow(globals::debugWindow, windowNameMain.c_str(), ImVec2(980.0f, 680.0f), globals::appWindowAlpha);
    ImGui::Set下一等级WindowSize(ImVec2(980.0f, 680.0f), ImGuiCond_FirstUseEver);
    ImGui::Set下一等级WindowSizeConstraints(ImVec2(720.0f, 480.0f), ImVec2(viewport->Size.x - 40.0f, viewport->Size.y - 40.0f));

    if (ImGui::Begin(windowNameMain.c_str(), &appMenu::widget调试, flagss))
    {
        if (menuLayout::RenderWidgetTitleBarControls(globals::debugWindow))
            configManager.SaveConfig();

        ImGui::BeginChild("##debugNavigation", ImVec2(0.0f, 42.0f), false);
        const auto nav = [&](const char* icon, const char* label, 调试Page page)
        {
            if (menuLayout::TopTabButton(icon, label, activePage == page))
                activePage = page;
            ImGui::SameLine();
        };
        nav(ICON_FA_HEART_PULSE, "概览", 调试Page::概览);
        nav(ICON_FA_TERMINAL, "Console", 调试Page::Console);
        nav(ICON_FA_GAUGE, "Performance", 调试Page::Performance);
        nav(ICON_FA_DATABASE, "Modules", 调试Page::Memory);
        nav(ICON_FA_MAP, "Map", 调试Page::Map);
        nav(ICON_FA_HEADSET, "Support", 调试Page::Support);
        ImGui::EndChild();
        ImGui::BeginChild("##debugContent", ImVec2(0.0f, 0.0f), false);
        menuLayout::PushContentInset();
        if (activePage == 调试Page::概览)
        {
            static SupportHealthSnapshot health;
            static auto lastHealthRefresh = std::chrono::steady_clock::time_point{};
            const auto now = std::chrono::steady_clock::now();

            if (lastHealthRefresh == std::chrono::steady_clock::time_point{} || now - lastHealthRefresh >= std::chrono::milliseconds(500))
            {
                health = CaptureSupportHealthSnapshot();
                lastHealthRefresh = now;
            }

            const bool healthy = health.errorCount == 0 && health.warningCount == 0;
            const ImVec4 headline颜色 = health.errorCount > 0   ? ImVec4(1.0f, 0.30f, 0.30f, 1.0f)
                                          : health.warningCount > 0 ? ImVec4(1.0f, 0.72f, 0.20f, 1.0f)
                                                                    : ImVec4(0.35f, 0.90f, 0.45f, 1.0f);

            ImGui::TextColored(headline颜色, healthy ? "All active systems look healthy" : "%zu error(s), %zu warning(s)", health.errorCount,
                               health.warningCount);
            ImGui::TextDisabled("This page is a quick health check. Modules contains the detailed live views; Support creates a complete report.");
            ImGui::Spacing();

            if (ImGui::BeginTable("##debugHealth概览", 3,
                                  ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
            {
                ImGui::TableSetupColumn("Module", ImGuiTableColumnFlags_WidthFixed, 150.0f);
                ImGui::TableSetupColumn("状态", ImGuiTableColumnFlags_WidthFixed, 130.0f);
                ImGui::TableSetupColumn("Details", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableHeadersRow();

                for (const SupportHealthItem& item : health.items)
                {
                    ImVec4 colour(0.60f, 0.62f, 0.68f, 1.0f);
                    if (item.level == SupportHealth等级::Good)
                        colour = ImVec4(0.35f, 0.90f, 0.45f, 1.0f);
                    else if (item.level == SupportHealth等级::Warning)
                        colour = ImVec4(1.0f, 0.72f, 0.20f, 1.0f);
                    else if (item.level == SupportHealth等级::Error)
                        colour = ImVec4(1.0f, 0.30f, 0.30f, 1.0f);

                    ImGui::Table下一等级Row();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted(item.module.c_str());
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextColored(colour, "%s", item.status.c_str());
                    ImGui::TableSetColumnIndex(2);
                    ImGui::TextUnformatted(item.detail.c_str());
                }

                ImGui::EndTable();
            }

            ImGui::Spacing();
            ImGui::SeparatorText("Where to look next");
            if (ImGui::Button("Open module diagnostics"))
                activePage = 调试Page::Memory;
            ImGui::SameLine();
            if (ImGui::Button("Open performance timings"))
                activePage = 调试Page::Performance;
            ImGui::SameLine();
            if (ImGui::Button("Create support report"))
                activePage = 调试Page::Support;

            ImGui::Spacing();
            ImGui::TextDisabled("Slow DMA and task timings are retained in Performance without being printed as warning spam.");
        }
        if (activePage == 调试Page::Console)
        {
            static bool showInfo = true;
            static bool show否tice = true;
            static bool showWarn = true;
            static bool showError = true;
            static bool pauseConsole = false;
            static bool autoScroll = true;
            static ImGuiTextFilter consoleFilter;
            static std::vector<Message> displayMessages;

            if (!pauseConsole || displayMessages.empty())
                displayMessages = LOGS.getMessages();

            std::size_t infoCount = 0;
            std::size_t noticeCount = 0;
            std::size_t warnCount = 0;
            std::size_t errorCount = 0;

            for (const Message& message : displayMessages)
            {
                switch (message.level)
                {
                case Message等级::INFO:
                    ++infoCount;
                    break;
                case Message等级::NOTICE:
                    ++noticeCount;
                    break;
                case Message等级::WARN:
                    ++warnCount;
                    break;
                case Message等级::ERR:
                    ++errorCount;
                    break;
                }
            }

            ImGui::Checkbox("Info", &showInfo);
            ImGui::SameLine();
            ImGui::Checkbox("否tices", &show否tice);
            ImGui::SameLine();
            ImGui::Checkbox("Warnings", &showWarn);
            ImGui::SameLine();
            ImGui::Checkbox("Errors", &showError);
            ImGui::SameLine();
            ImGui::Checkbox("Pause", &pauseConsole);
            ImGui::SameLine();
            ImGui::Checkbox("Auto-scroll", &autoScroll);

            bool logSlowTimings = PerfMonitor::Instance().IsConsoleLoggingEnabled();
            if (ImGui::Checkbox("Print slow timings", &logSlowTimings))
                PerfMonitor::Instance().SetConsoleLoggingEnabled(logSlowTimings);

            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip("Off by default. Timing events are still captured in Performance and support reports.");

            consoleFilter.Draw("Filter", 260.0f);
            ImGui::SameLine();

            if (ImGui::Button("清除 Console"))
            {
                LOGS.clearLog();
                displayMessages.clear();
            }

            ImGui::Text("%zu info  |  %zu notices  |  %zu warnings  |  %zu errors  |  %zu retained", infoCount, noticeCount, warnCount, errorCount,
                        displayMessages.size());

            const std::string logPath = LOGS.getErrorLogPath().string();
            ImGui::TextDisabled("Saved automatically: %s", logPath.empty() ? "<log path unavailable>" : logPath.c_str());

            ImGui::Separator();

            if (ImGui::BeginTable("调试Table", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV, ImVec2(0.0f, 0.0f)))
            {
                ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed, 70.0f);
                ImGui::TableSetupColumn("等级", ImGuiTableColumnFlags_WidthFixed, 70.0f);
                ImGui::TableSetupColumn("Message", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableHeadersRow();

                for (const Message& message : displayMessages)
                {
                    bool visible = false;
                    ImVec4 colour{};

                    switch (message.level)
                    {
                    case Message等级::INFO:
                        visible = showInfo;
                        colour = ImVec4(0.88f, 0.90f, 0.94f, 1.0f);
                        break;
                    case Message等级::NOTICE:
                        visible = show否tice;
                        if (message.notice颜色 == 否tice颜色::RED)
                            colour = ImVec4(1.0f, 0.22f, 0.26f, 1.0f);
                        else if (message.notice颜色 == 否tice颜色::GREEN)
                            colour = ImVec4(0.29f, 0.87f, 0.50f, 1.0f);
                        else
                            colour = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
                        break;
                    case Message等级::WARN:
                        visible = showWarn;
                        colour = ImVec4(1.0f, 0.75f, 0.20f, 1.0f);
                        break;
                    case Message等级::ERR:
                        visible = showError;
                        colour = ImVec4(1.0f, 0.32f, 0.32f, 1.0f);
                        break;
                    }

                    if (!visible || !consoleFilter.PassFilter(message.text.c_str()))
                        continue;

                    ImGui::Table下一等级Row();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("%.2fs", message.timestamp);

                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextColored(colour, "%s", message等级ToString(message.level).c_str());

                    ImGui::TableSetColumnIndex(2);
                    ImGui::TextColored(colour, "%s", message.text.c_str());
                }

                if (autoScroll && !pauseConsole)
                    ImGui::SetScrollHereY(1.0f);

                ImGui::EndTable();
            }
        }
        if (activePage == 调试Page::Performance)
        {
            static bool freezeRecent = false;
            static bool newestFirst = true;
            static std::vector<PerfSample> recentSamples;
            static std::vector<PerfMetricSnapshot> topTasks;
            static std::vector<PerfMetricSnapshot> topDma;
            static MemoryTrafficStats traffic{};
            static Dx融合器PerformanceSnapshot fuserPerformance{};
            static PlayerSnapshotTelemetry playerTelemetry{};
            static CameraManagerSnapshot cameraProjection;
            static double cameraAgeMs = -1.0;
            static auto lastRefresh = std::chrono::steady_clock::time_point{};

            const auto now = std::chrono::steady_clock::now();

            if (lastRefresh == std::chrono::steady_clock::time_point{} || now - lastRefresh >= std::chrono::milliseconds(250))
            {
                topTasks = PerfMonitor::Instance().GetTopMetrics("task.", 5);
                topDma = PerfMonitor::Instance().GetTopMetrics("dma.", 5);
                traffic = mem.GetTrafficStats();
                fuserPerformance = g_DxWindow.GetPerformanceSnapshot();
                playerTelemetry = registeredPlayers.getSnapshotTelemetry();
                cameraProjection = cameraManagerTest.snapshot();

                cameraAgeMs = -1.0;
                if (cameraProjection && cameraProjection->publishedAt != std::chrono::steady_clock::time_point{})
                {
                    cameraAgeMs = std::chrono::duration<double, std::milli>(now - cameraProjection->publishedAt).count();
                }

                if (!freezeRecent)
                    recentSamples = PerfMonitor::Instance().GetRecent();

                lastRefresh = now;
            }

            const bool schedulerRunning = appGlobals::runThreads.load(std::memory_order_acquire);
            const bool dmaReady = mem.IsDmaOperational();
            const double peakMs = PerfMonitor::Instance().GetPeakMs();
            const std::string peakName = PerfMonitor::Instance().GetPeakName();
            const std::string peakDetail = PerfMonitor::Instance().GetPeakDetail();

            ImGui::TextColored(schedulerRunning ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) : ImVec4(0.95f, 0.55f, 0.25f, 1.0f), "Scheduler: %s",
                               schedulerRunning ? "RUNNING" : "IDLE");

            ImGui::SameLine();
            ImGui::TextColored(dmaReady ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) : ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "DMA: %s", dmaReady ? "已满足" : "NOT 已满足");

            ImGui::SameLine();
            ImGui::Text("Read %.0f ops/s | %.0f requests/s | %s", traffic.readOperationsPerSecond, traffic.readRequestsPerSecond,
                        formatDataRate(static_cast<std::size_t>(traffic.readBytesRequestedPerSecond)).c_str());

            ImGui::Text("Peak: %.1f ms%s%s", peakMs, peakName.empty() ? "" : " | ", peakName.empty() ? "" : peakName.c_str());

            if (!peakDetail.empty())
            {
                ImGui::SameLine();
                ImGui::TextDisabled("(%s)", peakDetail.c_str());
            }

            if (ImGui::Button("重置 performance history"))
            {
                PerfMonitor::Instance().重置Statistics();
                g_DxWindow.重置PerformanceStatistics();
                topTasks.clear();
                topDma.clear();
                recentSamples.clear();
            }

            ImGui::SameLine();

            if (ImGui::Button("重置 DMA counters"))
            {
                mem.重置TrafficStats();
                traffic = {};
            }

            auto taskBudget = [](std::string_view name) -> double
            {
                if (name == "task.cameraTask")
                    return globals::taskCamera;
                if (name == "task.fireportTask")
                    return globals::taskFireport;
                if (name == "task.readOnlyAim")
                    return globals::taskAim;
                if (name == "task.keyManager")
                    return globals::taskKeyManager;
                if (name == "task.playersTask")
                    return globals::taskPlayers;
                if (name == "task.playerBoneTask")
                    return globals::taskPlayerPositions;
                if (name == "task.raidMonitor")
                    return globals::taskRaidMonitor;
                if (name == "task.ExplosiveManagerTask")
                    return globals::taskGrenades;
                if (name == "task.TripwireManagerTask")
                    return globals::taskTripWire;
                if (name == "task.exfilTask")
                    return globals::taskExfil;
                if (name == "task.lootTask")
                    return globals::taskLoot;
                if (name == "task.PlayerEquipmentTask")
                    return globals::taskPlayersEquipment;
                if (name == "task.PlayerMetadataTask")
                    return globals::taskPlayerMetadata;
                if (name == "task.questTask")
                    return globals::taskQuest;
                if (name == "task.wishManagerTask")
                    return globals::taskWishManager;

                return 0.0;
            };

            ImGui::Spacing();
            ImGui::SeparatorText("融合器 Frame Pipeline");

            ImGui::Text("融合器: %s | %.1f FPS | %zu commands | %llu dropped", g_DxWindow.IsRunning() ? "RUNNING" : "STOPPED", fuserPerformance.presentedFPS,
                        fuserPerformance.commandCount, static_cast<unsigned long long>(fuserPerformance.droppedCommandCount));

            if (ImGui::BeginTable("融合器PipelineTimings", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
            {
                ImGui::TableSetupColumn("Stage");
                ImGui::TableSetupColumn("Last", 0, 0.7f);
                ImGui::TableSetupColumn("Rolling", 0, 0.7f);
                ImGui::TableSetupColumn("Peak", 0, 0.7f);
                ImGui::TableHeadersRow();

                const auto drawTimingRow = [](const char* label, const DxTimingSnapshot& timing)
                {
                    ImGui::Table下一等级Row();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted(label);
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%.2f ms", timing.lastMs);
                    ImGui::TableSetColumnIndex(2);
                    ImGui::Text("%.2f ms", timing.averageMs);
                    ImGui::TableSetColumnIndex(3);
                    ImGui::Text("%.2f ms", timing.peakMs);
                };

                drawTimingRow("Frame interval", fuserPerformance.frameInterval);
                drawTimingRow("Build draw list", fuserPerformance.build);
                drawTimingRow("Direct2D draw", fuserPerformance.draw);
                drawTimingRow("Swap-chain present", fuserPerformance.present);

                ImGui::EndTable();
            }

            ImGui::Spacing();
            ImGui::SeparatorText("融合器 Data Freshness");

            const auto freshness颜色 = [](double ageMs, double targetMs)
            {
                if (ageMs < 0.0)
                    return ImVec4(0.60f, 0.62f, 0.68f, 1.0f);
                if (ageMs <= targetMs * 2.0)
                    return ImVec4(0.35f, 0.90f, 0.45f, 1.0f);
                if (ageMs <= targetMs * 4.0)
                    return ImVec4(1.0f, 0.72f, 0.20f, 1.0f);
                return ImVec4(1.0f, 0.30f, 0.30f, 1.0f);
            };

            ImGui::TextColored(cameraProjection && cameraProjection->valid ? freshness颜色(cameraAgeMs, globals::taskCamera)
                                                                           : ImVec4(1.0f, 0.30f, 0.30f, 1.0f),
                               "Camera (%s): %.1f ms old | v%llu | busy skips %llu", cameraProjection && cameraProjection->valid ? "VALID" : "INVALID",
                               cameraAgeMs, static_cast<unsigned long long>(cameraProjection ? cameraProjection->version : 0),
                               static_cast<unsigned long long>(cameraProjection ? cameraProjection->busyReadSkips : 0));

            ImGui::TextColored(freshness颜色(playerTelemetry.motionAgeMs, globals::taskPlayerPositions),
                               "Player motion: %.1f ms old | rolling %.1f ms | v%llu | %zu players", playerTelemetry.motionAgeMs,
                               playerTelemetry.averageMotionIntervalMs, static_cast<unsigned long long>(playerTelemetry.motionVersion),
                               playerTelemetry.playerCount);

            ImGui::TextDisabled("Smooth test scene + stale motion means the data feed is limiting; a high Present time usually means VSync/refresh pacing.");

            ImGui::Spacing();
            ImGui::SeparatorText("Top 5 Scheduled Tasks");

            if (topTasks.empty())
            {
                ImGui::TextDisabled("否 task samples yet. Enter a raid to populate timings.");
            }
            else if (ImGui::BeginTable("TopTaskTimings", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
            {
                ImGui::TableSetupColumn("Task");
                ImGui::TableSetupColumn("Last", 0, 0.7f);
                ImGui::TableSetupColumn("Rolling", 0, 0.7f);
                ImGui::TableSetupColumn("Peak", 0, 0.7f);
                ImGui::TableSetupColumn("Budget", 0, 0.7f);
                ImGui::TableSetupColumn("Load", 0, 0.7f);
                ImGui::TableHeadersRow();

                for (const PerfMetricSnapshot& metric : topTasks)
                {
                    std::string_view displayName(metric.name);

                    if (displayName.starts_with("task."))
                        displayName.remove_prefix(5);

                    const double budget = taskBudget(metric.name);
                    const double loadPercent = budget > 0.0 ? (metric.averageMs / budget) * 100.0 : 0.0;

                    ImVec4 load颜色(0.35f, 0.90f, 0.45f, 1.0f);

                    if (loadPercent >= 100.0)
                        load颜色 = ImVec4(1.0f, 0.30f, 0.30f, 1.0f);
                    else if (loadPercent >= 60.0)
                        load颜色 = ImVec4(1.0f, 0.72f, 0.20f, 1.0f);

                    ImGui::Table下一等级Row();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted(displayName.data(), displayName.data() + displayName.size());

                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%.2f ms", metric.lastMs);

                    ImGui::TableSetColumnIndex(2);
                    ImGui::Text("%.2f ms", metric.averageMs);

                    ImGui::TableSetColumnIndex(3);
                    ImGui::Text("%.2f ms", metric.peakMs);

                    ImGui::TableSetColumnIndex(4);
                    ImGui::Text(budget > 0.0 ? "%.1f ms" : "-", budget);

                    ImGui::TableSetColumnIndex(5);
                    ImGui::TextColored(load颜色, budget > 0.0 ? "%.0f%%" : "-", loadPercent);
                }

                ImGui::EndTable();
            }

            ImGui::TextDisabled("Rolling is an exponential average. Load compares task runtime with its configured interval.");

            ImGui::Spacing();
            ImGui::SeparatorText("DMA Contention and Execution");

            if (topDma.empty())
            {
                ImGui::TextDisabled("否 DMA timing samples yet.");
            }
            else if (ImGui::BeginTable("TopDmaTimings", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
            {
                ImGui::TableSetupColumn("Operation");
                ImGui::TableSetupColumn("Last", 0, 0.7f);
                ImGui::TableSetupColumn("Rolling", 0, 0.7f);
                ImGui::TableSetupColumn("Peak", 0, 0.7f);
                ImGui::TableHeadersRow();

                for (const PerfMetricSnapshot& metric : topDma)
                {
                    ImGui::Table下一等级Row();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted(metric.name.c_str());

                    if (!metric.detail.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                    {
                        ImGui::SetTooltip("%s", metric.detail.c_str());
                    }

                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%.2f ms", metric.lastMs);
                    ImGui::TableSetColumnIndex(2);
                    ImGui::Text("%.2f ms", metric.averageMs);
                    ImGui::TableSetColumnIndex(3);
                    ImGui::Text("%.2f ms", metric.peakMs);
                }

                ImGui::EndTable();
            }

            ImGui::TextDisabled("dma.lock_wait is scheduler contention; dma.execute is device/VMM time.");

            if (ImGui::CollapsingHeader("Recent timing events"))
            {
                ImGui::Checkbox("Freeze", &freezeRecent);
                ImGui::SameLine();
                ImGui::Checkbox("Newest first", &newestFirst);

                if (ImGui::BeginTable("RecentPerfEvents", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV,
                                      ImVec2(0.0f, 220.0f)))
                {
                    ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed, 70.0f);
                    ImGui::TableSetupColumn("ms", ImGuiTableColumnFlags_WidthFixed, 65.0f);
                    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 190.0f);
                    ImGui::TableSetupColumn("Detail", ImGuiTableColumnFlags_WidthStretch);
                    ImGui::TableHeadersRow();

                    auto drawSample = [](const PerfSample& sample)
                    {
                        ImGui::Table下一等级Row();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::Text("%.1fs", sample.timestampSec);
                        ImGui::TableSetColumnIndex(1);
                        ImGui::Text("%.2f", sample.durationMs);
                        ImGui::TableSetColumnIndex(2);
                        ImGui::TextUnformatted(sample.name.c_str());
                        ImGui::TableSetColumnIndex(3);
                        ImGui::TextUnformatted(sample.detail.c_str());
                    };

                    if (newestFirst)
                    {
                        for (auto sample = recentSamples.rbegin(); sample != recentSamples.rend(); ++sample)
                        {
                            drawSample(*sample);
                        }
                    }
                    else
                    {
                        for (const PerfSample& sample : recentSamples)
                            drawSample(sample);
                    }

                    ImGui::EndTable();
                }
            }
        }
        if (activePage == 调试Page::Memory)
        {
            if (ImGui::BeginTabBar("##Tabsmemory", ImGuiTabBarFlags_FittingPolicyResizeDown))
            {
                if (ImGui::BeginTabItem("概览"))
                {
                    static Memory连接ionStats connection{};
                    static MemoryTrafficStats traffic{};
                    static TarkovPointerSnapshot tarkovPointers{};
                    static auto lastStatsRefresh = std::chrono::steady_clock::time_point{};

                    const auto now = std::chrono::steady_clock::now();

                    if (lastStatsRefresh == std::chrono::steady_clock::time_point{} || now - lastStatsRefresh >= std::chrono::milliseconds(500))
                    {
                        connection = mem.Get连接ionStats();
                        traffic = mem.GetTrafficStats();
                        mem.RefreshTarkovPointerSnapshot();
                        tarkovPointers = mem.GetTarkovPointerSnapshot();
                        lastStatsRefresh = now;
                    }

                    const bool dmaReady = mem.IsDmaOperational();
                    const bool worldReady = Utils::valid_pointer(mainGame.gameWorld) && Utils::valid_pointer(mainGame.localGameWorld);
                    const PlayerLocal状态Snapshot local状态 = registeredPlayers.getLocal状态Snapshot();
                    const bool localReady = Utils::valid_pointer(local状态->instance);
                    const bool schedulerRunning = appGlobals::runThreads.load(std::memory_order_acquire);
                    const PlayerSnapshot playerSnapshot = registeredPlayers.getCacheSnapshot();
                    const PlayerRoster状态 roster状态 = registeredPlayers.getRoster状态();

                    ImGui::SeparatorText("Health");

                    ImGui::TextColored(dmaReady ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) : ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "DMA %s",
                                       dmaReady ? "已满足" : "NOT 已满足");

                    ImGui::SameLine();
                    ImGui::TextColored(worldReady ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) : ImVec4(0.95f, 0.55f, 0.25f, 1.0f), "| World %s",
                                       worldReady ? "已满足" : "等待中");

                    ImGui::SameLine();
                    ImGui::TextColored(localReady ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) : ImVec4(0.95f, 0.55f, 0.25f, 1.0f), "| Local %s",
                                       localReady ? "已满足" : "等待中");

                    ImGui::SameLine();
                    ImGui::TextColored(schedulerRunning ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) : ImVec4(0.70f, 0.70f, 0.70f, 1.0f), "| Workers %s",
                                       schedulerRunning ? "RUNNING" : "IDLE");

                    ImGui::SeparatorText("Target");

                    ImGui::Text("%s | PID %u | Base 0x%016llX | %s", connection.processName.empty() ? "<no process>" : connection.processName.c_str(),
                                connection.processId, static_cast<unsigned long long>(connection.targetBaseAddress),
                                mainGame.selectedLocation.empty() ? "no map" : mainGame.selectedLocation.c_str());

                    ImGui::Text("Registered: %zu | Registered cached: %zu | Total cached: %zu", roster状态.registeredCount,
                                roster状态.cachedRegisteredCount, playerSnapshot->size());

                    if (ImGui::CollapsingHeader("Preloaded module and Unity pointers"))
                    {
                        调试TextPtr("UnityPlayer.dll base", tarkovPointers.unityPlayerBase);
                        调试TextPtr("GameAssembly.dll base", tarkovPointers.gameAssemblyBase);
                        调试TextPtr("GameObjectManager slot", tarkovPointers.gameObjectManagerSlot);
                        ImGui::Text("GameObjectManager offset: 0x%llX",
                                    static_cast<unsigned long long>(tarkovPointers.gameObjectManagerSlot >= tarkovPointers.unityPlayerBase
                                                                        ? tarkovPointers.gameObjectManagerSlot - tarkovPointers.unityPlayerBase
                                                                        : 0));
                        调试TextPtr("GameObjectManager", tarkovPointers.gameObjectManager);
                        ImGui::Text("GOM resolution: %s", tarkovPointers.gameObjectManager解析dBySignature  ? "connection signature fallback"
                                                          : tarkovPointers.gameObjectManagerSignatureAttempted ? "fixed offset; fallback did not resolve"
                                                                                                               : "fixed UnityPlayer offset");

                        if (ImGui::Button("Refresh GameObjectManager"))
                        {
                            mem.RefreshTarkovPointerSnapshot();
                            tarkovPointers = mem.GetTarkovPointerSnapshot();
                        }
                        ImGui::SameLine();
                        if (ImGui::Button("Rescan GOM slot"))
                        {
                            mem.PreloadTarkovPointerSnapshot();
                            tarkovPointers = mem.GetTarkovPointerSnapshot();
                        }

                        ImGui::TextDisabled("Module bases are captured at target attach; "
                                            "the GOM value is reread from its cached "
                                            "UnityPlayer slot.");
                    }

                    ImGui::SeparatorText("DMA Traffic");

                    ImGui::Text("Reads: %.0f ops/s | %.0f requests/s | %s", traffic.readOperationsPerSecond, traffic.readRequestsPerSecond,
                                formatDataRate(static_cast<std::size_t>(traffic.readBytesRequestedPerSecond)).c_str());

                    ImGui::Text("Failures: %llu read | %llu scatter clear", static_cast<unsigned long long>(traffic.readFailures),
                                static_cast<unsigned long long>(traffic.scatter清除Failures));

                    ImGui::Text("Scatter handles: %llu initialized | %llu reused", static_cast<unsigned long long>(traffic.scatterHandleInitializations),
                                static_cast<unsigned long long>(traffic.scatterHandleReuses));

                    if (ImGui::Button("重置 DMA counters"))
                    {
                        mem.重置TrafficStats();
                        traffic = {};
                    }

                    if (ImGui::CollapsingHeader("World pointers and state"))
                    {
                        调试TextPtr("Game Object Manager", mainGame.gameObjectManager);
                        调试TextPtr("Game World", mainGame.gameWorld);
                        调试TextPtr("Local Game World", mainGame.localGameWorld);
                        调试TextPtr("Registered Players", mainGame.registeredPlayers);
                        调试TextPtr("Registered Player List", mainGame.registeredPlayersList);

                        ImGui::Text("Online raid: %s | 雷达: %s | Tasks: %s", mainGame.onlineRaid ? "YES" : "NO",
                                    appGlobals::run雷达.load(std::memory_order_acquire) ? "RUNNING" : "STOPPED", schedulerRunning ? "RUNNING" : "STOPPED");
                    }

                    if (ImGui::CollapsingHeader("连接ion and hardware details"))
                    {
                        ImGui::Text("VMM handle: 0x%016llX | %s", static_cast<unsigned long long>(connection.vmmHandleAddress),
                                    connection.vmmHandleValid ? "VALID" : "INVALID");

                        ImGui::Text("Libraries: VMM %s | LeechCore %s | FTD3XX %s", connection.vmmLibraryLoaded ? "正常" : "MISSING",
                                    connection.leechCoreLibraryLoaded ? "正常" : "MISSING", connection.ftd3xxLibraryLoaded ? "正常" : "MISSING");

                        ImGui::Text("Target size: %llu bytes", static_cast<unsigned long long>(connection.targetBaseSize));

                        if (connection.fpgaInfoAvailable)
                        {
                            ImGui::Text("FPGA 0x%llX | Device 0x%llX | Firmware %llu.%llu", static_cast<unsigned long long>(connection.fpgaId),
                                        static_cast<unsigned long long>(connection.deviceId), static_cast<unsigned long long>(connection.firmwareMajor),
                                        static_cast<unsigned long long>(connection.firmwareMinor));
                        }
                        else
                        {
                            ImGui::TextDisabled("FPGA details unavailable.");
                        }

                        if (connection.cacheInfoAvailable)
                        {
                            ImGui::Text("Cache ticks: process %llu/%llu | read %llu | TLB %llu",
                                        static_cast<unsigned long long>(connection.processCachePartialTicks),
                                        static_cast<unsigned long long>(connection.processCacheTotalTicks),
                                        static_cast<unsigned long long>(connection.readCacheTicks), static_cast<unsigned long long>(connection.tlbCacheTicks));
                        }
                    }

                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Local"))
                {
                    const PlayerSnapshot snapshot = registeredPlayers.getCacheSnapshot();
                    const PlayerLocal状态Snapshot local状态 = registeredPlayers.getLocal状态Snapshot();
                    const Player* localPlayer = nullptr;

                    for (const Player& player : *snapshot)
                    {
                        if (player.isLocal || (Utils::valid_pointer(local状态->instance) && player.instance == local状态->instance))
                        {
                            localPlayer = &player;
                            break;
                        }
                    }

                    const bool localPointerReady = Utils::valid_pointer(local状态->instance);
                    const bool handsReady = Utils::valid_pointer(local状态->handsController);

                    ImGui::SeparatorText("状态");

                    ImGui::TextColored(localPointerReady ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) : ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "Player pointer: %s",
                                       localPointerReady ? "已满足" : "MISSING");

                    ImGui::SameLine();
                    ImGui::TextColored(handsReady ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) : ImVec4(0.95f, 0.55f, 0.25f, 1.0f), "| Hands: %s",
                                       handsReady ? "已满足" : "等待中");

                    ImGui::SameLine();
                    ImGui::Text("| Scoped: %s", local状态->isScoped ? "YES" : "NO");

                    if (localPlayer)
                    {
                        ImGui::SeparatorText("Published Player 状态");

                        ImGui::Text("%s | %s | Group %s", localPlayer->name.empty() ? "Local Player" : localPlayer->name.c_str(),
                                    localPlayer->side.empty() ? "unknown side" : localPlayer->side.c_str(),
                                    localPlayer->groupId.empty() ? "-" : localPlayer->groupId.c_str());

                        ImGui::Text("Position: %.2f, %.2f, %.2f", localPlayer->location.x, localPlayer->location.y, localPlayer->location.z);

                        ImGui::Text("Rotation: %.2f, %.2f | Health tag: %d", localPlayer->rotation.x, localPlayer->rotation.y, localPlayer->healthETAG);

                        ImGui::Text("Hands: %s | Ammo: %s (%d/%d)",
                                    localPlayer->observedHandsInfo.itemName.empty() ? "-" : localPlayer->observedHandsInfo.itemName.c_str(),
                                    localPlayer->observedHandsInfo.ammoName.empty() ? "-" : localPlayer->observedHandsInfo.ammoName.c_str(),
                                    localPlayer->observedHandsInfo.chamberCount, localPlayer->observedHandsInfo.magazineCount);
                    }
                    else
                    {
                        ImGui::TextDisabled("The local player has not been published to the player snapshot yet.");
                    }

                    if (ImGui::CollapsingHeader("MainGame local values", ImGuiTree否deFlags_DefaultOpen))
                    {
                        const PlayerLocal状态Snapshot local状态 = registeredPlayers.getLocal状态Snapshot();
                        ImGui::Text("Position: %.3f, %.3f, %.3f", local状态->location.x, local状态->location.y, local状态->location.z);

                        ImGui::Text("Rotation: %.3f, %.3f", local状态->rotation.x, local状态->rotation.y);

                        ImGui::Text("Group: %s | Savage: %s | Scoped: %s", local状态->groupId.empty() ? "-" : local状态->groupId.c_str(),
                                    local状态->isSavage ? "YES" : "NO", local状态->isScoped ? "YES" : "NO");
                    }

                    if (ImGui::CollapsingHeader("Pointers"))
                    {
                        调试TextPtr("Local Player", local状态->instance);
                        调试TextPtr("Local Hands", local状态->handsController);
                        调试TextPtr("Local PWA", mainGame.localPlayerPWA);
                        调试TextPtr("Local Profile", local状态->profile);

                        if (localPlayer)
                        {
                            ImGui::Separator();
                            调试TextPtr("Movement Context", localPlayer->P_MovementContext);
                            调试TextPtr("Rotation Address", localPlayer->P_RotationAddress);
                            调试TextPtr("Hands Controller Address", localPlayer->P_HandsControllerAddr);
                            调试TextPtr("Bone Matrix", localPlayer->playerBoneMatrixPtr);
                        }
                    }

                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Players"))
                {
                    const PlayerSnapshot cacheSnapshot = registeredPlayers.getCacheSnapshot();
                    const PlayerCollection& cache = *cacheSnapshot;

                    static ImGuiTextFilter playerFilter;
                    static bool showDead = true;
                    static bool showAi = true;
                    static bool showPlayers = true;
                    static bool showBtr = true;
                    static bool onlyMissingBones = false;
                    static uint64_t selectedInstance = 0;

                    auto IsValidPtr = [](uint64_t value) -> bool { return Utils::valid_pointer(value); };

                    auto GetPlayer类型 = [](const Player& player) -> const char*
                    {
                        if (player.isBTR)
                            return "BTR";

                        if (player.isLocal)
                            return "LOCAL";

                        if (player.isBoss)
                            return "BOSS";

                        if (player.isPlayerScav)
                            return "P-SCAV";

                        if (player.isAi)
                            return "AI";

                        if (player.isPlayer)
                            return "PMC";

                        return "UNKNOWN";
                    };

                    auto Get状态Text = [](const Player& player) -> const char*
                    {
                        if (!Utils::valid_pointer(player.instance))
                            return "INVALID";

                        if (player.hasExfiled)
                            return "EXFIL";

                        if (player.isDead)
                            return "DEAD";

                        return "LIVE";
                    };

                    auto Get状态颜色 = [](const Player& player) -> ImVec4
                    {
                        if (!Utils::valid_pointer(player.instance))
                            return ImVec4(0.85f, 0.25f, 0.25f, 1.0f);

                        if (player.hasExfiled)
                            return ImVec4(0.85f, 0.65f, 0.20f, 1.0f);

                        if (player.isDead)
                            return ImVec4(0.75f, 0.30f, 0.30f, 1.0f);

                        if (player.isLocal)
                            return ImVec4(0.25f, 0.75f, 1.0f, 1.0f);

                        if (player.isBTR)
                            return ImVec4(1.0f, 0.55f, 0.15f, 1.0f);

                        return ImVec4(0.35f, 0.90f, 0.45f, 1.0f);
                    };

                    auto BonePtrAt = [&](const Player& player, boneListIndexes index) -> uint64_t
                    {
                        const size_t slot = static_cast<size_t>(index);

                        if (slot >= player.bonePtrs.size())
                            return 0;

                        return player.bonePtrs[slot];
                    };

                    auto BonePositionAt = [&](const Player& player, boneListIndexes index) -> glm::vec3
                    {
                        const size_t slot = static_cast<size_t>(index);

                        if (slot >= player.bonePositions.size())
                            return glm::vec3(0.0f);

                        return player.bonePositions[slot];
                    };

                    auto CountValidBonePtrs = [&](const Player& player) -> size_t
                    {
                        size_t count = 0;

                        for (const uint64_t ptr : player.bonePtrs)
                        {
                            if (IsValidPtr(ptr))
                                ++count;
                        }

                        return count;
                    };

                    auto HasMinimalBones = [&](const Player& player) -> bool
                    {
                        return IsValidPtr(BonePtrAt(player, boneListIndexes::Base)) && IsValidPtr(BonePtrAt(player, boneListIndexes::LFoot)) &&
                               IsValidPtr(BonePtrAt(player, boneListIndexes::RFoot));
                    };

                    auto DrawPointerLine = [&](const char* label, uint64_t pointer)
                    {
                        const bool valid = IsValidPtr(pointer);

                        ImGui::TextUnformatted(label);
                        ImGui::SameLine(210.0f);

                        ImGui::TextColored(valid ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) : ImVec4(0.95f, 0.30f, 0.30f, 1.0f), "0x%016llX",
                                           static_cast<unsigned long long>(pointer));
                    };

                    auto DrawPlayerTooltip = [&](const Player& player)
                    {
                        ImGui::BeginTooltip();

                        ImGui::Text("%s | %s", player.name.empty() ? "Unnamed" : player.name.c_str(), GetPlayer类型(player));

                        ImGui::Separator();

                        ImGui::Text("Instance: 0x%016llX", static_cast<unsigned long long>(player.instance));

                        ImGui::Text("Distance: %dm", player.distance);

                        ImGui::Text("Location: %.2f, %.2f, %.2f", player.location.x, player.location.y, player.location.z);

                        ImGui::Text("Rotation Raw: %.2f, %.2f", player.rotationRAW.x, player.rotationRAW.y);

                        ImGui::Text("Rotation Fixed: %.2f, %.2f", player.rotation.x, player.rotation.y);

                        ImGui::Separator();
                        ImGui::TextUnformatted("Pointers");

                        DrawPointerLine("Bone Matrix", player.playerBoneMatrixPtr);

                        DrawPointerLine("Observed Controller", player.P_ObservedPlayerController);

                        DrawPointerLine("Observed Health", player.P_ObservedHealthController);

                        DrawPointerLine("Movement Context", player.P_MovementContext);

                        DrawPointerLine("Rotation Address", player.P_RotationAddress);

                        DrawPointerLine("Inventory Controller Addr", player.P_InventoryControllerAddr);

                        DrawPointerLine("Hands Controller Addr", player.P_HandsControllerAddr);

                        DrawPointerLine("Hands Controller", player.P_HandsController);

                        DrawPointerLine("Profile", player.P_Profile);

                        DrawPointerLine("PWA", player.P_PWA);

                        DrawPointerLine("Corpse Address", player.P_CorpseAddr);

                        DrawPointerLine("Corpse Class", player.P_CorpseClass);

                        ImGui::Separator();
                        ImGui::TextUnformatted("Bone Cache");

                        ImGui::Text("Pointers: %zu / %zu", CountValidBonePtrs(player), player.bonePtrs.size());

                        ImGui::Text("还需 解析: %s", player.bonePointers还需解析 ? "YES" : "NO");

                        ImGui::Text("Minimal Bones: %s", HasMinimalBones(player) ? "已满足" : "MISSING");

                        DrawPointerLine("Base", BonePtrAt(player, boneListIndexes::Base));

                        DrawPointerLine("LFoot", BonePtrAt(player, boneListIndexes::LFoot));

                        DrawPointerLine("RFoot", BonePtrAt(player, boneListIndexes::RFoot));

                        ImGui::EndTooltip();
                    };

                    size_t localCount = 0;
                    size_t pmcCount = 0;
                    size_t aiCount = 0;
                    size_t bossCount = 0;
                    size_t scavCount = 0;
                    size_t deadCount = 0;
                    size_t btrCount = 0;
                    size_t missingBonesCount = 0;
                    size_t equipmentReadyCount = 0;

                    for (const Player& player : cache)
                    {
                        if (player.isLocal)
                            ++localCount;

                        if (player.isPlayer && !player.isPlayerScav && !player.isAi)
                        {
                            ++pmcCount;
                        }

                        if (player.isAi)
                            ++aiCount;

                        if (player.isBoss)
                            ++bossCount;

                        if (player.isPlayerScav)
                            ++scavCount;

                        if (player.isDead)
                            ++deadCount;

                        if (player.isBTR)
                            ++btrCount;

                        if (!player.isBTR && !HasMinimalBones(player))
                        {
                            ++missingBonesCount;
                        }

                        if (player.equipInited)
                            ++equipmentReadyCount;
                    }

                    ImGui::Text("Cached Players: %zu", cache.size());

                    ImGui::SameLine();
                    ImGui::TextDisabled("|");

                    ImGui::SameLine();
                    ImGui::Text("Local: %zu", localCount);

                    ImGui::SameLine();
                    ImGui::Text("PMC: %zu", pmcCount);

                    ImGui::SameLine();
                    ImGui::Text("AI: %zu", aiCount);

                    ImGui::SameLine();
                    ImGui::Text("Boss: %zu", bossCount);

                    ImGui::SameLine();
                    ImGui::Text("PScav: %zu", scavCount);

                    ImGui::SameLine();
                    ImGui::Text("Dead: %zu", deadCount);

                    ImGui::SameLine();
                    ImGui::Text("BTR: %zu", btrCount);

                    ImGui::Separator();

                    playerFilter.Draw("Search", 260.0f);

                    ImGui::SameLine();
                    ImGui::Checkbox("Show Dead", &showDead);

                    ImGui::SameLine();
                    ImGui::Checkbox("Show AI", &showAi);

                    ImGui::SameLine();
                    ImGui::Checkbox("Show PMC/PScav", &showPlayers);

                    ImGui::SameLine();
                    ImGui::Checkbox("Show BTR", &showBtr);

                    ImGui::SameLine();
                    ImGui::Checkbox("Only Missing Bones", &onlyMissingBones);

                    ImGui::TextDisabled("Equipment Ready: %zu | Missing Base/LFoot/RFoot: %zu", equipmentReadyCount, missingBonesCount);

                    ImGui::Separator();

                    const ImGuiTableFlags tableFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable |
                                                       ImGuiTableFlags_Reorderable | ImGuiTableFlags_Hideable | ImGuiTableFlags_ScrollY |
                                                       ImGuiTableFlags_SizingStretchProp;

                    if (ImGui::BeginTable("##PlayerTable", 10, tableFlags, ImVec2(0.0f, 390.0f)))
                    {
                        ImGui::TableSetupScrollFreeze(0, 1);

                        ImGui::TableSetupColumn("状态", ImGuiTableColumnFlags_WidthFixed, 70.0f);

                        ImGui::TableSetupColumn("类型", ImGuiTableColumnFlags_WidthFixed, 62.0f);

                        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.40f);

                        ImGui::TableSetupColumn("Distance", ImGuiTableColumnFlags_WidthFixed, 70.0f);

                        ImGui::TableSetupColumn("Position", ImGuiTableColumnFlags_WidthStretch, 1.20f);

                        ImGui::TableSetupColumn("Rotation", ImGuiTableColumnFlags_WidthFixed, 95.0f);

                        ImGui::TableSetupColumn("Health", ImGuiTableColumnFlags_WidthFixed, 62.0f);

                        ImGui::TableSetupColumn("Equipment", ImGuiTableColumnFlags_WidthStretch, 1.00f);

                        ImGui::TableSetupColumn("Bones", ImGuiTableColumnFlags_WidthFixed, 88.0f);

                        ImGui::TableSetupColumn("Group", ImGuiTableColumnFlags_WidthStretch, 0.90f);

                        ImGui::TableHeadersRow();

                        ImGuiListClipper clipper;
                        clipper.Begin(static_cast<int>(cache.size()));

                        while (clipper.Step())
                        {
                            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
                            {
                                const Player& player = cache[static_cast<size_t>(i)];

                                if (!showDead && (player.isDead || player.hasExfiled))
                                {
                                    continue;
                                }

                                if (!showAi && player.isAi && !player.isBTR)
                                {
                                    continue;
                                }

                                if (!showPlayers && (player.isPlayer || player.isPlayerScav || player.isLocal))
                                {
                                    continue;
                                }

                                if (!showBtr && player.isBTR)
                                    continue;

                                if (onlyMissingBones && HasMinimalBones(player))
                                {
                                    continue;
                                }

                                std::string searchText;

                                searchText.reserve(player.name.size() + player.className.size() + player.groupId.size() + 64);

                                searchText += player.name;
                                searchText += " ";
                                searchText += player.className;
                                searchText += " ";
                                searchText += player.groupId;
                                searchText += " ";
                                searchText += GetPlayer类型(player);

                                if (!playerFilter.PassFilter(searchText.c_str()))
                                {
                                    continue;
                                }

                                ImGui::PushID(static_cast<int>(player.instance & 0x7FFFFFFF));

                                ImGui::Table下一等级Row(ImGuiTableRowFlags_否ne, 24.0f);

                                ImGui::TableSetColumnIndex(0);

                                const bool isSelected = selectedInstance == player.instance;

                                ImGui::PushStyleColor(ImGuiCol_Text, Get状态颜色(player));

                                if (ImGui::Selectable(Get状态Text(player), isSelected, ImGuiSelectableFlags_否ne, ImVec2(0.0f, 0.0f)))
                                {
                                    selectedInstance = player.instance;
                                }

                                ImGui::PopStyleColor();

                                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                                {
                                    DrawPlayerTooltip(player);
                                }

                                ImGui::TableSetColumnIndex(1);

                                ImGui::TextUnformatted(GetPlayer类型(player));

                                ImGui::TableSetColumnIndex(2);

                                const char* displayName = player.name.empty() ? "<unnamed>" : player.name.c_str();

                                ImGui::TextUnformatted(displayName);

                                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                                {
                                    DrawPlayerTooltip(player);
                                }

                                ImGui::TableSetColumnIndex(3);

                                ImGui::Text("%dm", player.distance);

                                ImGui::TableSetColumnIndex(4);

                                ImGui::Text("%.1f / %.1f / %.1f", player.location.x, player.location.y, player.location.z);

                                ImGui::TableSetColumnIndex(5);

                                ImGui::Text("%.1f / %.1f", player.rotation.x, player.rotation.y);

                                ImGui::TableSetColumnIndex(6);

                                ImGui::Text("%d", player.healthETAG);

                                ImGui::TableSetColumnIndex(7);

                                if (!player.equipInited)
                                {
                                    ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.20f, 1.0f), "INIT");
                                }
                                else
                                {
                                    ImGui::Text("%zu slots | %d", player._slots.size(), player.player数值);
                                }

                                ImGui::TableSetColumnIndex(8);

                                const size_t validBones = CountValidBonePtrs(player);

                                const bool minimalBones = HasMinimalBones(player);

                                ImGui::TextColored(minimalBones ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) : ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "%zu/%zu%s",
                                                   validBones, player.bonePtrs.size(), player.bonePointers还需解析 ? " *" : "");

                                ImGui::TableSetColumnIndex(9);

                                if (player.groupId.empty())
                                {
                                    ImGui::TextDisabled("-");
                                }
                                else
                                {
                                    ImGui::TextUnformatted(player.groupId.c_str());
                                }

                                ImGui::PopID();
                            }
                        }

                        ImGui::EndTable();
                    }

                    const Player* selectedPlayer = nullptr;

                    for (const Player& player : cache)
                    {
                        if (player.instance == selectedInstance)
                        {
                            selectedPlayer = &player;
                            break;
                        }
                    }

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::TextUnformatted("Selected Player Inspector");

                    ImGui::BeginChild("##PlayerInspector", ImVec2(0.0f, 220.0f), true);

                    if (!selectedPlayer)
                    {
                        ImGui::TextDisabled("Select a player row to inspect its cached state.");
                    }
                    else
                    {
                        const Player& player = *selectedPlayer;

                        ImGui::TextColored(Get状态颜色(player), "%s | %s | %s", player.name.empty() ? "<unnamed>" : player.name.c_str(),
                                           GetPlayer类型(player), Get状态Text(player));

                        ImGui::Text("Class: %s", player.className.c_str());

                        ImGui::Text("Instance: 0x%016llX", static_cast<unsigned long long>(player.instance));

                        ImGui::Separator();

                        if (ImGui::CollapsingHeader("Runtime Cache", ImGuiTree否deFlags_DefaultOpen))
                        {
                            ImGui::Text("Location: %.3f, %.3f, %.3f", player.location.x, player.location.y, player.location.z);

                            ImGui::Text("Distance: %dm", player.distance);

                            ImGui::Text("Rotation Raw: %.3f, %.3f", player.rotationRAW.x, player.rotationRAW.y);

                            ImGui::Text("Rotation Corrected: %.3f, %.3f", player.rotation.x, player.rotation.y);

                            ImGui::Text("Health ETag: %d", player.healthETAG);

                            ImGui::Text("Aiming: %s", player.isAiming ? "YES" : "NO");

                            ImGui::Text("Dead: %s | Exfil: %s", player.isDead ? "YES" : "NO", player.hasExfiled ? "YES" : "NO");
                        }

                        if (ImGui::CollapsingHeader("Equipment Cache"))
                        {
                            ImGui::Text("Initialised: %s", player.equipInited ? "YES" : "NO");

                            ImGui::Text("Slot Count: %zu", player._slots.size());

                            ImGui::Text("数值: %d", player.player数值);

                            ImGui::Text("Item In Hand: %s", player.itemInHand.empty() ? "-" : player.itemInHand.c_str());

                            ImGui::Text("Hands Controller: 0x%016llX", static_cast<unsigned long long>(player.P_HandsController));

                            if (!player._slots.empty() && ImGui::Tree否de("Cached Slots"))
                            {
                                for (const auto& slot : player._slots)
                                {
                                    ImGui::BulletText("%s | %s | %d | %s", slot.name.c_str(), slot.equipName.empty() ? "-" : slot.equipName.c_str(), slot.price,
                                                      slot.wanted ? "WANTED" : "");
                                }

                                ImGui::TreePop();
                            }
                        }

                        if (ImGui::CollapsingHeader("Pointers"))
                        {
                            DrawPointerLine("Bone Matrix", player.playerBoneMatrixPtr);

                            DrawPointerLine("Observed Controller", player.P_ObservedPlayerController);

                            DrawPointerLine("Observed Health", player.P_ObservedHealthController);

                            DrawPointerLine("Movement Context", player.P_MovementContext);

                            DrawPointerLine("Rotation Address", player.P_RotationAddress);

                            DrawPointerLine("Inventory Controller Address", player.P_InventoryControllerAddr);

                            DrawPointerLine("Hands Controller Address", player.P_HandsControllerAddr);

                            DrawPointerLine("Hands Controller", player.P_HandsController);

                            DrawPointerLine("Profile", player.P_Profile);

                            DrawPointerLine("Profile Info", player.P_Info);

                            DrawPointerLine("Player Body", player.P_Body);

                            DrawPointerLine("PWA", player.P_PWA);

                            DrawPointerLine("Corpse Address", player.P_CorpseAddr);

                            DrawPointerLine("Corpse Class", player.P_CorpseClass);
                        }

                        if (ImGui::CollapsingHeader("Bones"))
                        {
                            ImGui::Text("Bone Pointers: %zu / %zu", CountValidBonePtrs(player), player.bonePtrs.size());

                            ImGui::Text("还需 Pointer 解析: %s", player.bonePointers还需解析 ? "YES" : "NO");

                            ImGui::Text("Base/LFoot/RFoot Ready: %s", HasMinimalBones(player) ? "YES" : "NO");

                            const glm::vec3 base = BonePositionAt(player, boneListIndexes::Base);

                            const glm::vec3 lFoot = BonePositionAt(player, boneListIndexes::LFoot);

                            const glm::vec3 rFoot = BonePositionAt(player, boneListIndexes::RFoot);

                            ImGui::Text("Base:  %.2f, %.2f, %.2f", base.x, base.y, base.z);

                            ImGui::Text("LFoot: %.2f, %.2f, %.2f", lFoot.x, lFoot.y, lFoot.z);

                            ImGui::Text("RFoot: %.2f, %.2f, %.2f", rFoot.x, rFoot.y, rFoot.z);

                            if (ImGui::Tree否de("All Bone Pointers"))
                            {
                                for (size_t i = 0; i < player.bonePtrs.size(); ++i)
                                {
                                    const uint64_t ptr = player.bonePtrs[i];

                                    const bool valid = IsValidPtr(ptr);

                                    ImGui::TextColored(
                                        valid ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) : ImVec4(0.95f, 0.30f, 0.30f, 1.0f), "[%02zu] BoneId %d | 0x%016llX", i,
                                        i < player.boneList.size() ? static_cast<int>(player.boneList[i]) : -1, static_cast<unsigned long long>(ptr));
                                }

                                ImGui::TreePop();
                            }
                        }
                    }

                    ImGui::EndChild();

                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Camera"))
                {
                    const CameraManagerSnapshot cameraSnapshot = cameraManagerTest.snapshot();
                    const CameraManager状态& camera状态 = *cameraSnapshot;
                    const bool fpsReady = Utils::valid_pointer(camera状态.fpsCamera);
                    const bool opticReady = Utils::valid_pointer(camera状态.opticCamera);
                    const bool cameraHealthy = camera状态.valid && fpsReady;
                    const bool opticSampleReady = camera状态.opticRequested && camera状态.opticMatrixValid;

                    ImGui::SeparatorText("状态");
                    ImGui::TextColored(cameraHealthy ? ImVec4(0.35f, 0.90f, 0.45f, 1.0f) : ImVec4(0.95f, 0.55f, 0.25f, 1.0f), "Camera %s",
                                       cameraHealthy ? "已满足" : "NEEDS ATTENTION");
                    ImGui::SameLine();
                    ImGui::Text("| Screen projection: %s | Matrix: %s", camera状态.usingOptic ? "OPTIC" : "FPS", camera状态.valid ? "已满足" : "INVALID");
                    ImGui::Text("FPS path: %s | Optic path: %s | ADS: %s | Magnified: %s | Magnified optic requested: %s", fpsReady ? "已满足" : "MISSING", opticReady ? "已满足" : "MISSING",
                                camera状态.ads ? "YES" : "NO", camera状态.scoped ? "YES" : "NO", camera状态.opticRequested ? "YES" : "NO");
                    ImGui::Text("AllCameras cache: FPS %s | Optic %s | Using: FPS %s / Optic %s",
                                Utils::valid_pointer(camera状态.allCamerasFpsCamera) ? "CACHED" : "MISSING",
                                Utils::valid_pointer(camera状态.allCamerasOpticCamera) ? "CACHED" : "MISSING",
                                camera状态.fpsFromAllCameras ? "ALLCAMERAS" : "MANAGER",
                                camera状态.opticFromAllCameras ? "ALLCAMERAS" : "MANAGER");
                    ImGui::Text("Zoom %.2fx | Sight %d/%zu | Stacked match: %s", camera状态.magnification, camera状态.activeSightVectorIndex,
                                camera状态.sights.size(), camera状态.stackedSight解析d ? "YES" : "NO");
                    ImGui::Text("Renderer uses: %s matrix (%s)", camera状态.usingOptic ? "OPTIC" : "FPS",
                                camera状态.usingOptic ? (camera状态.opticFromAllCameras ? "AllCameras" : "OpticCameraManager") :
                                (camera状态.fpsFromAllCameras ? "AllCameras" : "CameraManager"));
                    if (camera状态.opticRequested)
                    {
                        ImGui::Text("Optic matrix sample: %s | FPS FOV %.2f | aspect %.3f | scale %.3f / %.3f",
                                    opticSampleReady ? "已满足" : "UNAVAILABLE", camera状态.fpsFov, camera状态.fpsAspect,
                                    camera状态.opticScaleX, camera状态.opticScaleY);
                        if (opticSampleReady && !camera状态.usingOptic)
                            ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.20f, 1.0f), "FPS FOV/aspect unavailable; using FPS projection.");
                    }

                    if (camera状态.opticRequested && !opticReady)
                    {
                        ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.20f, 1.0f), "Warning: optic camera path is unavailable.");
                    }
                    if (!camera状态.valid)
                    {
                        ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Warning: the active view matrix is invalid.");
                        if (!camera状态.cameraSampleFailure.empty())
                        {
                            ImGui::TextWrapped("Camera rejected at: %s", camera状态.cameraSampleFailure.c_str());
                        }
                    }
                    if (camera状态.opticRequested && !camera状态.opticCameraFailure.empty())
                        ImGui::TextWrapped("Optic camera: %s", camera状态.opticCameraFailure.c_str());
                    if (ImGui::CollapsingHeader("Optic selection details"))
                    {
                        调试TextBool("ADS", camera状态.ads);
                        调试TextBool("Magnified scope", camera状态.scoped);
                        调试TextBool("Magnified optic requested", camera状态.opticRequested);
                        调试TextBool("Optic matrix sampled", opticSampleReady);
                        调试TextBool("Optic screen projection", camera状态.usingOptic);
                        调试TextBool("Stacked sight resolved", camera状态.stackedSight解析d);

                        for (const CameraSight状态& sight : camera状态.sights)
                        {
                            ImGui::Text("[%d] scope %d mode %d | %.2fx | raw FOV %.2f | %s%s", sight.opticsListIndex, sight.selectedScope, sight.selectedMode,
                                        sight.resolvedZoom, sight.scopeZoom数值, sight.valid ? "VALID" : "INVALID", sight.selectedByCurrentOptic ? " | CURRENT" : "");
                        }
                    }

                    if (ImGui::CollapsingHeader("Pointer details"))
                    {
                        调试TextPtr("FPS camera", camera状态.fpsCamera);
                        调试TextPtr("Optic camera", camera状态.opticCamera);
                        调试TextPtr("Active camera", camera状态.activeCamera);
                        调试TextPtr("Active matrix address", camera状态.activeViewMatrixAddress);
                        调试TextPtr("AllCameras global", camera状态.allCamerasGlobal);
                        调试TextPtr("AllCameras FPS", camera状态.allCamerasFpsCamera);
                        调试TextPtr("AllCameras optic", camera状态.allCamerasOpticCamera);
                        调试TextPtr("EFT camera manager", camera状态.eftCameraManager);
                        调试TextPtr("Optic camera manager", camera状态.opticCameraManager);
                        调试TextPtr("Current optic sight", camera状态.currentOpticSight);
                        调试TextPtr("Current scope transform", camera状态.currentOpticScopeTransform);
                        ImGui::Text("Matrix offset: 0x%X", camera状态.viewMatrix偏移量);
                        ImGui::Text("AllCameras offset path: %s | busy skips: %llu", camera状态.usedAllCameras偏移量 ? "YES" : "NO",
                                    static_cast<unsigned long long>(camera状态.busyReadSkips));
                    }

                    if (ImGui::CollapsingHeader("Matrix validation"))
                    {
                        调试Matrix摘要("Renderer matrix", camera状态.viewMatrix);
                        调试Matrix摘要("FPS camera matrix", camera状态.mainViewProjection);
                        if (camera状态.opticMatrixValid)
                            调试Matrix摘要("Optic camera matrix", camera状态.opticViewProjection);
                        else
                            ImGui::Text("Optic camera matrix: NOT SAMPLED");
                        if (camera状态.fpsMatrixDelta >= 0.0f)
                            ImGui::Text("FPS matrix change since last sample: %.6f", camera状态.fpsMatrixDelta);
                        if (camera状态.opticMatrixDelta >= 0.0f)
                            ImGui::Text("Optic matrix change since last sample: %.6f", camera状态.opticMatrixDelta);
                        ImGui::TextDisabled("A zero change is expected while the camera is still.");
                    }

                    if (ImGui::CollapsingHeader("Camera sample telemetry"))
                    {
                        const auto now = std::chrono::steady_clock::now();
                        const double ageMs = camera状态.publishedAt == std::chrono::steady_clock::time_point{} ||
                            now < camera状态.publishedAt ? -1.0 :
                            std::chrono::duration<double, std::milli>(now - camera状态.publishedAt).count();
                        ImGui::Text("Packet %llu | age %.1f ms | DMA busy skips %llu",
                                    static_cast<unsigned long long>(camera状态.version), ageMs,
                                    static_cast<unsigned long long>(camera状态.busyReadSkips));
                        ImGui::Text("DMA recovery epoch: %llu", static_cast<unsigned long long>(mem.GetDmaRecoveryEpoch()));
                    }

                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Aim"))
                {
                    const std::optional<TargetResult> liveTarget = readOnlyAim.getLiveTarget();
                    const std::optional<TargetResult> activeTarget = readOnlyAim.getActiveTarget();
                    const AimReferencePoint aimReference = readOnlyAim.resolveAimReference();
                    const CameraManagerSnapshot aimCameraSnapshot = cameraManagerTest.snapshot();
                    const bool cameraReady = aimCameraSnapshot && aimCameraSnapshot->valid;
                    const bool deviceReady = inputDevice.Is连接ed();
                    const bool referenceReady = aimReference.valid;

                    ImGui::SeparatorText("Pipeline");
                    ImGui::Text("Enabled: %s | Worker: %s | Camera: %s | Device: %s", aimGlobals::aimEnabled ? "YES" : "NO",
                                appGlobals::runThreads.load(std::memory_order_acquire) ? "RUNNING" : "IDLE", cameraReady ? "已满足" : "MISSING",
                                deviceReady ? "CONNECTED" : "DISCONNECTED");
                    if (referenceReady)
                        ImGui::Text("Reference: FIREPORT at %.1f, %.1f | VALID", aimReference.pos.x, aimReference.pos.y);
                    else
                        ImGui::Text("Reference: FIREPORT | INVALID (not used)");

                    if (aimGlobals::aimEnabled && !referenceReady)
                    {
                        ImGui::TextColored(ImVec4(1.0f, 0.70f, 0.25f, 1.0f), "Fireport unavailable for this weapon; target movement is paused.");
                    }

                    if (aimGlobals::aimEnabled && (!cameraReady || !deviceReady || !referenceReady))
                    {
                        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.20f, 1.0f), "Aim is enabled, but its input pipeline is not ready.");
                    }

                    ImGui::SeparatorText("Selection");
                    ImGui::Text("Mode: %s | Lock: %s | FOV: %.0f px | Range: %d m", aimGlobals::targetMode == TargetMode::CQB ? "CQB" : "FOV",
                                aimGlobals::targetLock ? "ON" : "OFF", aimGlobals::aimFOV, aimGlobals::aimDistance);
                    ImGui::Text("Smoothing: %.2f | Bone mode: %s", aimGlobals::aimSmooth,
                                aimGlobals::aim关闭stBoneToFireport ? "关闭st Bone" : "Selected Bones");
                    ImGui::Text("Speed: %.0f px/s | Deadzone: %.1f px", aimGlobals::aimSpeedPixelsPerSecond, aimGlobals::aimDeadzonePixels);

                    auto drawTarget = [&](const char* label, const std::optional<TargetResult>& target)
                    {
                        ImGui::SeparatorText(label);
                        if (!target)
                        {
                            ImGui::TextDisabled("否 valid target");
                            return;
                        }

                        const float errorX = target->screenPos.x - aimReference.pos.x;
                        const float errorY = target->screenPos.y - aimReference.pos.y;
                        ImGui::Text("%s | %s | %.1f m | %.1f px", target->player.name.empty() ? "<unnamed>" : target->player.name.c_str(),
                                    target->player.isAi ? "AI" : "PLAYER", std::sqrt(target->worldDistanceSq), std::sqrt(target->screenDistanceSq));
                        ImGui::Text("Bone %d | Screen %.1f, %.1f | Error %.1f, %.1f px", static_cast<int>(target->selectedBone), target->screenPos.x,
                                    target->screenPos.y, errorX, errorY);

                        ImGui::PushID(label);
                        if (ImGui::CollapsingHeader("Details"))
                        {
                            ImGui::Text("Instance: 0x%016llX", static_cast<unsigned long long>(target->player.instance));
                            ImGui::Text("World bone: %.2f, %.2f, %.2f", target->boneWorldPos.x, target->boneWorldPos.y, target->boneWorldPos.z);
                        }
                        ImGui::PopID();
                    };

                    drawTarget("Best candidate", liveTarget);
                    drawTarget("Locked / active target", activeTarget);
                    ImGui::TextDisabled("Configure aim in the MAKCU / FERRUM Aim tab; this page is runtime diagnostics.");

                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Features"))
                {
                    const PlayerSnapshot featurePlayers = registeredPlayers.getCacheSnapshot();
                    const std::vector<LootEntity> lootCache = Loot.getCacheLoot();
                    const std::size_t grenadeCount = explosiveManager.getGrenadeCount();
                    const std::size_t tripwireCount = explosiveManager.getTripwireCount();
                    const std::vector<QuestData> activeQuests = GetQuestDataActiveSnapshot();
                    const std::size_t equipmentReady = static_cast<std::size_t>(
                        std::count_if(featurePlayers->begin(), featurePlayers->end(), [](const Player& player) { return player.equipInited; }));

                    ImGui::SeparatorText("Cache overview");
                    if (ImGui::BeginTable("FeatureCache概览", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
                    {
                        ImGui::TableSetupColumn("Feature");
                        ImGui::TableSetupColumn("Requested");
                        ImGui::TableSetupColumn("Cached");
                        ImGui::TableSetupColumn("Interval");
                        ImGui::TableSetupColumn("Lane");
                        ImGui::TableHeadersRow();

                        auto drawFeatureRow = [](const char* name, const char* requested, std::size_t cached, double intervalMs, const char* lane)
                        {
                            ImGui::Table下一等级Row();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::TextUnformatted(name);
                            ImGui::TableSetColumnIndex(1);
                            ImGui::TextUnformatted(requested);
                            ImGui::TableSetColumnIndex(2);
                            ImGui::Text("%zu", cached);
                            ImGui::TableSetColumnIndex(3);
                            ImGui::Text("%.0f ms", intervalMs);
                            ImGui::TableSetColumnIndex(4);
                            ImGui::TextUnformatted(lane);
                        };

                        drawFeatureRow("Equipment", radarGlobals::getPlayerEquip ? "RADAR" : "OFF", equipmentReady, globals::taskPlayersEquipment,
                                       "BACKGROUND");
                        drawFeatureRow("Loot",
                                       radarGlobals::drawLoot && espGlobals::drawLoot ? "RADAR + ESP"
                                       : radarGlobals::drawLoot                       ? "RADAR"
                                       : espGlobals::drawLoot                         ? "ESP"
                                                                                      : "OFF",
                                       lootCache.size(), globals::taskLoot, "BACKGROUND");
                        drawFeatureRow("Grenades",
                                       radarGlobals::drawGrenades && espGlobals::drawGrenades ? "RADAR + ESP"
                                       : radarGlobals::drawGrenades                           ? "RADAR"
                                       : espGlobals::drawGrenades                             ? "ESP"
                                                                                              : "OFF",
                                       grenadeCount, globals::taskGrenades, "HIGH");
                        drawFeatureRow("Tripwires",
                                       radarGlobals::drawTripwires && espGlobals::drawTripwires ? "RADAR + ESP"
                                       : radarGlobals::drawTripwires                             ? "RADAR"
                                       : espGlobals::drawTripwires                               ? "ESP"
                                                                                                 : "OFF",
                                       tripwireCount, globals::taskTripWire, "BACKGROUND");
                        drawFeatureRow("Quests",
                                       radarGlobals::drawQuestHelper && espGlobals::drawQuestHelper ? "RADAR + ESP"
                                       : radarGlobals::drawQuestHelper                              ? "RADAR"
                                       : espGlobals::drawQuestHelper                                ? "ESP"
                                                                                                    : "OFF",
                                       activeQuests.size(), globals::taskQuest, "BACKGROUND");
                        drawFeatureRow("Exfils",
                                       radarGlobals::drawExfils && espGlobals::drawExfil ? "RADAR + ESP"
                                       : radarGlobals::drawExfils                        ? "RADAR"
                                       : espGlobals::drawExfil                           ? "ESP"
                                                                                         : "OFF",
                                       0, globals::taskExfil, "NORMAL");
                        ImGui::EndTable();
                    }

                    ImGui::TextDisabled("Exfil count is omitted until its legacy cache exposes a safe snapshot.");

                    if (ImGui::CollapsingHeader("Feature switches"))
                    {
                        ImGui::Text("雷达: players %s | loot %s | grenades %s | tripwires %s | quests %s | exfils %s", "ON",
                                    radarGlobals::drawLoot ? "ON" : "OFF", radarGlobals::drawGrenades ? "ON" : "OFF",
                                    radarGlobals::drawTripwires ? "ON" : "OFF", radarGlobals::drawQuestHelper ? "ON" : "OFF",
                                    radarGlobals::drawExfils ? "ON" : "OFF");
                        ImGui::Text("ESP: %s | players %s | loot %s | grenades %s | tripwires %s | quests %s | exfils %s",
                                    espGlobals::espEnabled ? "ON" : "OFF", "ON", espGlobals::drawLoot ? "ON" : "OFF",
                                    espGlobals::drawGrenades ? "ON" : "OFF", espGlobals::drawTripwires ? "ON" : "OFF",
                                    espGlobals::drawQuestHelper ? "ON" : "OFF", espGlobals::drawExfil ? "ON" : "OFF");
                    }

                    if (ImGui::CollapsingHeader("Grenade source details"))
                    {
                        调试TextPtr("Local game world", explosiveManager.getLocalGameWorld());
                        调试TextPtr("Controller", explosiveManager.getGrenadesController());
                        调试TextPtr("Unity list", explosiveManager.getGrenadesListPointer());
                        ImGui::Text("Last list count: %zu | Read: %s", explosiveManager.getLastUnityListCount(),
                                    explosiveManager.lastUnityListReadSucceeded() ? "正常" : "失败ED / NOT RUN");
                    }

                    if (ImGui::CollapsingHeader("Tripwire source details"))
                    {
                        调试TextPtr("Logic processor", explosiveManager.getSynchronizableObjectLogicProcessor());
                        调试TextPtr("Active list", explosiveManager.getActiveSynchronizableObjectsListPointer());
                        调试TextPtr("静态 list", explosiveManager.get静态SynchronizableObjectsListPointer());
                        ImGui::Text("Source counts: active %zu | static %zu | cached tripwires %zu",
                                    explosiveManager.getLastActiveSynchronizableObjectCount(),
                                    explosiveManager.getLast静态SynchronizableObjectCount(), tripwireCount);
                    }

                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Loot"))
                {
                    const std::vector<LootEntity> cacheLoot = Loot.getCacheLoot();

                    size_t pendingCount = 0;
                    size_t failedCount = 0;
                    size_t successfulCount = 0;

                    size_t validPositionCount = 0;
                    size_t invalidPositionCount = 0;

                    size_t itemCount = 0;
                    size_t questItemCount = 0;
                    size_t containerCount = 0;
                    size_t corpseCount = 0;
                    size_t airdropCount = 0;
                    size_t wantedCount = 0;

                    for (const auto& item : cacheLoot)
                    {
                        if (item.pending解析)
                        {
                            ++pendingCount;
                            continue;
                        }

                        if (item.failed)
                        {
                            ++failedCount;
                            continue;
                        }

                        ++successfulCount;

                        if (item.hasValidPosition)
                            ++validPositionCount;
                        else
                            ++invalidPositionCount;

                        if (item.isItem())
                            ++itemCount;

                        if (item.isQuestItem())
                            ++questItemCount;

                        if (item.isContainer())
                            ++containerCount;

                        if (item.isCorpse())
                            ++corpseCount;

                        if (item.isAirdrop())
                            ++airdropCount;

                        if (item.wanted)
                            ++wantedCount;
                    }

                    const bool lootListPValid = Utils::valid_pointer(Loot.lootListP);

                    const bool lootListPtrValid = Utils::valid_pointer(Loot.lootListPtr);

                    const ImVec4 good颜色{0.25f, 0.90f, 0.25f, 1.00f};

                    const ImVec4 bad颜色{0.95f, 0.25f, 0.25f, 1.00f};

                    const ImVec4 warning颜色{0.95f, 0.75f, 0.20f, 1.00f};

                    // pointers

                    ImGui::SeparatorText("Main Pointers");

                    if (ImGui::BeginTable("##loot_main_pointers", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
                    {
                        ImGui::TableSetupColumn("Pointer");
                        ImGui::TableSetupColumn("Address");
                        ImGui::TableSetupColumn("状态");
                        ImGui::TableHeadersRow();

                        ImGui::Table下一等级Row();

                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted("lootListP");

                        ImGui::TableSetColumnIndex(1);
                        ImGui::Text("0x%llX", static_cast<unsigned long long>(Loot.lootListP));

                        ImGui::TableSetColumnIndex(2);
                        ImGui::TextColored(lootListPValid ? good颜色 : bad颜色, lootListPValid ? "Valid" : "Invalid");

                        ImGui::Table下一等级Row();

                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted("lootListPtr");

                        ImGui::TableSetColumnIndex(1);
                        ImGui::Text("0x%llX", static_cast<unsigned long long>(Loot.lootListPtr));

                        ImGui::TableSetColumnIndex(2);
                        ImGui::TextColored(lootListPtrValid ? good颜色 : bad颜色, lootListPtrValid ? "Valid" : "Invalid");

                        ImGui::EndTable();
                    }

                    // cache summary

                    ImGui::Spacing();
                    ImGui::SeparatorText("Cache 摘要");

                    if (ImGui::BeginTable("##loot_cache_summary", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame))
                    {
                        ImGui::TableSetupColumn("Live Count");
                        ImGui::TableSetupColumn("Cached");
                        ImGui::TableSetupColumn("Pending");
                        ImGui::TableSetupColumn("Successful");
                        ImGui::TableSetupColumn("Failed");
                        ImGui::TableHeadersRow();

                        ImGui::Table下一等级Row();

                        ImGui::TableSetColumnIndex(0);
                        ImGui::Text("%ld", Loot.lootCount);

                        ImGui::TableSetColumnIndex(1);
                        ImGui::Text("%zu", cacheLoot.size());

                        ImGui::TableSetColumnIndex(2);
                        ImGui::TextColored(pendingCount == 0 ? good颜色 : warning颜色, "%zu", pendingCount);

                        ImGui::TableSetColumnIndex(3);
                        ImGui::TextColored(good颜色, "%zu", successfulCount);

                        ImGui::TableSetColumnIndex(4);
                        ImGui::TextColored(failedCount == 0 ? good颜色 : bad颜色, "%zu", failedCount);

                        ImGui::EndTable();
                    }

                    if (Loot.lootCount > 0)
                    {
                        const float cacheRatio = std::clamp(static_cast<float>(cacheLoot.size()) / static_cast<float>(Loot.lootCount), 0.0f, 1.0f);

                        char overlay[64]{};

                        std::snprintf(overlay, sizeof(overlay), "%zu / %ld cached", cacheLoot.size(), Loot.lootCount);

                        ImGui::ProgressBar(cacheRatio, ImVec2(-FLT_MIN, 0.0f), overlay);
                    }

                    // resolved summary

                    ImGui::Spacing();
                    ImGui::SeparatorText("解析d 类型s");

                    if (ImGui::BeginTable("##loot_type_summary", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame))
                    {
                        ImGui::TableSetupColumn("类型");
                        ImGui::TableSetupColumn("Count");
                        ImGui::TableSetupColumn("类型");
                        ImGui::TableSetupColumn("Count");

                        ImGui::Table下一等级Row();

                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted("Loose Items");

                        ImGui::TableSetColumnIndex(1);
                        ImGui::Text("%zu", itemCount);

                        ImGui::TableSetColumnIndex(2);
                        ImGui::TextUnformatted("Quest Items");

                        ImGui::TableSetColumnIndex(3);
                        ImGui::Text("%zu", questItemCount);

                        ImGui::Table下一等级Row();

                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted("Containers");

                        ImGui::TableSetColumnIndex(1);
                        ImGui::Text("%zu", containerCount);

                        ImGui::TableSetColumnIndex(2);
                        ImGui::TextUnformatted("Corpses");

                        ImGui::TableSetColumnIndex(3);
                        ImGui::Text("%zu", corpseCount);

                        ImGui::Table下一等级Row();

                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted("Airdrops");

                        ImGui::TableSetColumnIndex(1);
                        ImGui::Text("%zu", airdropCount);

                        ImGui::TableSetColumnIndex(2);
                        ImGui::TextUnformatted("Wanted");

                        ImGui::TableSetColumnIndex(3);
                        ImGui::Text("%zu", wantedCount);

                        ImGui::Table下一等级Row();

                        ImGui::TableSetColumnIndex(0);
                        ImGui::TextUnformatted("Valid Positions");

                        ImGui::TableSetColumnIndex(1);
                        ImGui::TextColored(good颜色, "%zu", validPositionCount);

                        ImGui::TableSetColumnIndex(2);
                        ImGui::TextUnformatted("Invalid Positions");

                        ImGui::TableSetColumnIndex(3);
                        ImGui::TextColored(invalidPositionCount == 0 ? good颜色 : warning颜色, "%zu", invalidPositionCount);

                        ImGui::EndTable();
                    }

                    ImGui::Spacing();

                    // Pending entries

                    if (ImGui::CollapsingHeader("Pending Cache Entries", pendingCount > 0 ? ImGuiTree否deFlags_DefaultOpen : 0))
                    {
                        if (pendingCount == 0)
                        {
                            ImGui::TextColored(good颜色, "否 pending loot entries.");
                        }
                        else if (ImGui::BeginTable("##pending_loot_entries", 6,
                                                   ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY |
                                                       ImGuiTableFlags_SizingStretchProp,
                                                   ImVec2(0.0f, 260.0f)))
                        {
                            ImGui::TableSetupScrollFreeze(0, 1);

                            ImGui::TableSetupColumn("Instance", ImGuiTableColumnFlags_WidthFixed, 125.0f);

                            ImGui::TableSetupColumn("Class");
                            ImGui::TableSetupColumn("Object Name");

                            ImGui::TableSetupColumn("Attempt", ImGuiTableColumnFlags_WidthFixed, 75.0f);

                            ImGui::TableSetupColumn("Position", ImGuiTableColumnFlags_WidthFixed, 80.0f);

                            ImGui::TableSetupColumn("Last Failure", ImGuiTableColumnFlags_WidthStretch, 2.0f);

                            ImGui::TableHeadersRow();

                            for (const auto& item : cacheLoot)
                            {
                                if (!item.pending解析)
                                    continue;

                                ImGui::PushID(reinterpret_cast<const void*>(static_cast<uintptr_t>(item.instance)));

                                ImGui::Table下一等级Row();

                                ImGui::TableSetColumnIndex(0);
                                ImGui::Text("0x%llX", static_cast<unsigned long long>(item.instance));

                                ImGui::TableSetColumnIndex(1);
                                ImGui::TextUnformatted(item.m_objectClassName.empty() ? "<unknown>" : item.m_objectClassName.c_str());

                                ImGui::TableSetColumnIndex(2);
                                ImGui::TextUnformatted(item.gameObjectName.empty() ? "<unknown>" : item.gameObjectName.c_str());

                                ImGui::TableSetColumnIndex(3);
                                ImGui::Text("%u / 20", static_cast<unsigned>(item.resolveAttempts));

                                ImGui::TableSetColumnIndex(4);
                                ImGui::TextColored(item.hasValidPosition ? good颜色 : warning颜色, item.hasValidPosition ? "Valid" : "Invalid");

                                ImGui::TableSetColumnIndex(5);
                                ImGui::TextWrapped(item.failureReason.empty() ? "<no reason>" : item.failureReason.c_str());

                                ImGui::PopID();
                            }

                            ImGui::EndTable();
                        }
                    }

                    // failed entries

                    if (ImGui::CollapsingHeader("Failed Cache Entries", failedCount > 0 ? ImGuiTree否deFlags_DefaultOpen : 0))
                    {
                        if (failedCount == 0)
                        {
                            ImGui::TextColored(good颜色, "否 failed loot entries.");
                        }
                        else if (ImGui::BeginTable("##failed_loot_entries", 6,
                                                   ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY |
                                                       ImGuiTableFlags_SizingStretchProp,
                                                   ImVec2(0.0f, 260.0f)))
                        {
                            ImGui::TableSetupScrollFreeze(0, 1);

                            ImGui::TableSetupColumn("Instance", ImGuiTableColumnFlags_WidthFixed, 125.0f);

                            ImGui::TableSetupColumn("Class");
                            ImGui::TableSetupColumn("Object Name");

                            ImGui::TableSetupColumn("Attempts", ImGuiTableColumnFlags_WidthFixed, 75.0f);

                            ImGui::TableSetupColumn("Position", ImGuiTableColumnFlags_WidthFixed, 80.0f);

                            ImGui::TableSetupColumn("Failure Reason", ImGuiTableColumnFlags_WidthStretch, 2.0f);

                            ImGui::TableHeadersRow();

                            for (const auto& item : cacheLoot)
                            {
                                if (!item.failed)
                                    continue;

                                ImGui::PushID(reinterpret_cast<const void*>(static_cast<uintptr_t>(item.instance)));

                                ImGui::Table下一等级Row();

                                ImGui::TableSetColumnIndex(0);
                                ImGui::Text("0x%llX", static_cast<unsigned long long>(item.instance));

                                ImGui::TableSetColumnIndex(1);
                                ImGui::TextUnformatted(item.m_objectClassName.empty() ? "<unknown>" : item.m_objectClassName.c_str());

                                ImGui::TableSetColumnIndex(2);
                                ImGui::TextUnformatted(item.gameObjectName.empty() ? "<unknown>" : item.gameObjectName.c_str());

                                ImGui::TableSetColumnIndex(3);
                                ImGui::Text("%u", static_cast<unsigned>(item.resolveAttempts));

                                ImGui::TableSetColumnIndex(4);
                                ImGui::TextColored(item.hasValidPosition ? good颜色 : bad颜色, item.hasValidPosition ? "Valid" : "Invalid");

                                ImGui::TableSetColumnIndex(5);
                                ImGui::TextWrapped(item.failureReason.empty() ? "<no reason>" : item.failureReason.c_str());

                                ImGui::PopID();
                            }

                            ImGui::EndTable();
                        }
                    }

                    // airdrop

                    if (ImGui::CollapsingHeader("Airdrop Entries"))
                    {
                        if (airdropCount == 0)
                        {
                            ImGui::TextUnformatted("否 successfully resolved airdrops currently cached.");
                        }
                        else if (ImGui::BeginTable("##airdrop_entries", 6,
                                                   ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable |
                                                       ImGuiTableFlags_SizingStretchProp))
                        {
                            ImGui::TableSetupColumn("Instance");
                            ImGui::TableSetupColumn("Position 状态");
                            ImGui::TableSetupColumn("Distance");
                            ImGui::TableSetupColumn("X");
                            ImGui::TableSetupColumn("Y");
                            ImGui::TableSetupColumn("Z");
                            ImGui::TableHeadersRow();

                            for (const auto& item : cacheLoot)
                            {
                                if (item.pending解析 || item.failed)
                                    continue;

                                if (!item.isAirdrop())
                                    continue;

                                ImGui::Table下一等级Row();

                                ImGui::TableSetColumnIndex(0);
                                ImGui::Text("0x%llX", static_cast<unsigned long long>(item.instance));

                                ImGui::TableSetColumnIndex(1);
                                ImGui::TextColored(item.hasValidPosition ? good颜色 : warning颜色, item.hasValidPosition ? "Valid" : "Awaiting Update");

                                ImGui::TableSetColumnIndex(2);
                                ImGui::Text("%d", item.distance);

                                ImGui::TableSetColumnIndex(3);
                                ImGui::Text("%.2f", item.worldLocation.x);

                                ImGui::TableSetColumnIndex(4);
                                ImGui::Text("%.2f", item.worldLocation.y);

                                ImGui::TableSetColumnIndex(5);
                                ImGui::Text("%.2f", item.worldLocation.z);
                            }

                            ImGui::EndTable();
                        }
                    }

                    ImGui::EndTabItem();
                }

                ImGui::EndTabBar();
            }
        }
        if (activePage == 调试Page::Map)
        {
            if (!mainGame.selectedLocation.empty())
            {
                ImGui::TextUnformatted("The below information is for debug / map position corrections, they don't stick!");
                ImGui::Separator();

                ImGui::TextUnformatted("Local Player World Position");

                const PlayerLocal状态Snapshot local状态 = registeredPlayers.getLocal状态Snapshot();
                ImGui::Text("x: %.2f  y: %.2f  z: %.2f", local状态->location.x, local状态->location.y, local状态->location.z);

                ImGui::Separator();

                ImGui::Text("Selected map: %s", mainGame.selectedLocation.c_str());

                ImGui::Spacing();

                ImGui::TextUnformatted("Map Position Correction");
                ImGui::SameLine();

                ImGui::TextDisabled("(?)");
                if (ImGui::IsItemHovered())
                {
                    ImGui::BeginTooltip();
                    ImGui::TextUnformatted("Step controls:");
                    ImGui::BulletText("Click +/- to change by 0.1");
                    ImGui::BulletText("Hold Ctrl and click +/- to change by 1.0");
                    ImGui::EndTooltip();
                }

                ImGui::PushItemWidth(120.0f);

                ImGui::InputFloat("Config X", &currentMap::configX, 0.1f, 1.0f, "%.2f");

                ImGui::InputFloat("Config Y", &currentMap::configY, 0.1f, 1.0f, "%.2f");

                ImGui::InputFloat("Config Scale", &currentMap::configScale, 0.1f, 1.0f, "%.2f");

                // prevent scale going to 0 or negative
                if (currentMap::configScale < 0.1f)
                    currentMap::configScale = 0.1f;

                ImGui::PopItemWidth();

                ImGui::Separator();

                ImGui::Text("Current config: X %.2f | Y %.2f | Scale %.2f", currentMap::configX, currentMap::configY, currentMap::configScale);

                ImGui::Text("Current Loaded Map : %s (X %.2f | Y %.2f)", currentMap::mapPathName.c_str(), currentMap::mapSizeX, currentMap::mapSizeY);
            }
            else
            {
                ImGui::TextUnformatted("NOTE : Only visible when in raid");
            }
        }
        if (activePage == 调试Page::Support)
        {
            static bool includeRecentLogs = true;
            static bool includePlayerIdentity = false;
            static SupportReportResult lastReport;
            static SupportHealthSnapshot supportHealth;
            static auto lastSupportRefresh = std::chrono::steady_clock::time_point{};
            const auto now = std::chrono::steady_clock::now();

            if (lastSupportRefresh == std::chrono::steady_clock::time_point{} || now - lastSupportRefresh >= std::chrono::milliseconds(500))
            {
                supportHealth = CaptureSupportHealthSnapshot();
                lastSupportRefresh = now;
            }

            ImGui::SeparatorText("Support snapshot");
            ImGui::TextWrapped("Export captures the current connection, DMA counters, module pointers, world and local-player state, every cached player pointer, "
                               "camera matrices, aim state, feature counts, input-device diagnostics, performance history and optional recent logs.");
            ImGui::TextDisabled("Two files are created: readable text for people and structured JSON for automated analysis. API 密钥s are never exported.");
            ImGui::Spacing();

            const ImVec4 summary颜色 = supportHealth.errorCount > 0   ? ImVec4(1.0f, 0.30f, 0.30f, 1.0f)
                                          : supportHealth.warningCount > 0 ? ImVec4(1.0f, 0.72f, 0.20f, 1.0f)
                                                                          : ImVec4(0.35f, 0.90f, 0.45f, 1.0f);
            ImGui::TextColored(summary颜色, "Current health: %zu error(s), %zu warning(s)", supportHealth.errorCount, supportHealth.warningCount);

            if (ImGui::BeginTable("##supportHealth", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
            {
                ImGui::TableSetupColumn("Module", ImGuiTableColumnFlags_WidthFixed, 150.0f);
                ImGui::TableSetupColumn("状态", ImGuiTableColumnFlags_WidthFixed, 130.0f);
                ImGui::TableSetupColumn("Details", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableHeadersRow();

                for (const SupportHealthItem& item : supportHealth.items)
                {
                    ImVec4 colour(0.60f, 0.62f, 0.68f, 1.0f);
                    if (item.level == SupportHealth等级::Good)
                        colour = ImVec4(0.35f, 0.90f, 0.45f, 1.0f);
                    else if (item.level == SupportHealth等级::Warning)
                        colour = ImVec4(1.0f, 0.72f, 0.20f, 1.0f);
                    else if (item.level == SupportHealth等级::Error)
                        colour = ImVec4(1.0f, 0.30f, 0.30f, 1.0f);

                    ImGui::Table下一等级Row();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextUnformatted(item.module.c_str());
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextColored(colour, "%s", item.status.c_str());
                    ImGui::TableSetColumnIndex(2);
                    ImGui::TextUnformatted(item.detail.c_str());
                }

                ImGui::EndTable();
            }

            ImGui::Spacing();
            ImGui::SeparatorText("Export options");
            ImGui::Checkbox("Include the retained console log", &includeRecentLogs);
            ImGui::Checkbox("Include player names, profile IDs and account IDs", &includePlayerIdentity);
            if (includePlayerIdentity)
            {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.20f, 1.0f), "Share carefully");
            }

            if (ImGui::Button("Export support report", ImVec2(190.0f, 32.0f)))
                lastReport = ExportSupportReport({ includeRecentLogs, includePlayerIdentity });

            ImGui::SameLine();
            if (ImGui::Button("Copy last summary", ImVec2(160.0f, 32.0f)) && !lastReport.summary.empty())
                ImGui::SetClipboardText(lastReport.summary.c_str());

            ImGui::SameLine();
            if (ImGui::Button("Copy report folder", ImVec2(165.0f, 32.0f)))
                ImGui::SetClipboardText(GetSupportReportDirectory().string().c_str());

            ImGui::TextDisabled("Report folder: %s", GetSupportReportDirectory().string().c_str());

            if (lastReport.success)
            {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "Export complete");
                ImGui::TextWrapped("Text: %s", lastReport.textPath.string().c_str());
                ImGui::TextWrapped("JSON: %s", lastReport.jsonPath.string().c_str());
            }
            else if (!lastReport.error.empty())
            {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(1.0f, 0.30f, 0.30f, 1.0f), "Export failed: %s", lastReport.error.c_str());
            }

            ImGui::Spacing();
            ImGui::SeparatorText("How to use the report");
            ImGui::BulletText("Reproduce the problem and export while it is visible.");
            ImGui::BulletText("Prefer the JSON file when correlating pointers, failures and timings.");
            ImGui::BulletText("Use the text file for Discord or quick human inspection.");
            ImGui::BulletText("Export before reconnecting or leaving the raid so the failing state is preserved.");
        }
        menuLayout::PopContentInset();
        ImGui::EndChild();
    }
    ImGui::End();
}

static void renderLeftIcons()
{
    if (!appGlobals::run雷达.load(std::memory_order_acquire) || !appGlobals::runThreads.load(std::memory_order_acquire))
        return;

    constexpr float buttonSize = menuLayout::WidgetToolbarButtonSize;
    constexpr float buttonSpacing = menuLayout::WidgetToolbarGap;
    constexpr float leftMargin = menuLayout::WidgetToolbarX;
    constexpr float topMargin = menuLayout::WidgetToolbarY;

    const auto leftButton = [&](const char* icon, int index)
    {
        ImGui::SetCursorPos(ImVec2(leftMargin + (index * (buttonSize + buttonSpacing)), topMargin));
        return ImGui::ButtonMenu(icon, ImVec2(buttonSize, buttonSize), ImVec2(0.0f, 2.5f));
    };

    const auto showTooltip = [](const char* tooltip)
    {
        if (!ImGui::IsItemHovered(ImGuiHoveredFlags_Stationary))
            return;

        ImGui::BeginTooltip();
        ImGui::TextUnformatted(tooltip);
        ImGui::EndTooltip();
    };

    const auto toggleWidget = [](bool& widget)
    {
        const bool shouldOpen = !widget;
        appMenu::widgetLoot = false;
        appMenu::widgetExfil = false;
        appMenu::widgetTopLoot = false;
        appMenu::widgetPlayers = false;
        widget = shouldOpen;
    };

    if (leftButton(ICON_FK_STREET_视图, 0))
    {
        mapGlobals::toggleFollowLocal();
        mapGlobals::clearFocusPoint();
    }
    showTooltip("Follow local");

    if (leftButton(ICON_FA_BOX_OPEN, 1))
        toggleWidget(appMenu::widgetLoot);
    showTooltip("Loot");

    if (leftButton(ICON_FK_SIGN_OUT, 2))
        toggleWidget(appMenu::widgetExfil);
    showTooltip("Raid extracts");

    if (leftButton(ICON_FK_CUBES, 3))
        toggleWidget(appMenu::widgetTopLoot);
    showTooltip("Top loot");

    if (leftButton(ICON_FK_USERS, 4))
        toggleWidget(appMenu::widgetPlayers);
    showTooltip("Active players");

    bool hasBlackDivision = false;
    bool hasCultist = false;
    bool hasBoss = false;
    const PlayerSnapshot playerSnapshot = registeredPlayers.getCacheSnapshot();

    for (const Player& player : *playerSnapshot)
    {
        if (!Utils::valid_pointer(player.instance) || player.isDead || player.hasExfiled)
        {
            continue;
        }

        if (player.isBlackDivision)
        {
            hasBlackDivision = true;
            continue;
        }

        if (player.isCultist)
        {
            hasCultist = true;
            continue;
        }

        if (player.isBoss)
            hasBoss = true;
    }

    constexpr float noticeFontSize = 12.0f;
    constexpr float noticeHeight = 16.0f;
    constexpr float noticeSpacing = 2.0f;
    float noticeX = leftMargin + (5.0f * (buttonSize + buttonSpacing));
    float noticeY = 2.0f;
    const auto renderRaid否tice = [&](const char* label, const glm::vec4& colour)
    {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        ImFont* font = ImGui::GetFont();
        const ImVec2 textSize = font->CalcTextSizeA(noticeFontSize, std::numeric_limits<float>::max(), 0.0f, label);
        const ImVec2 windowPosition = ImGui::GetWindowPos();
        const ImVec2 position(windowPosition.x + noticeX, windowPosition.y + noticeY);
        const ImVec2 size(textSize.x + 12.0f, noticeHeight);
        const ImVec2 bottomRight(position.x + size.x, position.y + size.y);
        const ImVec2 textPosition(position.x + 6.0f, position.y + ((noticeHeight - textSize.y) * 0.5f));
        const ImU32 text颜色 = IM_COL32(static_cast<int>(colour.r * 255.0f), static_cast<int>(colour.g * 255.0f), static_cast<int>(colour.b * 255.0f),
                                          static_cast<int>(colour.a * 255.0f));

        drawList->AddRectFilled(position, bottomRight, IM_COL32(35, 37, 40, 245), 2.0f);
        drawList->AddRect(position, bottomRight, text颜色, 2.0f);
        drawList->AddText(font, noticeFontSize, textPosition, text颜色, label);

        if (ImGui::IsMouseHoveringRect(position, bottomRight, true))
            ImGui::SetTooltip("Detected in this raid");

        noticeY += noticeHeight + noticeSpacing;
    };

    if (hasBlackDivision)
        renderRaid否tice("Black Division", coloursGlobals::playerBlackDiv);

    if (hasCultist)
        renderRaid否tice("Cultist", coloursGlobals::playerBoss);

    if (hasBoss)
        renderRaid否tice("Boss", coloursGlobals::playerBoss);
}

static void renderMenuIcons()
{
    // Icons Menu

    std::string settingIcon = ICON_FK_COGS;
    std::string fuserIcon = ICON_FK_TELEVISION;
    std::string filterIcon = ICON_FK_FILTER;
    std::string inputDeviceIcon = ICON_FK_CROSSHAIRS;
    std::string questsIcon = ICON_FK_FILES_O;
    std::string watchlistIcon = ICON_FK_USER;
    std::string widget调试Icon = ICON_FK_STETHOSCOPE;
    std::string shutdownIcon = ICON_FK_TIMES;

    // view port
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    constexpr float sidebarButtonSize = 42.0f;
    constexpr float sidebarRightMargin = 10.0f;
    constexpr float sidebarTop = 10.0f;
    constexpr float sidebarStep = 48.0f;
    const float sidebarX = viewport->Size.x - sidebarButtonSize - sidebarRightMargin;
    const ImVec4 sidebarIcon颜色(0.94f, 0.22f, 0.25f, 1.0f);

    const auto sidebarButton = [&](const char* icon, float y)
    {
        ImGui::SetCursorPos(ImVec2(sidebarX, y));
        ImGui::PushStyleColor(ImGuiCol_Text, sidebarIcon颜色);
        const bool pressed = ImGui::ButtonMenu(icon, ImVec2(sidebarButtonSize, sidebarButtonSize), ImVec2(0.0f, 0.0f));
        ImGui::PopStyleColor();
        return pressed;
    };

    const auto topMenuButton = [&](const char* icon, float x)
    {
        ImGui::SetCursorPos(ImVec2(x, sidebarTop));
        ImGui::PushStyleColor(ImGuiCol_Text, sidebarIcon颜色);
        const bool pressed = ImGui::ButtonMenu(icon, ImVec2(sidebarButtonSize, sidebarButtonSize), ImVec2(0.0f, 0.0f));
        ImGui::PopStyleColor();
        return pressed;
    };

    // Settings Icon
    if (sidebarButton(settingIcon.c_str(), sidebarTop))
    {
        appMenu::appSettings = !appMenu::appSettings;
        closeSettingWindows("settings");
    }
    else
    {
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_Stationary))
        {
            ImGui::BeginTooltip();
            ImGui::Text("Settings");
            ImGui::EndTooltip();
        }
    }

    if (sidebarButton(fuserIcon.c_str(), sidebarTop + sidebarStep))
    {
        appMenu::app融合器 = !appMenu::app融合器;
        closeSettingWindows("fuser");
    }
    else
    {
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_Stationary))
        {
            ImGui::BeginTooltip();
            ImGui::Text("ESP");
            ImGui::EndTooltip();
        }
    }

    if (sidebarButton(inputDeviceIcon.c_str(), sidebarTop + (sidebarStep * 2.0f)))
    {
        appMenu::appInputDevice = !appMenu::appInputDevice;
        closeSettingWindows("inputdevice");
    }
    else
    {
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_Stationary))
        {
            ImGui::BeginTooltip();
            ImGui::Text("MAKCU / FERRUM Settings");
            ImGui::EndTooltip();
        }
    }

    if (sidebarButton(filterIcon.c_str(), sidebarTop + (sidebarStep * 3.0f)))
    {
        appMenu::appLootFilters = !appMenu::appLootFilters;
        closeSettingWindows("lootfilters");
    }
    else
    {
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_Stationary))
        {
            ImGui::BeginTooltip();
            ImGui::Text("Loot Filters");
            ImGui::EndTooltip();
        }
    }

    if (sidebarButton(questsIcon.c_str(), sidebarTop + (sidebarStep * 4.0f)))
    {
        appMenu::appQuests = !appMenu::appQuests;
        closeSettingWindows("quests");
    }
    else
    {
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_Stationary))
        {
            ImGui::BeginTooltip();
            ImGui::Text("Quests");
            ImGui::EndTooltip();
        }
    }

    if (sidebarButton(watchlistIcon.c_str(), sidebarTop + (sidebarStep * 5.0f)))
    {
        appMenu::appWatchList = !appMenu::appWatchList;
        closeSettingWindows("watchlist");
    }
    else
    {
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_Stationary))
        {
            ImGui::BeginTooltip();
            ImGui::Text("WatchList");
            ImGui::EndTooltip();
        }
    }

    if (topMenuButton(widget调试Icon.c_str(), sidebarX - sidebarStep))
    {
        appMenu::widget调试 = !appMenu::widget调试;
    }
    else if (ImGui::IsItemHovered(ImGuiHoveredFlags_Stationary))
    {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("调试");
        ImGui::EndTooltip();
    }

    if (topMenuButton(shutdownIcon.c_str(), sidebarX - (sidebarStep * 2.0f)))
    {
        appGlobals::runThreads.store(false, std::memory_order_release);
        appGlobals::run雷达.store(false, std::memory_order_release);

        void* platformWindow = viewport->PlatformHandleRaw != nullptr ? viewport->PlatformHandleRaw : viewport->PlatformHandle;
        if (HWND window = static_cast<HWND>(platformWindow); window != nullptr)
            ::PostMessageW(window, WM_CLOSE, 0, 0);
    }
    else if (ImGui::IsItemHovered(ImGuiHoveredFlags_Stationary))
    {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("关闭 connection and exit");
        ImGui::EndTooltip();
    }

    if (appMenu::appSettings)
        renderMenuSettings(); // display settings menu screen
    if (appMenu::appLootFilters)
        uiWidgets::renderLootFiltersMenu(); // display loot filters screen

    if (appGlobals::run雷达.load(std::memory_order_acquire) && appGlobals::runThreads.load(std::memory_order_acquire) && appMenu::widgetLoot)
        uiWidgets::renderRaidLootWidget();

    if (appMenu::widget调试)
        render调试Window();

    if (appMenu::app融合器)
        uiWidgets::render融合器Window();

    if (appMenu::appQuests)
        uiWidgets::renderQuestsWindow();

    if (appMenu::appWatchList)
        watchListManager.RenderWindow();

    if (appMenu::appInputDevice)
    {
        RenderInputDeviceWindow(&appMenu::appInputDevice, globals::appWindowAlpha, []() { configManager.SaveConfig(); });
    }
}

// This is where we render certain screens depending on conditions and selections/inputs
static void renderMainScreen()
{

    // Viewport Info
    static ImGuiWindowFlags flags = ImGuiWindowFlags_否BringToFrontOnFocus | ImGuiWindowFlags_否SavedSettings | ImGuiWindowFlags_否Resize |
                                    ImGuiWindowFlags_否Scrollbar | ImGuiWindowFlags_否ScrollWithMouse | ImGuiWindowFlags_否Collapse |
                                    ImGuiWindowFlags_否Decoration;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::Set下一等级WindowPos(ImVec2(viewport->Pos.x, viewport->Pos.y));
    ImGui::Set下一等级WindowSize(ImVec2(viewport->Size.x, viewport->Size.y));

    if (ImGui::Begin("MainScreen", NULL, flags))
    {
        const char* Text = "";

        const bool dma连接ed = memoryGlobals::dma连接ed.load(std::memory_order_acquire);

        const bool processFound = memoryGlobals::processFound.load(std::memory_order_acquire);

        const bool working = mem.IsInitRunning();
        const bool stopping = mem.Is断开连接Requested();

        if (stopping)
        {
            Text = "断开连接ing DMA";
        }
        else if (working && !dma连接ed)
        {
            Text = "连接ing to DMA";
        }
        else if (!dma连接ed)
        {
            Text = "Waiting for DMA 连接ion";
        }
        else if (!processFound)
        {
            Text = "Waiting for Process";
        }
        else if (!appGlobals::run雷达.load(std::memory_order_acquire))
        {
            Text = "Waiting for Raid Start";
        }
        else
        {
            Text = "连接ed";
        }

        const bool waitingForRaid = !appGlobals::run雷达.load(std::memory_order_acquire);
        RenderWaitingSnow(waitingForRaid);

        // display text if not in raid or run雷达 is not set true
        if (waitingForRaid)
        {
            ImVec2 centerScreen = viewport->GetWorkCenter();

            ImFont* radarFont = GetSelected雷达Font();
            if (radarFont != nullptr)
                ImGui::PushFont(radarFont);

            Draw雷达MainText(centerScreen.x, centerScreen.y, {1, 0, 0, 1}, Text);

            const bool showDma连接ionHint = !dma连接ed && !working && !stopping;
            const float statusTextY = showDma连接ionHint ? centerScreen.y + 72.0f : centerScreen.y + 45.0f;

            if (showDma连接ionHint)
            {
                Draw雷达SubText(centerScreen.x, centerScreen.y + 42.0f, {1, 1, 1, 1}, "连接 from Settings menu -->");
            }

            Draw雷达SubText(centerScreen.x, statusTextY, {1, 1, 1, 1}, globals::radarSubText.c_str());

            setCurrentMapSpecs = false;

            if (radarFont != nullptr)
                ImGui::PopFont();
        }
        else
        {
            // consider in raid? render what we only have access to in raid!
            uiWidgets::ensureSelectedMapLoaded();
            uiWidgets::renderMapDetails();

            ImFont* radarFont = GetSelected雷达Font();
            if (radarFont != nullptr)
                ImGui::PushFont(radarFont);

            // render what we want on map as run雷达 is true
            drawExfils();
            drawGrenades();
            drawTripwires();
            drawLoot();
            drawQuests();

            // Player markers and their labels must remain above every map entity.
            drawLocalPlayer();
            drawPlayers();

            if (radarFont != nullptr)
                ImGui::PopFont();

            render雷达PlayerCounts();

            if (!radarGlobals::minimalView)
                g_AimViewWidget.Render((ImVec2&)espGlobals::gameRes);
        }

        const bool raidWidgetsAvailable = appGlobals::run雷达.load(std::memory_order_acquire) && appGlobals::runThreads.load(std::memory_order_acquire);
        if (raidWidgetsAvailable)
        {
            drawWidgetPlayers();
            drawWidgetExfils();
            drawWidgetTopLoot();
            renderLeftIcons();
        }

        renderMenuIcons();
        renderBottomInfo();
        renderRosterMismatchWarning();
        render雷达否tice();
        RenderHolidaySleigh();
    }
    ImGui::End();
}

static void renderVersionMismatch否tice()
{
    if (!globals::showVersionMismatchWarning)
        return;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    ImGui::Set下一等级WindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::Set下一等级WindowSize(ImVec2(460.0f, 0.0f), ImGuiCond_Appearing);

    const ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_否Collapse | ImGuiWindowFlags_否Docking | ImGuiWindowFlags_否Move |
                                   ImGuiWindowFlags_否Resize | ImGuiWindowFlags_否SavedSettings;

    if (ImGui::Begin("Version notice###VersionMismatch否tice", &globals::showVersionMismatchWarning, flags))
    {
        if (ImGui::IsWindowAppearing())
            ImGui::SetWindowFocus();

        ImGui::TextWrapped("Application version outdated");
        ImGui::Spacing();
        ImGui::Text("Installed version: %s", globals::appVersion.c_str());
        ImGui::Text("Latest version:  %s", globals::latestAppVersion.c_str());
        ImGui::Spacing();
        ImGui::TextWrapped("You can continue using this version. Updating is recommended.");
        ImGui::Spacing();

        if (ImGui::Button("Continue", ImVec2(120.0f, 0.0f)))
            globals::showVersionMismatchWarning = false;
    }
    ImGui::End();
}

static void load_styles()
{
    ImVec4* colors = ImGui::GetStyle().Colors;
    // Compact charcoal theme: neutral input boxes, red accents, and no green.
    colors[ImGuiCol_Text] = ImVec4(0.91f, 0.91f, 0.89f, 1.00f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.48f, 0.48f, 0.46f, 1.00f);
    colors[ImGuiCol_WindowBg] = ImVec4(0.045f, 0.050f, 0.055f, 1.00f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.065f, 0.070f, 0.075f, 0.96f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.090f, 0.095f, 0.100f, 1.00f);
    colors[ImGuiCol_Border] = ImVec4(0.28f, 0.29f, 0.29f, 0.82f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.26f, 0.27f, 0.27f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.34f, 0.35f, 0.35f, 1.00f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.40f, 0.40f, 0.39f, 1.00f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.070f, 0.075f, 0.080f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.105f, 0.045f, 0.050f, 1.00f);
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.090f, 0.095f, 0.100f, 1.00f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.035f, 0.040f, 0.045f, 1.00f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.30f, 0.31f, 0.31f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.43f, 0.43f, 0.42f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.56f, 0.14f, 0.17f, 1.00f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.95f, 0.19f, 0.23f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.73f, 0.16f, 0.19f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(1.00f, 0.30f, 0.33f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.16f, 0.17f, 0.18f, 1.00f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.43f, 0.10f, 0.13f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.72f, 0.13f, 0.16f, 1.00f);
    colors[ImGuiCol_Header] = ImVec4(0.36f, 0.08f, 0.11f, 0.90f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.53f, 0.12f, 0.15f, 1.00f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.72f, 0.14f, 0.17f, 1.00f);
    colors[ImGuiCol_Separator] = ImVec4(0.35f, 0.12f, 0.14f, 0.72f);
    colors[ImGuiCol_SeparatorHovered] = ImVec4(0.74f, 0.16f, 0.19f, 1.00f);
    colors[ImGuiCol_SeparatorActive] = ImVec4(0.94f, 0.22f, 0.25f, 1.00f);
    colors[ImGuiCol_ResizeGrip] = ImVec4(0.48f, 0.12f, 0.15f, 0.58f);
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.70f, 0.16f, 0.19f, 0.82f);
    colors[ImGuiCol_ResizeGripActive] = ImVec4(0.94f, 0.22f, 0.25f, 1.00f);
    colors[ImGuiCol_Tab] = ImVec4(0.12f, 0.13f, 0.14f, 1.00f);
    colors[ImGuiCol_TabHovered] = ImVec4(0.48f, 0.11f, 0.14f, 1.00f);
    colors[ImGuiCol_TabActive] = ImVec4(0.62f, 0.13f, 0.16f, 1.00f);
    colors[ImGuiCol_TabUnfocused] = ImVec4(0.10f, 0.11f, 0.12f, 1.00f);
    colors[ImGuiCol_TabUnfocusedActive] = ImVec4(0.38f, 0.09f, 0.12f, 1.00f);
    colors[ImGuiCol_PlotLines] = ImVec4(0.88f, 0.20f, 0.23f, 1.00f);
    colors[ImGuiCol_PlotHistogram] = ImVec4(0.88f, 0.20f, 0.23f, 1.00f);
    colors[ImGuiCol_TextSelectedBg] = ImVec4(0.66f, 0.13f, 0.16f, 0.68f);
    colors[ImGuiCol_NavHighlight] = ImVec4(0.94f, 0.22f, 0.25f, 1.00f);
    colors[ImGuiCol_TableHeaderBg] = ImVec4(0.16f, 0.17f, 0.18f, 1.00f);
    colors[ImGuiCol_TableBorderStrong] = ImVec4(0.30f, 0.31f, 0.31f, 0.82f);
    colors[ImGuiCol_TableBorderLight] = ImVec4(0.20f, 0.21f, 0.22f, 0.82f);
    colors[ImGuiCol_TableRowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_TableRowBgAlt] = ImVec4(0.11f, 0.12f, 0.13f, 0.52f);
    colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.64f);

    ImGuiStyle* style = &ImGui::GetStyle();
    {
        style->WindowPadding = ImVec2(8, 8);
        style->WindowBorderSize = 1.f;
        style->WindowRounding = 2.f;
        style->ChildRounding = 1.f;
        style->ChildBorderSize = 1.f;
        style->PopupRounding = 1.f;

        style->FramePadding = ImVec2(6, 3);
        style->FrameRounding = 1.f;
        style->FrameBorderSize = 1.f;
        style->ItemSpacing = ImVec2(8, 4);
        style->ItemInnerSpacing = ImVec2(6, 4);
        style->CellPadding = ImVec2(6, 4);
        style->ScrollbarSize = 10.f;
        style->ScrollbarRounding = 1.f;
        style->GrabMinSize = 9.f;
        style->GrabRounding = 1.f;
        style->TabRounding = 1.f;
    }
}

bool renderThread()
{
    bool done = false;
    bool doOnce = false;

    // Create application window
    // ImGui_ImplWin32_EnableDpiAwareness();
    std::wstring windowTitle = L"MeatyEFT - " + std::wstring(globals::appVersion.begin(), globals::appVersion.end());

    WNDCLASSEXW wc = {sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr, windowTitle.c_str(), nullptr};
    wc.hIcon = static_cast<HICON>(::LoadImageW(wc.hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, ::GetSystemMetrics(SM_CXICON),
                                               ::GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR | LR_SHARED));
    wc.hIconSm = static_cast<HICON>(::LoadImageW(wc.hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, ::GetSystemMetrics(SM_CXSMICON),
                                                 ::GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR | LR_SHARED));
    ::RegisterClassExW(&wc);
    HWND hwnd = ::CreateWindowW(wc.lpszClassName, windowTitle.c_str(), WS_OVERLAPPEDWINDOW, 100, 100, 1280, 800, nullptr, nullptr, wc.hInstance, nullptr);

    // Initialize Direct3D
    if (!CreateDeviceD3D(hwnd))
    {
        CleanupDeviceD3D();
        ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    // Show the window
    Apply雷达WindowSettings(hwnd);
    ::UpdateWindow(hwnd);

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard; // Enable Keyboard Controls
    // io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls
    // io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;         // Enable Docking
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable; // Enable Multi-Viewport / Platform Windows
    // io.ConfigViewports否AutoMerge = true;
    // io.ConfigViewports否TaskBarIcon = true;

    io.IniFilename = "INImeatyEFT.ini";

    // Setup Dear ImGui style
    ImGui::StyleColorsDark();
    // ImGui::StyleColorsLight();

    // When viewports are enabled we tweak WindowRounding/WindowBg so platform windows can look identical to regular ones.
    ImGuiStyle& style = ImGui::GetStyle();
    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    {
        style.WindowRounding = 0.0f;
        style.Colors[ImGuiCol_WindowBg].w = 1.0f;
    }

    if (!doOnce)
    {
        load_styles();
        doOnce = true;
    }

    // Setup Platform/Renderer backends
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX9_Init(g_pd3dDevice);

    // Load Fonts
    // - If no fonts are loaded, dear imgui will use the default font. You can also load multiple fonts and use ImGui::PushFont()/PopFont() to select them.
    // - AddFontFromFileTTF() will return the ImFont* so you can store it if you need to select the font among multiple.
    // - If the file cannot be loaded, the function will return a nullptr. Please handle those errors in your application (e.g. use an assertion, or display an
    // error and quit).
    // - The fonts will be rasterized at a given size (w/ oversampling) and stored into a texture when calling ImFontAtlas::Build()/GetTexDataAsXXXX(), which
    // ImGui_ImplXXXX_NewFrame below will call.
    // - Use '#define IMGUI_ENABLE_FREETYPE' in your imconfig file to use Freetype for higher quality font rendering.
    // - Read 'docs/FONTS.md' for more instructions and details.
    // - Remember that in C/C++ if you want to include a backslash \ in a string literal you need to write a double backslash \\ !
    // io.Fonts->AddFontDefault();
    // io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\segoeui.ttf", 18.0f);
    // io.Fonts->AddFontFromFileTTF("../../misc/fonts/DroidSans.ttf", 16.0f);
    // io.Fonts->AddFontFromFileTTF("../../misc/fonts/Roboto-Medium.ttf", 16.0f);
    // io.Fonts->AddFontFromFileTTF("../../misc/fonts/Cousine-Regular.ttf", 15.0f);
    // ImFont* font = io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\ArialUni.ttf", 18.0f, nullptr, io.Fonts->GetGlyphRangesJapanese());
    // IM_ASSERT(font != nullptr);

    // ImFont* font = io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\Calibri.ttf", 12.0f, NULL, io.Fonts->GetGlyphRangesDefault());

    // Other Fonts
    // io.Fonts->AddFontFromMemoryTTF((void*)Font, sizeof(Font), 16.0f, NULL, io.Fonts->GetGlyphRangesJapanese());
    io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\msyh.ttc", 17.0f, NULL, io.Fonts->GetGlyphRangesChineseSimplifiedCommon());

    // Font Awesome 7 Free (solid). Legacy ICON_FK_* names are mapped in
    // IconsFontAwesomeCompat.h so radar markers retain their established glyphs.
    float iconFontSize = 17.f;
    static const ImWchar icons_ranges[] = {ICON_MIN_FA, ICON_MAX_16_FA, 0};
    ImFontConfig icons_config;
    icons_config.MergeMode = true;
    icons_config.PixelSnapH = true;
    if (!io.Fonts->AddFontFromFileTTF(FONT_ICON_FILE_NAME_FAS, iconFontSize, &icons_config, icons_ranges))
    {
        LOGS.logError("Unable to load Font Awesome 7 from " FONT_ICON_FILE_NAME_FAS);
    }

    const char* const radarFontPaths[雷达FontFamilyCount][雷达FontWeightCount] = {{"C:\\Windows\\Fonts\\segoeui.ttf", "C:\\Windows\\Fonts\\segoeuib.ttf"},
                                                                                    {"C:\\Windows\\Fonts\\arial.ttf", "C:\\Windows\\Fonts\\arialbd.ttf"},
                                                                                    {"C:\\Windows\\Fonts\\tahoma.ttf", "C:\\Windows\\Fonts\\tahomabd.ttf"}};

    for (int familyIndex = 0; familyIndex < 雷达FontFamilyCount; ++familyIndex)
    {
        for (int weightIndex = 0; weightIndex < 雷达FontWeightCount; ++weightIndex)
        {
            ImFont* const radarFont =
                io.Fonts->AddFontFromFileTTF(radarFontPaths[familyIndex][weightIndex], 雷达FontSize, NULL, io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
            radarFonts[familyIndex][weightIndex] = radarFont;

            if (radarFont == nullptr)
            {
                LOGS.logError("Unable to load radar font from " + std::string(radarFontPaths[familyIndex][weightIndex]));
                continue;
            }

            ImFontConfig radarIconsConfig;
            radarIconsConfig.MergeMode = true;
            radarIconsConfig.PixelSnapH = true;
            radarIconsConfig.DstFont = radarFont;
            if (!io.Fonts->AddFontFromFileTTF(FONT_ICON_FILE_NAME_FAS, 雷达FontSize, &radarIconsConfig, icons_ranges))
            {
                LOGS.logError("Unable to merge Font Awesome 7 into radar font " + std::string(雷达FontNames[familyIndex]));
            }
        }
    }

    if (!LoadHolidaySleighAnimation())
        LOGS.logWarn("Unable to load the holiday sleigh animation");

    // IM_ASSERT(font != nullptr);

    // Our state
    ImVec4 clear_color = ImVec4(0.0f, 0.0f, 0.0f, 1.00f);

    // Main loop

    while (!done)
    {
        const auto radarFrameStart = std::chrono::steady_clock::now();

        // Poll and handle messages (inputs, window resize, etc.)
        // See the WndProc() function below for our to dispatch events to the Win32 backend.
        MSG msg;
        while (::PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE))
        {
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
            if (msg.message == WM_QUIT)
                done = true;
        }
        if (done)
            break;

        // Handle lost D3D9 device
        if (g_DeviceLost)
        {
            HRESULT hr = g_pd3dDevice->TestCooperative等级();
            if (hr == D3DERR_DEVICELOST)
            {
                ::Sleep(10);
                continue;
            }
            if (hr == D3DERR_DEVICENOTRESET)
                重置Device();
            g_DeviceLost = false;
        }

        // Handle window resize (we don't resize directly in the WM_SIZE handler)
        if (g_ResizeWidth != 0 && g_ResizeHeight != 0)
        {
            g_d3dpp.BackBufferWidth = g_ResizeWidth;
            g_d3dpp.BackBufferHeight = g_ResizeHeight;
            g_ResizeWidth = g_ResizeHeight = 0;
            重置Device();
        }

        // Start the Dear ImGui frame
        ImGui_ImplDX9_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        web雷达.PublishFrame();

        Update健身房Diagnostics();

        // Our app function for rendering whats on screen
        renderMainScreen();
        renderVersionMismatch否tice();

        // Rendering
        ImGui::EndFrame();

        ImGui::GetIO().FontGlobalScale = globals::appTextScale;

        g_pd3dDevice->SetRender状态(D3DRS_ZENABLE, D3DZB_FALSE);
        g_pd3dDevice->SetRender状态(D3DRS_ALPHABLENDENABLE, TRUE);
        g_pd3dDevice->SetRender状态(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        g_pd3dDevice->SetRender状态(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        D3DCOLOR clear_col_dx = D3DCOLOR_RGBA((int)(clear_color.x * clear_color.w * 255.0f), (int)(clear_color.y * clear_color.w * 255.0f),
                                              (int)(clear_color.z * clear_color.w * 255.0f), (int)(clear_color.w * 255.0f));
        g_pd3dDevice->清除(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, clear_col_dx, 1.0f, 0);
        if (g_pd3dDevice->BeginScene() >= 0)
        {
            ImGui::Render();

            ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());

            g_pd3dDevice->EndScene();
        }

        // Update and Render additional Platform Windows
        if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
        {
            ImGui::UpdatePlatformWindows();
            ImGui::RenderPlatformWindowsDefault();
        }

        HRESULT result = g_pd3dDevice->Present(nullptr, nullptr, nullptr, nullptr);
        if (result == D3DERR_DEVICELOST)
            g_DeviceLost = true;

        const double radarFpsLimit = std::clamp(static_cast<double>(globals::app雷达MaxFPS), 15.0, 240.0);
        const auto radarFrameDuration = std::chrono::duration<double>(1.0 / radarFpsLimit);

        std::this_thread::sleep_until(radarFrameStart + std::chrono::duration_cast<std::chrono::steady_clock::duration>(radarFrameDuration));
    }

    GYM.Stop();

    // Cleanup
    ReleaseHolidaySleighAnimation();
    ImGui_ImplDX9_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    ::DestroyWindow(hwnd);
    ::UnregisterClassW(wc.lpszClassName, wc.hInstance);

    return 0;
}

// Helper functions
bool CreateDeviceD3D(HWND hWnd)
{
    if ((g_pD3D = Direct3DCreate9(D3D_SDK_VERSION)) == nullptr)
        return false;

    // Create the D3DDevice
    ZeroMemory(&g_d3dpp, sizeof(g_d3dpp));
    g_d3dpp.Windowed = TRUE;
    g_d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    g_d3dpp.BackBufferFormat = D3DFMT_UNKNOWN; // 还需 to use an explicit format with alpha if needing per-pixel alpha composition.
    g_d3dpp.EnableAutoDepthStencil = TRUE;
    g_d3dpp.AutoDepthStencilFormat = D3DFMT_D16;
    g_d3dpp.PresentationInterval = D3DPRESENT_INTERVAL_ONE; // Present with vsync
    // g_d3dpp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;   // Present without vsync, maximum unthrottled framerate
    if (g_pD3D->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hWnd, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED, &g_d3dpp, &g_pd3dDevice) <
        0)
        return false;

    return true;
}

void CleanupDeviceD3D()
{
    if (g_pd3dDevice)
    {
        g_pd3dDevice->Release();
        g_pd3dDevice = nullptr;
    }
    if (g_pD3D)
    {
        g_pD3D->Release();
        g_pD3D = nullptr;
    }
}

void 重置Device()
{
    ImGui_ImplDX9_InvalidateDeviceObjects();
    HRESULT hr = g_pd3dDevice->重置(&g_d3dpp);
    if (hr == D3DERR_INVALIDCALL)
        IM_ASSERT(0);
    ImGui_ImplDX9_CreateDeviceObjects();
}

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0 // From Windows SDK 8.1+ headers
#endif

// Forward declare message handler from imgui_impl_win32.cpp
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// Win32 message handler
// You can read the io.WantCaptureMouse, io.WantCaptureKeyboard flags to tell if dear imgui wants to use your inputs.
// - When io.WantCaptureMouse is true, do not dispatch mouse input data to your main application, or clear/overwrite your copy of the mouse data.
// - When io.WantCaptureKeyboard is true, do not dispatch keyboard input data to your main application, or clear/overwrite your copy of the keyboard data.
// Generally you may always pass all inputs to dear imgui, and hide them from your application based on those two flags.
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg)
    {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED)
            return 0;
        g_ResizeWidth = (UINT)LOWORD(lParam); // Queue resize
        g_ResizeHeight = (UINT)HIWORD(lParam);
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) // Disable ALT application menu
            return 0;
        break;
    case WM_DESTROY:
        ::PostQuitMessage(0);
        return 0;
    case WM_DPICHANGED:
        if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DpiEnableScaleViewports)
        {
            // const int dpi = HIWORD(wParam);
            // printf("WM_DPICHANGED to %d (%.0f%%)\n", dpi, (float)dpi / 96.0f * 100.0f);
            const RECT* suggested_rect = (RECT*)lParam;
            ::SetWindowPos(hWnd, nullptr, suggested_rect->left, suggested_rect->top, suggested_rect->right - suggested_rect->left,
                           suggested_rect->bottom - suggested_rect->top, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        break;
    }
    return ::DefWindowProcW(hWnd, msg, wParam, lParam);
}
