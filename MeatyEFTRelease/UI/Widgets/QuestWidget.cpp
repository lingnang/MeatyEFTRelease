#include "QuestWidget.h"

#include "../includes.h"
#include "../config.h"
#include "../globals.h"
#include "../menuLayout.h"
#include "../../Tarkov/GameWorld/QuestManager.h"
#include "../../Web/TarkovDev/TarkovDevClient.h"

#include <algorithm>
#include <cctype>
#include <unordered_map>
#include <unordered_set>

namespace uiWidgets
{
static std::string toLower(const std::string& value)
{
    std::string result = value;
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char character)
        {
            return static_cast<char>(std::tolower(character));
        });
    return result;
}

static const char* QuestObjectiveTypeLabel(const std::string& type)
{
    if (type == "findQuestItem") return "寻找任务物品";
    if (type == "giveQuestItem") return "交付任务物品";
    if (type == "plantItem") return "放置物品";
    if (type == "plantQuestItem") return "放置任务物品";
    if (type == "findItem") return "寻找物品";
    if (type == "giveItem") return "交付物品";
    if (type == "visit") return "前往指定地点";
    if (type == "mark") return "标记地点";
    if (type == "extract") return "撤离";
    if (type == "shoot") return "消灭目标";
    if (type == "buildWeapon") return "组装武器";
    if (type == "experience") return "获得经验";
    if (type == "skill") return "达到技能等级";
    if (type == "useItem") return "使用物品";
    if (type == "sellItem") return "出售物品";
    if (type == "traderLevel") return "达到商人等级";
    if (type == "traderStanding") return "提升商人声望";
    if (type == "taskStatus") return "完成任务";

    return type.empty() ? "未知目标" : type.c_str();
}

static bool QuestTextMatches(
    const std::string& value,
    const std::string& lowerSearch)
{
    return lowerSearch.empty() ||
        toLower(value).find(lowerSearch) != std::string::npos;
}

void renderQuestsWindow() {
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | menuLayout::WidgetMovementFlags(globals::questsWindow);
    static int questFilter = 0; // 0 = All, 1 = Active, 2 = Selected
    static char questSearch[192] = "";

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    menuLayout::PrepareRightToolbarWindow(globals::questsWindow, "任务管理器", ImVec2(900.0f, 680.0f), globals::appWindowAlpha);
    ImGui::SetNextWindowSize(ImVec2(900.0f, 680.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(680.0f, 480.0f), ImVec2(viewport->Size.x - 40.0f, viewport->Size.y - 40.0f));

    if (!ImGui::Begin("任务管理器", &appMenu::appQuests, flags)) {
        ImGui::End();
        return;
    }

    if (menuLayout::RenderWidgetTitleBarControls(globals::questsWindow))
        configManager.SaveConfig();

    const std::vector<QuestData> activeQuests = GetQuestDataActiveSnapshot();
    const std::vector<std::string> selectedQuestIds = GetSelectedQuestIdsSnapshot();
    const std::unordered_set<std::string> selectedById(selectedQuestIds.begin(), selectedQuestIds.end());

    std::unordered_map<std::string, const QuestData*> activeById;
    activeById.reserve(activeQuests.size());

    for (const auto& quest : activeQuests) {
        if (!quest.questId.empty())
            activeById.emplace(quest.questId, &quest);
    }

    std::unordered_map<std::string, const TarkovDevTasks*> staticById;
    staticById.reserve(tarkovDevTasksData.size());

    for (const auto& quest : tarkovDevTasksData) {
        if (!quest.qID.empty())
            staticById.emplace(quest.qID, &quest);
    }

    const auto findStaticObjective = [&](const std::string& questId, const std::string& objectiveId) -> const TarkovObjective* {
        const auto questIt = staticById.find(questId);
        if (questIt == staticById.end() || !questIt->second)
            return nullptr;

        for (const auto& objective : questIt->second->objectives) {
            if (objective.id == objectiveId)
                return &objective;
        }

        return nullptr;
        };

    const auto itemDisplayName = [](const std::string& itemId) {
        const std::string name = BSGidToName(itemId);
        return name == "NoData" || name == "ERR" ? std::string{} : name;
        };

    const auto countObjectiveItems = [](const TarkovObjective& objective) {
        std::size_t count = objective.itemIds.empty() ? (objective.itemId.empty() ? 0u : 1u) : objective.itemIds.size();

        if (!objective.questItemId.empty())
            ++count;

        return count;
        };

    const std::string lowerSearch = toLower(TrimEFT(std::string(questSearch)));

    const auto staticQuestMatches = [&](const TarkovDevTasks& quest) -> bool {
        if (lowerSearch.empty() || QuestTextMatches(quest.qName, lowerSearch) || QuestTextMatches(quest.qID, lowerSearch))
            return true;

        for (const auto& objective : quest.objectives) {
            if (QuestTextMatches(objective.description, lowerSearch) ||
                QuestTextMatches(objective.type, lowerSearch) ||
                QuestTextMatches(objective.id, lowerSearch) ||
                QuestTextMatches(objective.itemId, lowerSearch) ||
                QuestTextMatches(objective.questItemId, lowerSearch)) {
                return true;
            }

            for (const auto& itemId : objective.itemIds) {
                if (QuestTextMatches(itemId, lowerSearch))
                    return true;
            }

            for (const auto& map : objective.maps) {
                if (QuestTextMatches(map, lowerSearch))
                    return true;
            }

            for (const auto& zone : objective.zones) {
                if (QuestTextMatches(zone.mapNameId, lowerSearch))
                    return true;
            }
        }

        return false;
        };

    const auto activeQuestMatches = [&](const QuestData& quest) -> bool {
        if (lowerSearch.empty() || QuestTextMatches(quest.questName, lowerSearch) || QuestTextMatches(quest.questId, lowerSearch))
            return true;

        for (const auto& objective : quest.objectives) {
            if (QuestTextMatches(objective.description, lowerSearch) ||
                QuestTextMatches(objective.type, lowerSearch) ||
                QuestTextMatches(objective.objectiveId, lowerSearch) ||
                QuestTextMatches(objective.itemId, lowerSearch) ||
                QuestTextMatches(objective.questItemId, lowerSearch)) {
                return true;
            }

            const TarkovObjective* staticObjective = findStaticObjective(quest.questId, objective.objectiveId);

            if (staticObjective) {
                for (const auto& itemId : staticObjective->itemIds) {
                    if (QuestTextMatches(itemId, lowerSearch))
                        return true;
                }
            }

            for (const auto& map : objective.maps) {
                if (QuestTextMatches(map, lowerSearch))
                    return true;
            }

            for (const auto& zone : objective.zones) {
                if (QuestTextMatches(zone.mapNameId, lowerSearch))
                    return true;
            }
        }

        for (const auto& completed : quest.completedConditions) {
            if (QuestTextMatches(completed, lowerSearch))
                return true;
        }

        return false;
        };

    std::vector<const TarkovDevTasks*> visibleAllQuests;
    std::vector<const QuestData*> visibleActiveQuests;
    std::vector<const TarkovDevTasks*> visibleSelectedQuests;

    if (questFilter == 0) {
        visibleAllQuests.reserve(tarkovDevTasksData.size());

        for (const auto& quest : tarkovDevTasksData) {
            if (staticQuestMatches(quest))
                visibleAllQuests.emplace_back(&quest);
        }

        std::stable_sort(visibleAllQuests.begin(), visibleAllQuests.end(), [&](const TarkovDevTasks* left, const TarkovDevTasks* right) {
            const bool leftActive = activeById.find(left->qID) != activeById.end();
            const bool rightActive = activeById.find(right->qID) != activeById.end();

            if (leftActive != rightActive)
                return leftActive;

            const bool leftSelected = selectedById.contains(left->qID);
            const bool rightSelected = selectedById.contains(right->qID);
            if (leftSelected != rightSelected)
                return leftSelected;

            return left->qName < right->qName;
            });
    }
    else if (questFilter == 1) {
        visibleActiveQuests.reserve(activeQuests.size());

        for (const auto& quest : activeQuests) {
            if (activeQuestMatches(quest))
                visibleActiveQuests.emplace_back(&quest);
        }

        std::sort(visibleActiveQuests.begin(), visibleActiveQuests.end(), [](const QuestData* left, const QuestData* right) {
            return left->questName < right->questName;
            });
    }
    else {
        visibleSelectedQuests.reserve(selectedQuestIds.size());

        for (const auto& quest : tarkovDevTasksData) {
            if (selectedById.contains(quest.qID) && !activeById.contains(quest.qID) && staticQuestMatches(quest))
                visibleSelectedQuests.emplace_back(&quest);
        }

        std::sort(visibleSelectedQuests.begin(), visibleSelectedQuests.end(), [](const TarkovDevTasks* left, const TarkovDevTasks* right) {
            return left->qName < right->qName;
            });
    }

    ImGui::TextUnformatted("任务数据库");
    ImGui::SameLine();
    const std::size_t inactiveSelectedCount = std::count_if(selectedQuestIds.begin(), selectedQuestIds.end(), [&](const std::string& questId) {
        return !activeById.contains(questId);
        });
    ImGui::TextDisabled("共 %zu 项  |  进行中 %zu 项  |  已选择 %zu 项", tarkovDevTasksData.size(), activeQuests.size(), inactiveSelectedCount);

    ImGui::Spacing();

    ImGui::TextDisabled("显示");
    ImGui::SameLine();
    ImGui::RadioButton("全部", &questFilter, 0);
    ImGui::SameLine();
    ImGui::RadioButton("进行中", &questFilter, 1);
    ImGui::SameLine();
    ImGui::RadioButton("已选择", &questFilter, 2);
    ImGui::SameLine(0.0f, 24.0f);

    const bool hasSearch = questSearch[0] != '\0';
    const float clearButtonWidth = hasSearch ? 54.0f : 0.0f;
    const float searchSpacing = hasSearch ? ImGui::GetStyle().ItemSpacing.x : 0.0f;
    ImGui::SetNextItemWidth(std::max(180.0f, ImGui::GetContentRegionAvail().x - clearButtonWidth - searchSpacing));
    ImGui::InputTextWithHint("##QuestSearch", "搜索任务、目标、物品或地图…", questSearch, IM_ARRAYSIZE(questSearch));

    if (hasSearch) {
        ImGui::SameLine();

        if (ImGui::Button("清除", ImVec2(clearButtonWidth, 0.0f)))
            questSearch[0] = '\0';
    }

    if (questFilter == 1) {
        bool memoryQuestsEnabled = questManager.areMemoryQuestsEnabled();

        if (ImGui::Checkbox("启用内存读取任务", &memoryQuestsEnabled)) {
            questManager.setMemoryQuestsEnabled(memoryQuestsEnabled);
            configManager.SaveConfig();
        }

        ImGui::SameLine();
        ImGui::TextDisabled("关闭后，仅使用在“全部”列表中手动启用的任务。");
    }

    const std::size_t sourceCount = questFilter == 0 ? tarkovDevTasksData.size() : questFilter == 1 ? activeQuests.size() : inactiveSelectedCount;
    const std::size_t visibleCount = questFilter == 0 ? visibleAllQuests.size() : questFilter == 1 ? visibleActiveQuests.size() : visibleSelectedQuests.size();

    ImGui::TextDisabled("显示 %zu / %zu %s", visibleCount, sourceCount, questFilter == 0 ? "个任务" : questFilter == 1 ? "个进行中任务" : "个已选任务");
    ImGui::Separator();

    if (visibleCount == 0) {
        ImGui::Spacing();

        if (hasSearch)
            ImGui::TextDisabled("没有符合“%s”的任务。", questSearch);
        else if (questFilter == 1)
            ImGui::TextDisabled("当前没有可用的进行中任务。");
        else if (questFilter == 2)
            ImGui::TextDisabled("尚未选择非活动任务。请从“全部”列表添加任务。");
        else
            ImGui::TextDisabled("任务数据库当前为空。");

        ImGui::End();
        return;
    }

    const auto mapDisplayName = [](const std::string& mapId) -> const char* {
        if (mapId == "bigmap") return "海关";
        if (mapId == "factory4_day" || mapId == "factory4_night" || mapId == "factory_event") return "工厂";
        if (mapId == "interchange") return "立交桥";
        if (mapId == "laboratory" || mapId == "laboratory_dark" || mapId == "laboratory_event") return "实验室";
        if (mapId == "lighthouse") return "灯塔";
        if (mapId == "RezervBase") return "储备站";
        if (mapId == "Shoreline") return "海岸线";
        if (mapId == "TarkovStreets" || mapId == "tarkovstreets") return "塔科夫街区";
        if (mapId == "Woods") return "森林";
        if (mapId == "Sandbox" || mapId == "Sandbox_high") return "零点地带";
        if (mapId == "Labyrinth") return "迷宫";
        if (mapId == "Terminal") return "终端";
        if (mapId == "Icebreaker") return "破冰船";
        return mapId.empty() ? "未知地图" : mapId.c_str();
        };

    const auto renderMaps = [&](const std::vector<std::string>& maps) {
        if (maps.empty())
            return;

        ImGui::TextDisabled(maps.size() == 1 ? "地图" : "地图");
        ImGui::Indent();

        for (const auto& map : maps)
            ImGui::BulletText("%s", mapDisplayName(map));

        ImGui::Unindent();
        };

    const auto renderItem = [&](const std::string& itemId) {
        if (itemId.empty())
            return;

        const std::string name = itemDisplayName(itemId);

        ImGui::BulletText("%s", name.empty() ? "未知物品" : name.c_str());
        };

    const auto renderAcceptedItems = [&](const TarkovObjective& objective) {
        if (!objective.itemIds.empty()) {
            ImGui::TextDisabled(objective.itemIds.size() == 1 ? "物品" : "可接受物品（%zu）", objective.itemIds.size());
            ImGui::Indent();

            for (const auto& itemId : objective.itemIds)
                renderItem(itemId);

            ImGui::Unindent();
        }
        else if (!objective.itemId.empty()) {
            ImGui::TextDisabled("物品");
            ImGui::Indent();
            renderItem(objective.itemId);
            ImGui::Unindent();
        }

        if (!objective.questItemId.empty()) {
            ImGui::TextDisabled("任务物品");
            ImGui::Indent();
            renderItem(objective.questItemId);
            ImGui::Unindent();
        }
        };

    const auto renderObjectiveMeta = [](const TarkovObjective& objective) {
        std::string details;
        if (objective.count > 1)
            details = "Required: " + std::to_string(objective.count);
        if (objective.foundInRaid)
            details += (details.empty() ? "" : "  |  ") + std::string("Found in raid");
        if (objective.optional)
            details += (details.empty() ? "" : "  |  ") + std::string("可选");
        if (!details.empty())
            ImGui::TextDisabled("%s", details.c_str());
        };

    const auto renderStaticObjectives = [&](const TarkovDevTasks& quest) {
        for (std::size_t index = 0; index < quest.objectives.size(); ++index) {
            const auto& objective = quest.objectives[index];
            ImGui::PushID(static_cast<int>(index));

            if (!objective.description.empty()) {
                ImGui::TextWrapped("%zu. %s", index + 1, objective.description.c_str());
                ImGui::TextColored(ImVec4(0.45f, 0.72f, 0.95f, 1.0f), "%s", QuestObjectiveTypeLabel(objective.type));
            }
            else {
                ImGui::Text("%zu. %s", index + 1, QuestObjectiveTypeLabel(objective.type));
            }

            ImGui::Indent();

            renderObjectiveMeta(objective);
            renderAcceptedItems(objective);
            renderMaps(objective.maps);

            if (!objective.zones.empty()) {
                ImGui::TextDisabled("地点（%zu）", objective.zones.size());
                ImGui::Indent();

                for (const auto& zone : objective.zones) {
                    ImGui::BulletText("%s", mapDisplayName(zone.mapNameId));
                }

                ImGui::Unindent();
            }

            ImGui::Unindent();

            if (index + 1 < quest.objectives.size())
                ImGui::Separator();

            ImGui::PopID();
        }
        };

    const auto renderActiveObjectives = [&](const QuestData& quest) {
        for (std::size_t index = 0; index < quest.objectives.size(); ++index) {
            const auto& objective = quest.objectives[index];
            const TarkovObjective* staticObjective = findStaticObjective(quest.questId, objective.objectiveId);
            ImGui::PushID(static_cast<int>(index));

            if (!objective.description.empty()) {
                ImGui::TextWrapped("%zu. %s", index + 1, objective.description.c_str());
                ImGui::TextColored(ImVec4(0.45f, 0.72f, 0.95f, 1.0f), "%s", QuestObjectiveTypeLabel(objective.type));
            }
            else {
                ImGui::Text("%zu. %s", index + 1, QuestObjectiveTypeLabel(objective.type));
            }

            ImGui::Indent();

            if (staticObjective) {
                renderObjectiveMeta(*staticObjective);
                renderAcceptedItems(*staticObjective);
            }
            else {
                if (!objective.itemId.empty()) {
                    ImGui::TextDisabled("物品");
                    ImGui::Indent();
                    renderItem(objective.itemId);
                    ImGui::Unindent();
                }

                if (!objective.questItemId.empty()) {
                    ImGui::TextDisabled("任务物品");
                    ImGui::Indent();
                    renderItem(objective.questItemId);
                    ImGui::Unindent();
                }
            }

            renderMaps(objective.maps);

            if (!objective.zones.empty()) {
                ImGui::TextDisabled("地点（%zu）", objective.zones.size());
                ImGui::Indent();

                for (const auto& zone : objective.zones) {
                    ImGui::BulletText("%s", mapDisplayName(zone.mapNameId));
                }

                ImGui::Unindent();
            }

            ImGui::Unindent();

            if (index + 1 < quest.objectives.size())
                ImGui::Separator();

            ImGui::PopID();
        }
        };

    const ImGuiTableFlags tableFlags =
        ImGuiTableFlags_RowBg |
        ImGuiTableFlags_Borders |
        ImGuiTableFlags_Resizable |
        ImGuiTableFlags_ScrollY |
        ImGuiTableFlags_SizingStretchProp;

    if (ImGui::BeginTable("##QuestDatabase", 3, tableFlags, ImGui::GetContentRegionAvail())) {
        ImGui::TableSetupColumn("任务", ImGuiTableColumnFlags_WidthStretch, 0.30f);
        ImGui::TableSetupColumn("目标", ImGuiTableColumnFlags_WidthStretch, 0.70f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 92.0f);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();

        int rowId = 0;

        const auto renderStaticQuestRow = [&](const TarkovDevTasks& quest) {
            const bool isActive = activeById.contains(quest.qID);
            const bool isSelected = selectedById.contains(quest.qID);
            std::size_t locationCount = 0;
            std::size_t itemCount = 0;

            for (const auto& objective : quest.objectives) {
                locationCount += objective.zones.size();
                if (objective.zones.empty())
                    locationCount += objective.maps.size();
                itemCount += countObjectiveItems(objective);
            }

            ImGui::PushID(rowId++);
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(quest.qName.empty() ? "未命名任务" : quest.qName.c_str());
            ImGui::PopTextWrapPos();

            ImGui::TableSetColumnIndex(1);
            const std::string summary = std::to_string(quest.objectives.size()) + " objectives  |  " +
                std::to_string(locationCount) + " locations  |  " + std::to_string(itemCount) + " items";

            if (ImGui::TreeNodeEx("##QuestDetails", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", summary.c_str())) {
                ImGui::Spacing();
                renderStaticObjectives(quest);
                ImGui::TreePop();
            }

            ImGui::TableSetColumnIndex(2);
            if (isActive)
                ImGui::TextColored(ImVec4(0.32f, 0.85f, 0.48f, 1.0f), "进行中");

            if (isSelected) {
                if (ImGui::SmallButton("移除"))
                    questManager.setQuestSelected(quest.qID, false);
            }
            else if (ImGui::SmallButton("启用")) {
                questManager.setQuestSelected(quest.qID, true);
            }

            ImGui::PopID();
            };

        if (questFilter == 0) {
            for (const TarkovDevTasks* quest : visibleAllQuests)
                renderStaticQuestRow(*quest);
        }
        else if (questFilter == 1) {
            for (const QuestData* quest : visibleActiveQuests) {
                std::size_t locationCount = 0;
                std::size_t itemCount = 0;

                for (const auto& objective : quest->objectives) {
                    locationCount += objective.zones.size();

                    if (objective.zones.empty())
                        locationCount += objective.maps.size();

                    const TarkovObjective* staticObjective = findStaticObjective(quest->questId, objective.objectiveId);

                    if (staticObjective)
                        itemCount += countObjectiveItems(*staticObjective);
                    else {
                        if (!objective.itemId.empty())
                            ++itemCount;

                        if (!objective.questItemId.empty())
                            ++itemCount;
                    }
                }

                ImGui::PushID(rowId++);
                ImGui::TableNextRow();

                ImGui::TableSetColumnIndex(0);
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextUnformatted(quest->questName.empty() ? "未命名任务" : quest->questName.c_str());
                ImGui::PopTextWrapPos();

                ImGui::TableSetColumnIndex(1);
                const std::string summary = std::to_string(quest->objectives.size()) + " remaining  |  " +
                    std::to_string(locationCount) + " locations  |  " + std::to_string(itemCount) + " items";

                if (ImGui::TreeNodeEx("##ActiveQuestDetails", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", summary.c_str())) {
                    ImGui::Spacing();
                    renderActiveObjectives(*quest);
                    ImGui::TreePop();
                }

                ImGui::TableSetColumnIndex(2);
                ImGui::TextColored(ImVec4(0.32f, 0.85f, 0.48f, 1.0f), "进行中");

                ImGui::PopID();
            }
        }
        else {
            for (const TarkovDevTasks* quest : visibleSelectedQuests)
                renderStaticQuestRow(*quest);
        }

        ImGui::EndTable();
    }

    ImGui::End();
}



}
