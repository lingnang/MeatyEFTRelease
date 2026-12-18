#include "物品Widget.h"

#include "../includes.h"
#include "../config.h"
#include "../globals.h"
#include "../maps.h"
#include "../menuLayout.h"
#include "../../Tarkov/GameWorld/物品/物品.h"
#include "../../Tarkov/GameWorld/物品/愿望清单.h"
#include "../../Tarkov/GameWorld/QuestManager.h"
#include "../../Web/TarkovDev/TarkovDevClient.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <limits>
#include <unordered_map>

namespace uiWidgets
{
static char filter名称[128] = "";

static void customChildWindowWithTitle(const char* title, const ImVec2& size)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 position = ImGui::GetCursorScreenPos();
    const float titleHeight = ImGui::GetFontSize() + ImGui::GetStyle().FramePadding.y * 2.0f;
    const ImU32 borderColor = ImGui::GetColorU32(ImGuiCol_Border);

    drawList->添加Rect(position, ImVec2(position.x + size.x, position.y + size.y), borderColor);

    const ImVec2 titlePosition = ImVec2(
        position.x + ImGui::GetStyle().FramePadding.x,
        position.y - titleHeight / 2.0f);
    const ImVec2 titleSize = ImGui::CalcTextSize(title);

    drawList->添加RectFilled(
        titlePosition,
        ImVec2(titlePosition.x + titleSize.x, titlePosition.y + titleHeight),
        ImGui::GetColorU32(ImGuiCol_WindowBg));

    ImGui::SetCursorScreenPos(ImVec2(position.x + 7.0f, position.y + 6.0f - titleHeight / 2.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.94f, 0.22f, 0.25f, 1.0f));
    ImGui::TextUnformatted(title);
    ImGui::PopStyleColor();
}

void Show添加FilterPopup(bool* open) {
    if (*open) {
        ImGui::OpenPopup("添加筛选器");
        *open = false;
    }

    if (ImGui::BeginPopupModal("添加筛选器", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {

        //default values
        static bool filterActive = false;
        static ImVec4 filter颜色 = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);

        ImGui::InputText("筛选器名称", filter名称, IM_ARRAYSIZE(filter名称));


        if (ImGui::Button("添加", ImVec2(90, 29))) {
            // Generate a new ID
            long newId = lootFilters.empty() ? 1 : lootFilters.back().id + 1;
            // 添加 new filter to the vector
            lootFilters.push_back({ newId, filterActive, filter名称, glm::vec4(filter颜色.x, filter颜色.y, filter颜色.z, filter颜色.w) });
            //save updated json!
            configManager.Save物品FilterConfig();

            // 关闭 the popup
            filter名称[0] = '\0';

            ImGui::关闭CurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("取消", ImVec2(90, 29))) {
            // 关闭 the popup without adding
            filter名称[0] = '\0';
            ImGui::关闭CurrentPopup();


        }

        ImGui::EndPopup();
    }
}

// Function to compare items for sorting
bool CompareGameItems(const gameItemList& a, const gameItemList& b, ImGuiTableSortSpecs* sortSpecs) {
    for (int n = 0; n < sortSpecs->SpecsCount; n++) {
        const ImGuiTableColumnSortSpecs* sortSpec = &sortSpecs->Specs[n];
        int delta = 0;
        switch (sortSpec->ColumnIndex) {
        case 0: delta = (a.name < b.name) ? -1 : (a.name > b.name) ? 1 : 0; break;
        case 1: delta = (a.traderPrice < b.traderPrice) ? -1 : (a.traderPrice > b.traderPrice) ? 1 : 0; break;
        case 2: delta = (a.marketPrice < b.marketPrice) ? -1 : (a.marketPrice > b.marketPrice) ? 1 : 0; break;
        }
        if (delta != 0)
            return (sortSpec->SortDirection == ImGuiSortDirection_Ascending) ? delta < 0 : delta > 0;
    }
    return false;
}

// Convert a string to lowercase
std::string toLower(const std::string& str) {
    std::string lowerStr = str;
    std::transform(lowerStr.begin(), lowerStr.end(), lowerStr.begin(),
        [](unsigned char c) { return std::tolower(c); });
    return lowerStr;
}

// Function to format the price
std::string FormatPrice(long price) {
    std::ostringstream oss;
    if (price >= 1000000) {
        oss << std::fixed << std::setprecision(2) << static_cast<float>(price) / 1000000 << "m";
    }
    else if (price >= 1000) {
        oss << price / 1000 << "k";
    }
    else {
        oss << price;
    }
    return oss.str();
}

bool IsItemInAny物品Filters(const std::vector<物品Filters>& lootFilters, const std::string& bsgid) {
    for (const auto& filter : lootFilters) {
        if (std::any_of(filter.lootItems.begin(), filter.lootItems.end(),
            [&bsgid](const lootFilterItems& item) { return item.bsgid == bsgid; })) {
            return true;
        }
    }
    return false;
}

std::string searchQuery;
void ShowGameItemListTable(物品Filters& current物品Filter) {
    ImVec2 tableSize = ImVec2(586.f, 600.0f); // Set the desired size for the table

    if (ImGui::BeginTable("GameItemListTable", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Sortable, tableSize)) {
        // Set up the table columns
        ImGui::TableSetupColumn("Item 名称", ImGuiTableColumnFlags_WidthFixed, 370.f);
        ImGui::TableSetupColumn("商人价", ImGuiTableColumnFlags_WidthFixed, 60.f);
        ImGui::TableSetupColumn("市场价", ImGuiTableColumnFlags_WidthFixed, 60.f);
        ImGui::TableSetupColumn("添加", ImGuiTableColumnFlags_WidthFixed, 50.f);
        ImGui::TableHeadersRow();

        // Handle sorting
        ImGuiTableSortSpecs* sortSpecs = ImGui::TableGetSortSpecs();
        if (sortSpecs && sortSpecs->SpecsDirty) {
            std::sort(marketList.begin(), marketList.end(),
                [sortSpecs](const gameItemList& a, const gameItemList& b) { return CompareGameItems(a, b, sortSpecs); });
            sortSpecs->SpecsDirty = false;
        }


        // Iterate through the gameItems vector and display each entry
        std::string lower搜索Query = toLower(searchQuery);
        for (size_t i = 0; i < marketList.size(); ++i) {
            std::string lowerItem名称 = toLower(marketList[i].name);
            if (lower搜索Query.empty() || lowerItem名称.find(lower搜索Query) != std::string::npos) {
                ImGui::TableNextRow();

                // 名称 column
                ImGui::TableSetColumnIndex(0);
                ImGui::Text("%s", marketList[i].name.c_str());

                // 商人价 Price column
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%s", FormatPrice(marketList[i].traderPrice).c_str());

                // 市场价 Price column
                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%s", FormatPrice(marketList[i].marketPrice).c_str());

                // 添加 button column
                ImGui::TableSetColumnIndex(3);

                if (!IsItemInAny物品Filters(lootFilters, marketList[i].bsgid)) {
                    //if (ImGui::Button(("+##" + marketList[i].bsgid).c_str(),ImVec2(20,20))) {
                    if (ImGui::Selectable((" + ##" + marketList[i].bsgid).c_str(), false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
                        // Create a new lootFilterItems entry and populate it with data from gameItems[i]
                        lootFilterItems newItem;
                        newItem.bsgid = marketList[i].bsgid;
                        newItem.name = marketList[i].name;
                        newItem.short名称 = marketList[i].short名称;
                        newItem.traderPrice = marketList[i].traderPrice;
                        newItem.marketPrice = marketList[i].marketPrice;

                        // 添加 the new item to the current物品Filter's lootItems vector
                        current物品Filter.lootItems.push_back(newItem);
                        configManager.Save物品FilterConfig();
                    }
                }


            }
        }

        ImGui::EndTable();
    }
}

// Function to show the add loot popup
char searchBuffer[128] = "";
void Show添加物品Popup(bool* open, 物品Filters& current物品Filter) {
    if (*open) {
        ImGui::OpenPopup("添加 物品");
        *open = false;
    }

    // Set the next window size to a fixed size
    ImGui::SetNextWindowSize(ImVec2(600, 700), ImGuiCond_Always);
    bool isOpen = true;

    if (ImGui::BeginPopupModal("添加 物品", &isOpen, ImGuiWindowFlags_NoResize)) {
        if (!isOpen) {
            searchBuffer[0] = '\0';
            searchQuery.clear();
            ImGui::关闭CurrentPopup();


        }
        // Text input for search

        if (ImGui::InputText("搜索", searchBuffer, IM_ARRAYSIZE(searchBuffer))) {
            searchQuery = searchBuffer;
        }

        ImGui::SetCursorPos(ImVec2(5, 80));
        ShowGameItemListTable(current物品Filter);

        ImGui::EndPopup();
    }

}

//helpers for render
static void Draw物品ListInfoTooltip(const 物品Entity& loot)
{
    ImGui::BeginTooltip();

    ImGui::Text("m_itemObject: 0x%llX", loot.m_itemObject);
    ImGui::Text("m_interactiveClass: 0x%llX", loot.m_interactiveClass);
    ImGui::Text("m_baseObject: 0x%llX", loot.m_baseObject);
    ImGui::Text("m_gameObject: 0x%llX", loot.m_gameObject);
    ImGui::Text("m_pGameObject名称: 0x%llX", loot.m_pGameObject名称);
    ImGui::Text("m_objectClass名称: %s", loot.m_objectClass名称.c_str());
    ImGui::Text("m_objectClass: 0x%llX", loot.m_objectClass);
    ImGui::Text("m_pointerToTransform1: 0x%llX", loot.m_pointerToTransform1);
    ImGui::Text("m_pointerToTransform2: 0x%llX", loot.m_pointerToTransform2);

    ImGui::Separator();

    ImGui::Text("worldLocation: %.2f, %.2f, %.2f",
        loot.worldLocation.x, loot.worldLocation.y, loot.worldLocation.z);

    ImGui::Text("gameObject名称: %s", loot.gameObject名称.c_str());
    ImGui::Text("bsgId: %s", loot.bsgId.c_str());
    ImGui::Text("long名称: %s", loot.long名称.c_str());
    ImGui::Text("short名称: %s", loot.short名称.c_str());

    ImGui::Separator();

    ImGui::Text("avg市场价Price: %d", loot.avg市场价Price);
    ImGui::Text("traderPrice: %d", loot.traderPrice);
    ImGui::Text("corpseValue: %d", loot.getCorpseValue());

    ImGui::Separator();

    ImGui::Text("isItem: %s", loot.isItem() ? "true" : "false");
    ImGui::Text("isContainer: %s", loot.isContainer() ? "true" : "false");
    ImGui::Text("isQuestItem: %s", loot.isQuestItem() ? "true" : "false");
    ImGui::Text("isCorpse: %s", loot.isCorpse() ? "true" : "false");
    ImGui::Text("wanted: %s", loot.wanted ? "true" : "false");
    ImGui::Text("filter收藏: %s", loot.filter收藏 ? "true" : "false");
    ImGui::Text("force收藏: %s", loot.force收藏 ? "true" : "false");

    ImGui::Text("color: %.2f, %.2f, %.2f, %.2f",
        loot.color.x, loot.color.y, loot.color.z, loot.color.w);

    ImGui::EndTooltip();
}

static void Build物品ListDebugRows(
    std::vector<物品Entity>& lootCache,
    std::vector<物品Entity*>& normal物品Rows,
    std::vector<物品Entity*>& quest物品Rows,
    std::vector<物品Entity*>& wantedRows)
{
    normal物品Rows.clear();
    quest物品Rows.clear();
    wantedRows.clear();

    normal物品Rows.reserve(lootCache.size());
    quest物品Rows.reserve(lootCache.size());
    wantedRows.reserve(lootCache.size());

    for (auto& loot : lootCache)
    {
        if (loot.isContainer())
            continue;

        if (loot.isCorpse())
            continue;

        if (loot.isQuestItem())
        {
            quest物品Rows.push_back(&loot);

            if (loot.wanted || loot.force收藏)
                wantedRows.push_back(&loot);

            continue;
        }

        if (loot.isItem())
        {
            normal物品Rows.push_back(&loot);

            if (loot.wanted || loot.force收藏)
                wantedRows.push_back(&loot);
        }
    }
}

static void Draw物品ListDebugTable(std::vector<物品Entity*>& rows, const char* tableId)
{
    if (!ImGui::BeginTable(tableId, 5,
        ImGuiTableFlags_RowBg |
        ImGuiTableFlags_Borders |
        ImGuiTableFlags_ScrollY |
        ImGuiTableFlags_Resizable))
    {
        return;
    }

    ImGui::TableSetupColumn("收藏", ImGuiTableColumnFlags_WidthFixed, 52.0f);
    ImGui::TableSetupColumn("Force", ImGuiTableColumnFlags_WidthFixed, 46.0f);
    ImGui::TableSetupColumn("Short 名称", ImGuiTableColumnFlags_WidthStretch, 220.0f);
    ImGui::TableSetupColumn("BSG ID", ImGuiTableColumnFlags_WidthStretch, 260.0f);
    ImGui::TableSetupColumn("Info", ImGuiTableColumnFlags_WidthFixed, 30.0f);
    ImGui::TableHeadersRow();

    for (size_t i = 0; i < rows.size(); ++i)
    {
        物品Entity* loot = rows[i];
        if (!loot)
            continue;

        ImGui::TableNextRow();
        ImGui::PushID(loot);

        // 收藏 is the final display state. It is intentionally read-only:
        // rule-owned entries cannot be manually changed.
        ImGui::TableSetColumnIndex(0);
        bool wantedTick = loot->wanted;
        ImGui::BeginDisabled();
        ImGui::Checkbox("##wanted", &wantedTick);
        ImGui::EndDisabled();

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::SetTooltip(
                loot->filter收藏
                    ? "收藏 by an active loot rule"
                    : "Currently shown on the radar");
        }

        // Only items not selected by an active rule can be forced manually.
        ImGui::TableSetColumnIndex(1);
        bool force收藏 = loot->force收藏;
        const bool forceLocked =
            loot->filter收藏 || loot->pendingResolve || loot->failed;
        ImGui::BeginDisabled(forceLocked);
        if (ImGui::Checkbox("##force收藏", &force收藏))
        {
            物品.set物品收藏(
                loot->instance,
                force收藏,
                coloursGlobals::value物品颜色);
            loot->force收藏 = force收藏;
            loot->wanted = force收藏;
        }
        ImGui::EndDisabled();

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip(
                forceLocked
                    ? "Items selected by active rules cannot be force-changed"
                    : "Force this individual item to display");

        // Short 名称
        ImGui::TableSetColumnIndex(2);
        const std::string short名称 = TrimEFT(loot->short名称);
        const std::string long名称 = TrimEFT(loot->long名称);

        ImGui::TextUnformatted(short名称.c_str());

        if (ImGui::IsItemHovered() && !long名称.empty())
        {
            ImGui::SetTooltip("%s", long名称.c_str());
        }

        // BSG ID
        ImGui::TableSetColumnIndex(3);
        const std::string bsgId = TrimEFT(loot->bsgId);
        ImGui::TextUnformatted(bsgId.c_str());

        // Info
        ImGui::TableSetColumnIndex(4);
        ImGui::TextUnformatted("(i)");
        if (ImGui::IsItemHovered())
        {
            Draw物品ListInfoTooltip(*loot);
        }

        ImGui::PopID();
    }

    ImGui::EndTable();
}

static void DrawRaid物品Window(std::vector<物品Entity>& lootCache)
{
    static char searchBuffer[128]{};
    static std::string selected类别;
    static std::unordered_map<std::string, std::vector<std::string>>
        categoriesByItemId;
    static std::uint64_t indexed市场价Revision =
        std::numeric_limits<std::uint64_t>::max();

    const std::uint64_t current市场价Revision =
        marketListRevision.load(std::memory_order_acquire);

    if (indexed市场价Revision != current市场价Revision)
    {
        categoriesByItemId.clear();
        categoriesByItemId.reserve(marketList.size());

        for (const gameItemList& item : marketList)
        {
            if (!item.bsgid.empty())
                categoriesByItemId.emplace(item.bsgid, item.bsg类别);
        }

        indexed市场价Revision = current市场价Revision;
    }

    std::vector<std::string> categoryOptions;

    for (const 物品Entity& loot : lootCache)
    {
        if (!loot.isItem() || loot.isQuestItem() || loot.isContainer() || loot.isCorpse())
            continue;

        const auto categoriesIt = categoriesByItemId.find(loot.bsgId);
        if (categoriesIt == categoriesByItemId.end())
            continue;

        for (const std::string& category : categoriesIt->second)
        {
            if (!category.empty())
                categoryOptions.push_back(category);
        }
    }

    std::sort(categoryOptions.begin(), categoryOptions.end());
    categoryOptions.erase(
        std::unique(categoryOptions.begin(), categoryOptions.end()),
        categoryOptions.end());

    if (!selected类别.empty() &&
        !std::binary_search(
            categoryOptions.begin(),
            categoryOptions.end(),
            selected类别))
    {
        selected类别.clear();
    }

    ImGui::SetNextItemWidth(190.0f);
    ImGui::InputTextWithHint(
        "##raid物品搜索",
        "搜索 name or BSG ID...",
        searchBuffer,
        IM_ARRAYSIZE(searchBuffer));

    ImGui::SameLine();
    ImGui::TextUnformatted("类别");
    ImGui::SameLine();

    ImGui::SetNextItemWidth(140.0f);
    const char* categoryPreview = selected类别.empty()
        ? "所有类别"
        : selected类别.c_str();

    if (ImGui::BeginCombo("##raid物品类别", categoryPreview))
    {
        if (ImGui::Selectable("所有类别", selected类别.empty()))
            selected类别.clear();

        for (const std::string& category : categoryOptions)
        {
            const bool selected = selected类别 == category;
            if (ImGui::Selectable(category.c_str(), selected))
                selected类别 = category;
        }

        ImGui::EndCombo();
    }

    const std::string lower搜索 = toLower(TrimEFT(searchBuffer));

    struct 物品Group
    {
        std::string bsgId;
        std::string short名称;
        std::string long名称;
        std::vector<物品Entity*> items;
        物品Entity* representative = nullptr;
        uint64_t forcedInstance = 0;
        bool wanted = false;
        bool filter收藏 = false;
        bool force收藏 = false;
        bool canFocus = false;
    };

    std::vector<物品Group> groups;
    groups.reserve(lootCache.size());
    std::unordered_map<std::string, size_t> groupIndexByKey;
    groupIndexByKey.reserve(lootCache.size());

    for (物品Entity& loot : lootCache)
    {
        if (!loot.isItem() || loot.isQuestItem() || loot.isContainer() || loot.isCorpse())
            continue;

        const std::string short名称 = TrimEFT(loot.short名称);
        const std::string long名称 = TrimEFT(loot.long名称);
        const std::string bsgId = TrimEFT(loot.bsgId);
        const auto categoriesIt = categoriesByItemId.find(bsgId);
        const std::vector<std::string>* categories =
            categoriesIt == categoriesByItemId.end()
            ? nullptr
            : &categoriesIt->second;

        if (!lower搜索.empty() &&
            toLower(short名称).find(lower搜索) == std::string::npos &&
            toLower(long名称).find(lower搜索) == std::string::npos &&
            toLower(bsgId).find(lower搜索) == std::string::npos)
        {
            continue;
        }

        if (!selected类别.empty() &&
            (!categories ||
                std::find(
                    categories->begin(),
                    categories->end(),
                    selected类别) == categories->end()))
        {
            continue;
        }

        const std::string groupKey = bsgId.empty()
            ? "instance:" + std::to_string(loot.instance)
            : bsgId;

        size_t groupIndex = 0;
        const auto existingGroup = groupIndexByKey.find(groupKey);

        if (existingGroup == groupIndexByKey.end())
        {
            groupIndex = groups.size();
            groupIndexByKey.emplace(groupKey, groupIndex);
            groups.push_back(物品Group{
                bsgId,
                short名称,
                long名称,
                {},
                &loot
            });
        }
        else
        {
            groupIndex = existingGroup->second;
        }

        物品Group& group = groups[groupIndex];
        group.items.push_back(&loot);
        group.wanted = group.wanted || loot.wanted;
        group.filter收藏 = group.filter收藏 || loot.filter收藏;
        group.canFocus = group.canFocus ||
            (!loot.pendingResolve && !loot.failed && loot.hasValidPosition);

        if (loot.force收藏)
        {
            group.force收藏 = true;
            group.forcedInstance = loot.instance;
        }
    }

    std::sort(
        groups.begin(),
        groups.end(),
        [](const 物品Group& left, const 物品Group& right)
        {
            const std::string& left名称 = left.short名称.empty()
                ? left.long名称
                : left.short名称;
            const std::string& right名称 = right.short名称.empty()
                ? right.long名称
                : right.short名称;
            return toLower(left名称) < toLower(right名称);
        });

    const float tableHeight =
        ImGui::GetFrameHeightWithSpacing() +
        (ImGui::GetTextLineHeightWithSpacing() * 10.0f) +
        6.0f;

    if (!ImGui::BeginTable(
        "##raid物品Table",
        3,
        ImGuiTableFlags_RowBg |
        ImGuiTableFlags_BordersInnerV |
        ImGuiTableFlags_ScrollY |
        ImGuiTableFlags_NoSavedSettings,
        ImVec2(0.0f, tableHeight)))
    {
        return;
    }

    ImGui::TableSetupColumn("物品", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("收藏", ImGuiTableColumnFlags_WidthFixed, 56.0f);
    ImGui::TableSetupColumn("##map", ImGuiTableColumnFlags_WidthFixed, 42.0f);
    ImGui::TableHeadersRow();

    for (size_t index = 0; index < groups.size(); ++index)
    {
        物品Group& group = groups[index];

        ImGui::TableNextRow();
        ImGui::PushID(static_cast<int>(index));

        ImGui::TableSetColumnIndex(0);
        const std::string& display名称 = group.short名称.empty()
            ? group.long名称
            : group.short名称;
        ImGui::Text("%zux %s", group.items.size(), display名称.c_str());

        ImGui::TableSetColumnIndex(1);
        bool wanted = group.wanted;
        const bool canToggle收藏 = group.force收藏
            ? !group.filter收藏 && group.forcedInstance != 0
            : !group.wanted && !group.filter收藏 && group.canFocus;
        ImGui::BeginDisabled(!canToggle收藏);
        if (ImGui::Checkbox("##wanted", &wanted))
        {
            if (wanted)
            {
                物品.focus关闭st物品Item(
                    group.representative->instance,
                    group.bsgId,
                    coloursGlobals::value物品颜色);
            }
            else
            {
                物品.set物品收藏(
                    group.forcedInstance,
                    false,
                    coloursGlobals::value物品颜色);
            }
        }
        ImGui::EndDisabled();

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::SetTooltip(
                group.filter收藏
                    ? "Items selected by active rules cannot be force-changed"
                    : group.wanted
                        ? "收藏 by an active rule"
                        : "Force the closest instance in this group to display");
        }

        ImGui::TableSetColumnIndex(2);
        ImGui::BeginDisabled(!group.canFocus);
        if (ImGui::SmallButton(ICON_FA_LOCATION_CROSSHAIRS))
        {
            const auto focusLocation = 物品.focus关闭st物品Item(
                group.representative->instance,
                group.bsgId,
                coloursGlobals::value物品颜色);

            if (focusLocation)
            {
                mapGlobals::setFree();
                mapGlobals::setFocusPoint(*focusLocation);
                mapGlobals::start物品FocusRipple(*focusLocation);
            }
        }
        ImGui::EndDisabled();

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::SetTooltip(
                group.canFocus
                    ? "Center the map on the closest matching loot item"
                    : "This item does not have a valid raid position yet");
        }

        ImGui::PopID();
    }

    ImGui::EndTable();
}

void renderRaid物品Widget()
{
    if (!appMenu::widget物品)
        return;

    menuLayout::PrepareWidgetWindow(globals::lootWidgetWindow, ImVec2(420.0f, 315.0f), globals::appWindowAlpha);
    ImGui::SetNextWindowSize(ImVec2(420.0f, 315.0f), ImGuiCond_Always);

    if (ImGui::Begin(
        "物品",
        &appMenu::widget物品,
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoResize |
        menuLayout::WidgetMovementFlags(globals::lootWidgetWindow)))
    {
        if (menuLayout::RenderWidgetTitleBarControls(globals::lootWidgetWindow))
            configManager.SaveConfig();

        std::vector<物品Entity> lootCache = 物品.getCache物品();
        DrawRaid物品Window(lootCache);
    }
    ImGui::End();
}

// Variable to hold the selected ID
//static 物品Filters current物品Filter;
static long selected物品FilterID = -1;
static 物品Filters* current物品Filter = nullptr;

void render物品FiltersMenu()
{



    std::string window名称Main = "物品 Filters";

    const ImGuiWindowFlags flagss = ImGuiWindowFlags_NoCollapse | menuLayout::WidgetMovementFlags(globals::lootFiltersWindow);

    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    menuLayout::PrepareRightToolbarWindow(globals::lootFiltersWindow, window名称Main.c_str(), ImVec2(930.0f, 720.0f), globals::appWindowAlpha);
    ImGui::SetNextWindowSize(ImVec2(930.0f, 720.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(760.0f, 560.0f),
        ImVec2(viewport->Size.x - 40.0f, viewport->Size.y - 40.0f)
    );
    static bool addFilterPopupOpen = false;
    static bool add物品PopupOpen = false;



    if (ImGui::Begin(window名称Main.c_str(), &appMenu::app物品Filters, flagss))
    {
        if (menuLayout::RenderWidgetTitleBarControls(globals::lootFiltersWindow))
            configManager.SaveConfig();

        constexpr float panelMargin = 10.0f;
        constexpr float topPanelY = 45.0f;
        constexpr float leftPanelWidth = 250.0f;
        constexpr float panelGap = 20.0f;
        constexpr float topPanelHeight = 355.0f;
        const ImVec2 windowSize = ImGui::GetWindowSize();
        const float rightPanelX = panelMargin + leftPanelWidth + panelGap;
        const float rightPanelWidth = windowSize.x - rightPanelX - panelMargin;
        const float bottomPanelY = topPanelY + topPanelHeight + panelGap;
        const float bottomPanelHeight = windowSize.y - bottomPanelY - panelMargin;
        constexpr float leftContentX = 26.0f;
        constexpr float leftToggleX = 145.0f;
        constexpr float left颜色X = 226.0f;
        constexpr float leftValueX = 116.0f;
        constexpr float leftActionY = 235.0f;
        const float leftBottomActionY =
            topPanelY + topPanelHeight - 30.0f;
        constexpr float leftButtonWidth = 105.0f;
        constexpr float leftButtonGap = 8.0f;
        const float leftSecondButtonX = leftContentX + leftButtonWidth + leftButtonGap;

        //left top
        {
            //set position
            ImGui::SetCursorPos(ImVec2(panelMargin, topPanelY));

            // draw window frame
            customChildWindowWithTitle(" Display & price ", ImVec2(leftPanelWidth, topPanelHeight));

            //draw inside window
            ImGui::SetCursorPos(ImVec2(leftContentX, 60.0f));

            const auto lootToggleWith颜色 = [&](const char* label, const char* id, bool* value, const char* colourId, float* colour)
            {
                ImGui::SetCursorPosX(leftContentX);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(label);
                ImGui::SameLine(0.0f, 0.0f);
                ImGui::SetCursorPosX(leftToggleX);
                const bool toggleChanged = ImGui::Checkbox(id, value);
                ImGui::SameLine(0.0f, 0.0f);
                ImGui::SetCursorPosX(left颜色X);
                const bool colourChanged = ImGui::ColorEdit4(
                    colourId,
                    colour,
                    ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf
                );
                return toggleChanged || colourChanged;
            };

            if (lootToggleWith颜色("Show Quest 物品", "##showQuest物品", &lootGlobals::enableQuest物品, "##questcolour", (float*)&coloursGlobals::quest颜色))
                configManager.SaveConfig();
            if (lootToggleWith颜色("Show 愿望清单 物品", "##show愿望清单物品", &lootGlobals::enable愿望清单物品, "##wishlistcolour", (float*)&coloursGlobals::wishList颜色))
                configManager.SaveConfig();
            if (lootToggleWith颜色("Show Value 物品", "##showValue物品", &lootGlobals::enableValue物品, "##valuelistcolour", (float*)&coloursGlobals::value物品颜色))
                configManager.SaveConfig();

            ImGui::SetCursorPosX(leftContentX);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Show 物品 Value");
            ImGui::SameLine(0.0f, 0.0f);
            ImGui::SetCursorPosX(leftToggleX);
            if (ImGui::Checkbox("##show物品Value", &lootGlobals::show物品Value))
                configManager.SaveConfig();

            ImGui::SameLine(0.0f, 0.0f);
            ImGui::SetCursorPosX(leftToggleX + 31.0f);
            ImGui::PushItemWidth(74.0f);
            if (ImGui::Combo("##物品ValuePriceSource", &lootGlobals::lootValuePriceSource, "市场价\0商人价\0")) configManager.SaveConfig();
            ImGui::PopItemWidth();

            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Price source for loot labels and value filters. 市场价 falls back to 商人价 when unavailable.");

            const auto lootValueSlider = [&](const char* label, const char* id, int* value)
            {
                ImGui::SetCursorPosX(leftContentX);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(label);
                ImGui::SameLine();
                ImGui::SetCursorPosX(leftValueX);
                ImGui::SetNextItemWidth(110.0f);
                return ImGui::SliderInt(id, value, 0, 1000000, "%d");
            };

            if (lootValueSlider("物品 value", "##lootValueThreshold", &lootGlobals::value物品From))
                configManager.SaveConfig();
            if (lootValueSlider("Equipment", "##equipmentValueThreshold", &lootGlobals::value物品FromEquip))
                configManager.SaveConfig();
            

            ImGui::SetCursorPos(ImVec2(leftContentX, leftActionY));
            static bool containerPopupOpen = false;

            if (ImGui::Button("容器", ImVec2(leftButtonWidth, 0)))
            {
                containerPopupOpen = true;
                ImGui::OpenPopup("容器设置");
            }

            static bool categoryPopupOpen = false;
            const std::string categoryButtonLabel =
                "Categories (" +
                std::to_string(lootGlobals::selected物品Categories.size()) +
                ")";

            ImGui::SetCursorPos(ImVec2(leftSecondButtonX, leftActionY));
            if (ImGui::Button(categoryButtonLabel.c_str(), ImVec2(leftButtonWidth, 0)))
            {
                categoryPopupOpen = true;
                ImGui::OpenPopup("物品 类别 Settings");
            }

            if (ImGui::BeginPopupModal("容器设置", &containerPopupOpen, ImGuiWindowFlags_NoResize))
            {
                ImGui::SetWindowSize(ImVec2(520, 600));

                struct ContainerOption
                {
                    const char* label;
                    bool* value;
                };

                ContainerOption options[] =
                {
                    { "Drawer",        &lootGlobals::drawDrawer },
                    { "Duffle",        &lootGlobals::drawDuffle },
                    { "Safe",          &lootGlobals::drawSafe },
                    { "Weapon Box",    &lootGlobals::drawWeaponBox },
                    { "Tech Crate",    &lootGlobals::drawTechCrate },
                    { "Ration Crate",  &lootGlobals::drawRationCrate },
                    { "Medical Crate", &lootGlobals::drawMedicalCrate },
                    { "Jacket",        &lootGlobals::drawJacket },
                    { "Med Package",   &lootGlobals::drawMedPackage },
                    { "Med Box",       &lootGlobals::drawMedBox },
                    { "Toolbox",       &lootGlobals::drawToolbox },
                    { "Grenade Box",   &lootGlobals::drawGrenadeBox },
                    { "Buried Stash",  &lootGlobals::drawBuriedStash },
                    { "Ground Cache",  &lootGlobals::drawGroundCache },
                    { "Wooden Crate",  &lootGlobals::drawWoodenCrate },
                    { "Suitcase",      &lootGlobals::drawSuitcase },
                    { "Ammo Box",      &lootGlobals::drawAmmoBox },
                    { "Dead Body",     &lootGlobals::drawDeadBody },
                    { "PC Block",      &lootGlobals::drawPCBlock },
                    { "Register",      &lootGlobals::drawRegister },
                    { "Airdrop",       &lootGlobals::drawAirDrops },
                    // { "Xmas 物品",   &物品.drawXmas },
                };

                const int optionCount = sizeof(options) / sizeof(options[0]);
                const int splitIndex = (optionCount + 1) / 2;

                ImGui::Text("容器设置");
                ImGui::Separator();

                ImGui::TextUnformatted("颜色");
                ImGui::SameLine();
                if (ImGui::ColorEdit4(
                    "##containercolour",
                    (float*)&coloursGlobals::container颜色,
                    ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf))
                {
                    configManager.SaveConfig();
                }

                ImGui::SameLine();
                if (ImGui::Checkbox("隐藏已搜索容器", &lootGlobals::hide搜索ed))
                    configManager.SaveConfig();

                ImGui::SameLine();
                if (ImGui::Button("全部禁用", ImVec2(120, 0)))
                {
                    for (int i = 0; i < optionCount; i++)
                        *options[i].value = false;

                    configManager.SaveConfig();
                }

                ImGui::Separator();

                if (ImGui::BeginChild("##container_settings_child", ImVec2(0, -45), true))
                {
                    if (ImGui::BeginTable("##container_settings_table", 2, ImGuiTableFlags_BordersInnerV))
                    {
                        ImGui::TableSetupColumn("##left", ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("##right", ImGuiTableColumnFlags_WidthStretch);

                        ImGui::TableNextRow();

                        ImGui::TableSetColumnIndex(0);
                        for (int i = 0; i < splitIndex; i++)
                        {
                            if (ImGui::Checkbox(options[i].label, options[i].value))
                                configManager.SaveConfig();
                        }

                        ImGui::TableSetColumnIndex(1);
                        for (int i = splitIndex; i < optionCount; i++)
                        {
                            if (ImGui::Checkbox(options[i].label, options[i].value))
                                configManager.SaveConfig();
                        }

                        ImGui::EndTable();
                    }

                    ImGui::EndChild();
                }

               

                ImGui::EndPopup();
            }

            if (ImGui::BeginPopupModal("物品 类别 Settings", &categoryPopupOpen, ImGuiWindowFlags_NoResize))
            {
                ImGui::SetWindowSize(ImVec2(520, 350), ImGuiCond_Always);

                ImGui::TextUnformatted("类别 颜色");
                ImGui::SameLine();
                if (ImGui::ColorEdit4(
                    "##categorylootcolour",
                    (float*)&lootGlobals::category物品颜色,
                    ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf))
                {
                    configManager.SaveConfig();
                }

                ImGui::SameLine();
                if (ImGui::Button("全部清除", ImVec2(100, 0)))
                {
                    lootGlobals::selected物品Categories.clear();
                    configManager.SaveConfig();
                }

                ImGui::SameLine();
                ImGui::Text("%zu selected", lootGlobals::selected物品Categories.size());

                struct 物品类别Group
                {
                    const char* name;
                    std::vector<const char*> categories;
                };

                static const std::vector<物品类别Group> categoryGroups =
                {
                    { "Meds", {
                        "med supplies", "Medical supplies", "medical item", "meds", "medikit", "drug"
                    } },
                    { "Food", { "food" } },
                    { "Drink", { "drink" } },
                    { "Stims", { "stimulant" } },
                    { "Backpack", { "backpack" } },
                    { "Weapons", {
                        "assault carbine", "assault rifle", "ubgl", "weapon", "throwable weapon",
                        "shotgun", "sniper rifle", "smg", "rocket launcher", "marksman rifle",
                        "machinegun", "grenade launcher", "knife", "handgun", "revolver",
                        "volumetric throw weapon"
                    } },
                    { "Ammo", { "ammo", "ammo container", "rocket" } },
                    { "Attachments", {
                        "special scope", "sights", "assault scopes", "auxiliary mod", "barrel", "bipod",
                        "charging handle", "comb. muzzle device", "comb. tact device", "compact reflex sight",
                        "cylinder magazine", "essential mod", "flashhider", "foregrip", "functional mod",
                        "handguard", "mount", "magazine", "ironsight", "portable range finder",
                        "reflex sight", "scope", "receiver", "pistol grip", "silencer", "weapon mod",
                        "stock", "spring driven cylinder", "gas block", "muzzle device", "flashlight",
                        "thermal vision"
                    } },
                    { "Wearables", {
                        "gear mod", "headphones", "headwear", "night vision", "arm band", "armored equipment",
                        "armor", "chest rig", "face cover", "armor plate", "equipment", "vis. observ. device"
                    } },
                    { "Barter", {
                        "barter item", "household goods", "multitools", "building material", "tool", "battery",
                        "electronics", "jewelry", "lubricant", "other"
                    } },
                    { "Fuel", { "fuel" } },
                    { "Money", { "money" } },
                    { "Keys", { "keycard", "key", "mechanical key" } },
                    { "Quest Misc", {
                        "tapes", "notes", "info", "completable", "dialog item", "flyer", "map",
                        "mark of the unheard", "radio transmitter", "recorder"
                    } },
                    { "Repair Kits", { "repair kits" } },
                    { "Battle Pass", {
                        "Battle Pass", "battle pass doc", "Battle Pass Document"
                    } },
                    { "Others", {} }
                };

                auto normalize类别名称 = [](const std::string& value)
                {
                    std::string normalized;
                    normalized.reserve(value.size());

                    for (const unsigned char character : value)
                    {
                        if (std::isalnum(character))
                            normalized.push_back(static_cast<char>(std::tolower(character)));
                    }

                    if (normalized.size() > 1 && normalized.back() == 's')
                        normalized.pop_back();

                    return normalized;
                };

                auto find类别 = [&normalize类别名称](const char* name) -> const gameCatList*
                {
                    const std::string normalized名称 = normalize类别名称(name);
                    const auto it = std::find_if(
                        catList.begin(),
                        catList.end(),
                        [&normalize类别名称, &normalized名称](const gameCatList& category)
                        {
                            return normalize类别名称(category.category名称) == normalized名称;
                        });

                    return it == catList.end() ? nullptr : &(*it);
                };

                auto is类别Selected = [](const std::string& name)
                {
                    return std::find(
                        lootGlobals::selected物品Categories.begin(),
                        lootGlobals::selected物品Categories.end(),
                        name) != lootGlobals::selected物品Categories.end();
                };

                auto set类别Selected = [](const std::string& name, bool selected)
                {
                    const auto it = std::find(
                        lootGlobals::selected物品Categories.begin(),
                        lootGlobals::selected物品Categories.end(),
                        name);

                    if (selected)
                    {
                        if (it == lootGlobals::selected物品Categories.end())
                            lootGlobals::selected物品Categories.push_back(name);
                    }
                    else if (it != lootGlobals::selected物品Categories.end())
                    {
                        lootGlobals::selected物品Categories.erase(it);
                    }
                };

                if (ImGui::BeginChild("##loot_category_settings_child", ImVec2(0, -42), true))
                {
                    std::unordered_set<std::string> grouped类别名称s;
                    bool selectionChanged = false;

                    const bool categoryGridOpen = ImGui::BeginTable(
                        "##loot_category_group_grid",
                        3,
                        ImGuiTableFlags_SizingStretchSame);

                    for (size_t groupIndex = 0; groupIndex < categoryGroups.size(); ++groupIndex)
                    {
                        const 物品类别Group& group = categoryGroups[groupIndex];
                        std::vector<const gameCatList*> groupCategories;

                        auto add类别 = [&groupCategories, &grouped类别名称s](const gameCatList* category)
                        {
                            if (!category || category->category名称.empty() || category->category名称 == "None")
                                return;

                            if (grouped类别名称s.insert(category->category名称).second)
                                groupCategories.push_back(category);
                        };

                        if (group.categories.empty())
                        {
                            for (const auto& category : catList)
                            {
                                if (category.category名称.empty() ||
                                    category.category名称 == "None" ||
                                    grouped类别名称s.contains(category.category名称))
                                {
                                    continue;
                                }

                                groupCategories.push_back(&category);
                            }
                        }
                        else
                        {
                            for (const char* category名称 : group.categories)
                                add类别(find类别(category名称));
                        }

                        if (groupCategories.empty())
                            continue;

                        if (categoryGridOpen)
                            ImGui::TableNextColumn();

                        bool allSelected = std::all_of(
                            groupCategories.begin(),
                            groupCategories.end(),
                            [is类别Selected](const gameCatList* category)
                            {
                                return is类别Selected(category->category名称);
                            });

                        ImGui::PushID(static_cast<int>(groupIndex));
                        if (ImGui::Checkbox(group.name, &allSelected))
                        {
                            for (const gameCatList* category : groupCategories)
                                set类别Selected(category->category名称, allSelected);

                            selectionChanged = true;
                        }
                        ImGui::PopID();
                    }

                    if (categoryGridOpen)
                        ImGui::EndTable();

                    if (selectionChanged)
                        configManager.SaveConfig();

                    if (catList.size() <= 1)
                        ImGui::TextDisabled("暂时没有可用的 Tarkov.dev 类别数据。");

                    ImGui::EndChild();
                }

                if (ImGui::Button("关闭", ImVec2(100, 0)))
                {
                    categoryPopupOpen = false;
                    ImGui::关闭CurrentPopup();
                }

                ImGui::EndPopup();
            }


            ImGui::SetCursorPos(ImVec2(leftContentX, leftActionY + 29.0f));
            //wishlist items
            static bool wishListPopupOpen = false;
            if (ImGui::Button("愿望清单物品", ImVec2(leftButtonWidth, 0)))
            {
                wishListPopupOpen = true;
                ImGui::OpenPopup("愿望清单");
            }

            if (ImGui::BeginPopupModal("愿望清单", &wishListPopupOpen, ImGuiWindowFlags_NoResize))
            {
                ImGui::SetWindowSize(ImVec2(700, 400));

                ImGui::Text("愿望清单物品");
                ImGui::Separator();

                if (wishListData.empty())
                {
                    ImGui::TextDisabled("愿望清单数据为空……是否已进入战局？");
                }
                else
                {
                    if (ImGui::BeginChild("##wishlist_child", ImVec2(0, -40), true))
                    {
                        if (ImGui::BeginTable("##wishlist_table", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY))
                        {
                            ImGui::TableSetupColumn("BSG ID", ImGuiTableColumnFlags_WidthStretch, 0.55f);
                            ImGui::TableSetupColumn("Short 名称", ImGuiTableColumnFlags_WidthStretch, 0.45f);
                            ImGui::TableHeadersRow();

                            for (const auto& wishList : wishListData)
                            {
                                ImGui::TableNextRow();

                                ImGui::TableSetColumnIndex(0);
                                ImGui::TextUnformatted(wishList.bsgId.c_str());

                                ImGui::TableSetColumnIndex(1);
                                ImGui::TextUnformatted(wishList.short名称.c_str());
                            }

                            ImGui::EndTable();
                        }
                        ImGui::EndChild();
                    }
                }


                ImGui::EndPopup();
            }

            //questloot items etc
            ImGui::SetCursorPos(ImVec2(leftSecondButtonX, leftActionY + 29.0f));
            
            static bool quest物品PopupOpen = false;

            if (ImGui::Button("Quest 物品", ImVec2(leftButtonWidth, 0)))
            {
                quest物品PopupOpen = true;
                ImGui::OpenPopup("Quest 物品 Manager");
            }

            if (ImGui::BeginPopupModal("Quest 物品 Manager", &quest物品PopupOpen, ImGuiWindowFlags_NoResize))
            {
                ImGui::SetWindowSize(ImVec2(900, 500));

                std::vector<物品Entity> cache物品 = 物品.getCache物品();
                const QuestPublishedSnapshot questSnapshot =
                    GetQuestPublishedSnapshot();
                const std::vector<std::string>& questMasterItems =
                    questSnapshot->masterItems;

                // ---------------------------------------------------------
                // 搜索 state for Tab 1
                // ---------------------------------------------------------
                static char quest物品搜索[128] = "";
                std::string searchText = TrimEFT(std::string(quest物品搜索));

                auto containsInsensitive = [](const std::string& text, const std::string& search) -> bool
                    {
                        if (search.empty())
                            return true;

                        std::string a = text;
                        std::string b = search;

                        std::transform(a.begin(), a.end(), a.begin(),
                            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

                        std::transform(b.begin(), b.end(), b.begin(),
                            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

                        return a.find(b) != std::string::npos;
                    };

                // ---------------------------------------------------------
                // Lookup for current raid loot (Tab 1)
                // ---------------------------------------------------------
                std::unordered_map<std::string, 物品Entity*> lootById;
                lootById.reserve(cache物品.size());

                for (auto& loot : cache物品)
                {
                    std::string id = TrimEFT(loot.bsgId);
                    if (id.empty())
                        continue;

                    lootById[id] = &loot;
                }

                // ---------------------------------------------------------
                // Lookup for full market item database (Tab 2)
                // ---------------------------------------------------------
                std::unordered_map<std::string, const gameItemList*> marketById;
                marketById.reserve(marketList.size());

                for (const auto& item : marketList)
                {
                    std::string id = TrimEFT(item.bsgid);
                    if (id.empty())
                        continue;

                    marketById[id] = &item;
                }

                ImGui::Text("Quest 物品 Manager");
                ImGui::Separator();

                if (ImGui::BeginTabBar("##Quest物品Tabs"))
                {
                    // =========================================================
                    // TAB 1 - CURRENT RAID QUEST LOOT
                    // =========================================================
                    if (ImGui::BeginTabItem("Current Raid Quest 物品"))
                    {
                        if (ImGui::BeginChild("##CurrentRaid物品Child", ImVec2(0, -40), true))
                        {
                            ImGui::SetNextItemWidth(300.0f);
                            ImGui::InputTextWithHint("##Quest物品搜索", "搜索 name or BSG ID...", quest物品搜索, IM_ARRAYSIZE(quest物品搜索));
                            ImGui::Separator();

                            int visibleRows = 0;

                            for (const auto& loot : cache物品)
                            {
                                if (!loot.isQuestItem())
                                    continue;

                                std::string short名称 = TrimEFT(loot.short名称);
                                std::string bsgId = TrimEFT(loot.bsgId);

                                if (!containsInsensitive(short名称, searchText) &&
                                    !containsInsensitive(bsgId, searchText))
                                {
                                    continue;
                                }

                                visibleRows++;
                            }

                            if (visibleRows == 0)
                            {
                                ImGui::TextDisabled("当前战局中没有找到匹配的任务物品。");
                            }
                            else if (ImGui::BeginTable("##CurrentRaid物品Table", 3,
                                ImGuiTableFlags_RowBg |
                                ImGuiTableFlags_Borders |
                                ImGuiTableFlags_ScrollY |
                                ImGuiTableFlags_Resizable))
                            {
                                ImGui::TableSetupColumn("收藏", ImGuiTableColumnFlags_WidthFixed, 40.0f);
                                ImGui::TableSetupColumn("名称", ImGuiTableColumnFlags_WidthStretch, 0.35f);
                                ImGui::TableSetupColumn("BSG ID", ImGuiTableColumnFlags_WidthStretch, 0.65f);
                                ImGui::TableHeadersRow();

                                int row = 0;
                                for (auto& loot : cache物品)
                                {
                                    if (!loot.isQuestItem())
                                        continue;

                                    std::string short名称 = TrimEFT(loot.short名称);
                                    std::string bsgId = TrimEFT(loot.bsgId);

                                    if (!containsInsensitive(short名称, searchText) &&
                                        !containsInsensitive(bsgId, searchText))
                                    {
                                        continue;
                                    }

                                    ImGui::PushID(row++);

                                    ImGui::TableNextRow();

                                    ImGui::TableSetColumnIndex(0);
                                    bool force收藏 = loot.force收藏;
                                    const bool forceLocked = loot.filter收藏 || loot.pendingResolve || loot.failed;
                                    ImGui::BeginDisabled(forceLocked);
                                    if (ImGui::Checkbox("##wanted", &force收藏))
                                    {
                                        物品.set物品收藏(loot.instance, force收藏, coloursGlobals::quest颜色);

                                        loot.force收藏 = force收藏;
                                        loot.wanted = force收藏;
                                    }
                                    ImGui::EndDisabled();

                                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                                    {
                                        ImGui::SetTooltip(
                                            forceLocked
                                                ? "Items selected by active rules cannot be force-changed"
                                                : "Force this individual item to display");
                                    }

                                    ImGui::TableSetColumnIndex(1);
                                    ImGui::TextUnformatted(loot.short名称.c_str());

                                    ImGui::TableSetColumnIndex(2);
                                    ImGui::TextUnformatted(bsgId.c_str());

                                    ImGui::PopID();
                                }

                                ImGui::EndTable();
                            }
                        }

                        ImGui::EndChild();
                        ImGui::EndTabItem();
                    }

                    // =========================================================
                    // TAB 2 - QUEST ITEMS FROM MASTER ITEM DATABASE
                    // =========================================================
                    if (ImGui::BeginTabItem("任务物品"))
                    {
                        if (ImGui::BeginChild("##MasterItemsChild", ImVec2(0, -40), true))
                        {
                            std::unordered_set<std::string> seenMasterIds;
                            seenMasterIds.reserve(questMasterItems.size());

                            int visibleRows = 0;
                            for (const auto& rawMasterId : questMasterItems)
                            {
                                std::string masterId = TrimEFT(rawMasterId);
                                if (masterId.empty())
                                    continue;

                                if (!seenMasterIds.insert(masterId).second)
                                    continue;

                                visibleRows++;
                            }

                            if (visibleRows == 0)
                            {
                                ImGui::TextDisabled("Task 任务物品 list is empty.");
                            }
                            else if (ImGui::BeginTable("##MasterItemsTable", 2,
                                ImGuiTableFlags_RowBg |
                                ImGuiTableFlags_Borders |
                                ImGuiTableFlags_ScrollY |
                                ImGuiTableFlags_Resizable))
                            {
                                ImGui::TableSetupColumn("Short 名称", ImGuiTableColumnFlags_WidthStretch, 0.35f);
                                ImGui::TableSetupColumn("BSG ID", ImGuiTableColumnFlags_WidthStretch, 0.65f);
                                ImGui::TableHeadersRow();

                                seenMasterIds.clear();

                                for (const auto& rawMasterId : questMasterItems)
                                {
                                    std::string masterId = TrimEFT(rawMasterId);
                                    if (masterId.empty())
                                        continue;

                                    if (!seenMasterIds.insert(masterId).second)
                                        continue;

                                    std::string short名称 = "未知";

                                    auto it = marketById.find(masterId);
                                    if (it != marketById.end() && it->second)
                                    {
                                        short名称 = TrimEFT(it->second->short名称); // adjust if your field name differs
                                        if (short名称.empty())
                                            short名称 = "未知";
                                    }

                                    ImGui::PushID(masterId.c_str());

                                    ImGui::TableNextRow();

                                    ImGui::TableSetColumnIndex(0);
                                    ImGui::TextUnformatted(short名称.c_str());

                                    ImGui::TableSetColumnIndex(1);
                                    ImGui::TextUnformatted(masterId.c_str());

                                    ImGui::PopID();
                                }

                                ImGui::EndTable();
                            }
                        }

                        ImGui::EndChild();
                        ImGui::EndTabItem();
                    }

                    ImGui::EndTabBar();
                }

                ImGui::EndPopup();
            }
            ImGui::SetCursorPos(ImVec2(leftContentX, leftBottomActionY));
            static bool full物品ListPopupOpen = false;
            if (ImGui::Button("Debug 物品", ImVec2(leftButtonWidth, 0)))
            {
                full物品ListPopupOpen = true;
                ImGui::OpenPopup("Debug 物品");
            }

            std::vector<物品Entity> lootCache = 物品.getCache物品();

            if (ImGui::BeginPopupModal("Debug 物品", &full物品ListPopupOpen, ImGuiWindowFlags_NoResize))
            {
                ImGui::SetWindowSize(ImVec2(950, 500), ImGuiCond_Always);

                static std::vector<物品Entity*> normal物品Rows;
                static std::vector<物品Entity*> quest物品Rows;
                static std::vector<物品Entity*> wantedRows;

                Build物品ListDebugRows(lootCache, normal物品Rows, quest物品Rows, wantedRows);

                if (ImGui::BeginTabBar("##debug物品Tabs"))
                {
                    if (ImGui::BeginTabItem("任务物品"))
                    {
                        ImGui::Separator();
                        Draw物品ListDebugTable(quest物品Rows, "##debug物品QuestTable");
                        ImGui::EndTabItem();
                    }

                    if (ImGui::BeginTabItem("收藏"))
                    {
                        ImGui::Separator();
                        Draw物品ListDebugTable(wantedRows, "##debug物品收藏Table");
                        ImGui::EndTabItem();
                    }

                    ImGui::EndTabBar();
                }

                ImGui::Spacing();
                ImGui::Separator();

                if (ImGui::Button("关闭", ImVec2(120, 0)))
                {
                    full物品ListPopupOpen = false;
                    ImGui::关闭CurrentPopup();
                }

                ImGui::EndPopup();
            }

        }

        //right top
        {
            ImGui::SetCursorPos(ImVec2(rightPanelX, topPanelY));

            // Draw window frame
            customChildWindowWithTitle(" Saved filters ", ImVec2(rightPanelWidth, topPanelHeight));

            // Draw inside window
            ImGui::SetCursorPos(ImVec2(rightPanelX + rightPanelWidth - 100.0f, topPanelY + 10.0f));

            // Button to open the add filter popup
            if (ImGui::Button("+ 添加筛选器", ImVec2(90, 29))) {
                addFilterPopupOpen = true;
            }

            // Position for filter list
            ImVec2 tableSize = ImVec2(rightPanelWidth - 20.0f, topPanelHeight - 55.0f);

            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3, 2));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2, 2));

            ImGui::SetCursorPos(ImVec2(rightPanelX + 10.0f, topPanelY + 45.0f));

            if (ImGui::BeginTable("##物品FiltersTable", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, tableSize)) {
                // Set up the table headers
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 1.f);
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 30.f);
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 30.f);
                ImGui::TableSetupColumn("筛选器名称", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 30.f);


                // Iterate through the lootFilters vector and display each entry
                for (size_t i = 0; i < lootFilters.size(); ++i) {
                    ImGui::TableNextRow();

                    // Make the row selectable and check if it is clicked
                    ImGui::TableSetColumnIndex(0);
                    ImGui::PushID(i); // Ensure unique ID for each row
                    bool isSelected = (selected物品FilterID == lootFilters[i].id);
                    if (ImGui::Selectable(("##row" + std::to_string(i)).c_str(), isSelected, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) {
                        selected物品FilterID = lootFilters[i].id;
                    }
                    ImGui::PopID();

                    // Active column
                    ImGui::TableSetColumnIndex(1);
                    if (ImGui::Checkbox(("##Active" + std::to_string(lootFilters[i].id)).c_str(), &lootFilters[i].active))
                    {
                        configManager.Save物品FilterConfig();
                    }


                    // Filter colour column
                    ImGui::TableSetColumnIndex(2);
                    if (ImGui::ColorEdit4(("##Color" + std::to_string(lootFilters[i].id)).c_str(), (float*)&lootFilters[i].filter颜色,
                        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf))
                    {
                        configManager.Save物品FilterConfig();
                    }


                    // 筛选器名称 column
                    ImGui::TableSetColumnIndex(3);
                    ImGui::Text("%s", lootFilters[i].filter名称.c_str());

                    // Delete button column
                    ImGui::TableSetColumnIndex(4);
                    if (ImGui::Button(("X##" + std::to_string(lootFilters[i].id)).c_str())) {
                        // Delete the current row
                        lootFilters.erase(lootFilters.begin() + i);
                        // Adjust the index after deletion to avoid skipping an entry
                        --i;
                        configManager.Save物品FilterConfig();
                    }

                }

                ImGui::EndTable();
            }

            ImGui::PopStyleVar(2);



        }

        //bottom
        {
            //set position
            ImGui::SetCursorPos(ImVec2(panelMargin, bottomPanelY));

            // draw window frame
            customChildWindowWithTitle(" Items in selected filter ", ImVec2(windowSize.x - (panelMargin * 2.0f), bottomPanelHeight));

            if (selected物品FilterID != -1)
            {
                const auto selectedFilterIt = std::find_if(lootFilters.begin(), lootFilters.end(), [](const 物品Filters& filter)
                {
                    return filter.id == selected物品FilterID;
                });

                if (selectedFilterIt != lootFilters.end())
                {
                    ImGui::SetCursorPos(ImVec2(panelMargin + 10.0f, bottomPanelY + 10.0f));
                    ImGui::SetNextItemWidth(220.0f);
                    if (ImGui::SliderInt(("融合器距离##" + std::to_string(selectedFilterIt->id)).c_str(), &selectedFilterIt->fuserDistance, 5, 1000, "%d m"))
                        configManager.Save物品FilterConfig();
                }

                ImGui::SetCursorPos(ImVec2(windowSize.x - 100.0f, bottomPanelY + 10.0f));

                if (ImGui::Button("+ 添加 物品", ImVec2(90, 29))) {
                    add物品PopupOpen = true;
                }

                //position for table
                ImGui::SetCursorPos(ImVec2(panelMargin + 10.0f, bottomPanelY + 45.0f));

                ImVec2 tableSize = ImVec2(windowSize.x - 40.0f, bottomPanelHeight - 55.0f);

                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3, 2));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2, 2));

                if (ImGui::BeginTable("##物品InFilter", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Sortable, tableSize)) {
                    // Set up the table columns
                    ImGui::TableSetupColumn("Item 名称", ImGuiTableColumnFlags_WidthFixed, 470.f);
                    ImGui::TableSetupColumn("商人价", ImGuiTableColumnFlags_WidthFixed, 60.f);
                    ImGui::TableSetupColumn("市场价", ImGuiTableColumnFlags_WidthFixed, 60.f);
                    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 50.f);
                    ImGui::TableHeadersRow();

                    //get loot items from selected filter
                    for (auto& lootFilter : lootFilters)
                    {
                        if (lootFilter.id == selected物品FilterID)
                        {


                            // Iterate through the lootFilterItems
                            for (size_t i = 0; i < lootFilter.lootItems.size(); ++i) {
                                ImGui::TableNextRow();

                                // 名称 column
                                ImGui::TableSetColumnIndex(0);
                                ImGui::Text("%s", lootFilter.lootItems[i].name.c_str());

                                // 商人价 Price column
                                ImGui::TableSetColumnIndex(1);
                                ImGui::Text("%s", FormatPrice(lootFilter.lootItems[i].traderPrice).c_str());

                                // 市场价 Price column
                                ImGui::TableSetColumnIndex(2);
                                ImGui::Text("%s", FormatPrice(lootFilter.lootItems[i].marketPrice).c_str());

                                // Delete button column
                                ImGui::TableSetColumnIndex(3);
                                if (ImGui::Button(("X##" + lootFilter.lootItems[i].bsgid).c_str())) {
                                    // Delete the current row
                                    lootFilter.lootItems.erase(lootFilter.lootItems.begin() + i);
                                    // Adjust the index after deletion to avoid skipping an entry
                                    --i;
                                    configManager.Save物品FilterConfig();
                                }
                            }

                            break;
                        }
                    }






                    ImGui::EndTable();
                }

                ImGui::PopStyleVar(2);
            }
        }

    }
    ImGui::End();

    // Get the current物品Filter reference based on selected物品FilterID
    for (auto& filter : lootFilters) {
        if (filter.id == selected物品FilterID) {
            current物品Filter = &filter;
            break;
        }
    }

    Show添加FilterPopup(&addFilterPopupOpen);
    Show添加物品Popup(&add物品PopupOpen, *current物品Filter);
}
}
