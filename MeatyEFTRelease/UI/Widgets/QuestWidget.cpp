#include "任务Widget.h"

#include "../includes.h"
#include "../config.h"
#include "../globals.h"
#include "../menuLayout.h"
#include "../../Tarkov/GameWorld/任务Manager.h"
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

static const char* 任务ObjectiveTypeLabel(const std::string& type)
{
    if (type == "find任务物品") return "Find quest item";
    if (type == "give任务物品") return "Hand over quest item";
    if (type == "plant物品") return "Plant item";
    if (type == "plant任务物品") return "Plant quest item";
    if (type == "find物品") return "Find item";
    if (type == "give物品") return "Hand over item";
    if (type == "visit") return "Visit location";
    if (type == "mark") return "Mark location";
    if (type == "extract") return "Extract";
    if (type == "shoot") return "Eliminate target";
    if (type == "buildWeapon") return "Build weapon";
    if (type == "experience") return "Gain experience";
    if (type == "skill") return "达到技能等级";
    if (type == "use物品") return "Use item";
    if (type == "sell物品") return "Sell item";
    if (type == "traderLevel") return "达到商人等级";
    if (type == "traderStanding") return "Reach trader standing";
    if (type == "taskStatus") return "Complete task";

    return type.empty() ? "未知目标" : type.c_str();
}

static bool 任务TextMatches(
    const std::string& value,
    const std::string& lowerSearch)
{
    return lowerSearch.empty() ||
        toLower(value).find(lowerSearch) != std::string::npos;
}

void render任务sWindow() {
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | menuLayout::WidgetMovementFlags(globals::个任务Window);
    static int questFilter = 0; // 0 = 全部, 1 = 进行中, 2 = 已选择
    static char questSearch[192] = "";

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    menuLayout::PrepareRightToolbarWindow(globals::个任务Window, "任务管理器", ImVec2(900.0f, 680.0f), globals::appWindowAlpha);
    ImGui::SetNextWindowSize(ImVec2(900.0f, 680.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(680.0f, 480.0f), ImVec2(viewport->Size.x - 40.0f, viewport->Size.y - 40.0f));

    if (!ImGui::Begin("任务管理器", &appMenu::app任务s, flags)) {
        ImGui::End();
        return;
    }

    if (menuLayout::RenderWidgetTitleBarControls(globals::个任务Window))
        configManager.SaveConfig();

    const std::vector<任务Data> active任务s = Get任务Data进行中Snapshot();
    const std::vector<std::string> selected任务Ids = Get已选择任务IdsSnapshot();
    const std::unordered_set<std::string> selectedById(selected任务Ids.begin(), selected任务Ids.end());

    std::unordered_map<std::string, const 任务Data*> activeById;
    activeById.reserve(active任务s.size());

    for (const auto& quest : active任务s) {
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

    const auto countObjective物品s = [](const TarkovObjective& objective) {
        std::size_t count = objective.itemIds.empty() ? (objective.itemId.empty() ? 0u : 1u) : objective.itemIds.size();

        if (!objective.quest物品Id.empty())
            ++count;

        return count;
        };

    const std::string lowerSearch = toLower(TrimEFT(std::string(questSearch)));

    const auto static任务Matches = [&](const TarkovDevTasks& quest) -> bool {
        if (lowerSearch.empty() || 任务TextMatches(quest.qName, lowerSearch) || 任务TextMatches(quest.qID, lowerSearch))
            return true;

        for (const auto& objective : quest.objectives) {
            if (任务TextMatches(objective.description, lowerSearch) ||
                任务TextMatches(objective.type, lowerSearch) ||
                任务TextMatches(objective.id, lowerSearch) ||
                任务TextMatches(objective.itemId, lowerSearch) ||
                任务TextMatches(objective.quest物品Id, lowerSearch)) {
                return true;
            }

            for (const auto& itemId : objective.itemIds) {
                if (任务TextMatches(itemId, lowerSearch))
                    return true;
            }

            for (const auto& map : objective.maps) {
                if (任务TextMatches(map, lowerSearch))
                    return true;
            }

            for (const auto& zone : objective.zones) {
                if (任务TextMatches(zone.mapNameId, lowerSearch))
                    return true;
            }
        }

        return false;
        };

    const auto active任务Matches = [&](const 任务Data& quest) -> bool {
        if (lowerSearch.empty() || 任务TextMatches(quest.questName, lowerSearch) || 任务TextMatches(quest.questId, lowerSearch))
            return true;

        for (const auto& objective : quest.objectives) {
            if (任务TextMatches(objective.description, lowerSearch) ||
                任务TextMatches(objective.type, lowerSearch) ||
                任务TextMatches(objective.objectiveId, lowerSearch) ||
                任务TextMatches(objective.itemId, lowerSearch) ||
                任务TextMatches(objective.quest物品Id, lowerSearch)) {
                return true;
            }

            const TarkovObjective* staticObjective = findStaticObjective(quest.questId, objective.objectiveId);

            if (staticObjective) {
                for (const auto& itemId : staticObjective->itemIds) {
                    if (任务TextMatches(itemId, lowerSearch))
                        return true;
                }
            }

            for (const auto& map : objective.maps) {
                if (任务TextMatches(map, lowerSearch))
                    return true;
            }

            for (const auto& zone : objective.zones) {
                if (任务TextMatches(zone.mapNameId, lowerSearch))
                    return true;
            }
        }

        for (const auto& completed : quest.completedConditions) {
            if (任务TextMatches(completed, lowerSearch))
                return true;
        }

        return false;
        };

    std::vector<const TarkovDevTasks*> visible全部任务s;
    std::vector<const 任务Data*> visible进行中任务s;
    std::vector<const TarkovDevTasks*> visible已选择任务s;

    if (questFilter == 0) {
        visible全部任务s.reserve(tarkovDevTasksData.size());

        for (const auto& quest : tarkovDevTasksData) {
            if (static任务Matches(quest))
                visible全部任务s.emplace_back(&quest);
        }

        std::stable_sort(visible全部任务s.begin(), visible全部任务s.end(), [&](const TarkovDevTasks* left, const TarkovDevTasks* right) {
            const bool left进行中 = activeById.find(left->qID) != activeById.end();
            const bool right进行中 = activeById.find(right->qID) != activeById.end();

            if (left进行中 != right进行中)
                return left进行中;

            const bool left已选择 = selectedById.contains(left->qID);
            const bool right已选择 = selectedById.contains(right->qID);
            if (left已选择 != right已选择)
                return left已选择;

            return left->qName < right->qName;
            });
    }
    else if (questFilter == 1) {
        visible进行中任务s.reserve(active任务s.size());

        for (const auto& quest : active任务s) {
            if (active任务Matches(quest))
                visible进行中任务s.emplace_back(&quest);
        }

        std::sort(visible进行中任务s.begin(), visible进行中任务s.end(), [](const 任务Data* left, const 任务Data* right) {
            return left->questName < right->questName;
            });
    }
    else {
        visible已选择任务s.reserve(selected任务Ids.size());

        for (const auto& quest : tarkovDevTasksData) {
            if (selectedById.contains(quest.qID) && !activeById.contains(quest.qID) && static任务Matches(quest))
                visible已选择任务s.emplace_back(&quest);
        }

        std::sort(visible已选择任务s.begin(), visible已选择任务s.end(), [](const TarkovDevTasks* left, const TarkovDevTasks* right) {
            return left->qName < right->qName;
            });
    }

    ImGui::TextUnformatted("任务数据库");
    ImGui::SameLine();
    const std::size_t inactive已选择Count = std::count_if(selected任务Ids.begin(), selected任务Ids.end(), [&](const std::string& questId) {
        return !activeById.contains(questId);
        });
    ImGui::TextDisabled("%zu 总计  |  %zu active  |  %zu selected", tarkovDevTasksData.size(), active任务s.size(), inactive已选择Count);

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
    const float searchSpacing = hasSearch ? ImGui::GetStyle().物品Spacing.x : 0.0f;
    ImGui::SetNext物品Width(std::max(180.0f, ImGui::GetContentRegionAvail().x - clearButtonWidth - searchSpacing));
    ImGui::InputTextWithHint("##任务Search", "搜索任务、目标、物品或地图…", questSearch, IM_ARRAYSIZE(questSearch));

    if (hasSearch) {
        ImGui::SameLine();

        if (ImGui::Button("清除", ImVec2(clearButtonWidth, 0.0f)))
            questSearch[0] = '\0';
    }

    if (questFilter == 1) {
        bool memory任务s启用d = questManager.areMemory任务s启用d();

        if (ImGui::Checkbox("启用内存读取任务", &memory任务s启用d)) {
            questManager.setMemory任务s启用d(memory任务s启用d);
            configManager.SaveConfig();
        }

        ImGui::SameLine();
        ImGui::TextDisabled("Turn off to use only 个任务 enabled manually from 全部.");
    }

    const std::size_t sourceCount = questFilter == 0 ? tarkovDevTasksData.size() : questFilter == 1 ? active任务s.size() : inactive已选择Count;
    const std::size_t visibleCount = questFilter == 0 ? visible全部任务s.size() : questFilter == 1 ? visible进行中任务s.size() : visible已选择任务s.size();

    ImGui::TextDisabled("显示ing %zu of %zu %s", visibleCount, sourceCount, questFilter == 0 ? "个任务" : questFilter == 1 ? "active 个任务" : "selected 个任务");
    ImGui::Separator();

    if (visibleCount == 0) {
        ImGui::Spacing();

        if (hasSearch)
            ImGui::TextDisabled("No 个任务 match \"%s\".", questSearch);
        else if (questFilter == 1)
            ImGui::TextDisabled("No active 个任务 are currently available.");
        else if (questFilter == 2)
            ImGui::TextDisabled("No inactive 个任务 are selected. Add 个任务 from 全部.");
        else
            ImGui::TextDisabled("任务数据库当前为空。");

        ImGui::End();
        return;
    }

    const auto mapDisplayName = [](const std::string& mapId) -> const char* {
        if (mapId == "bigmap") return "Customs";
        if (mapId == "factory4_day" || mapId == "factory4_night" || mapId == "factory_event") return "Factory";
        if (mapId == "laboratory" || mapId == "laboratory_dark" || mapId == "laboratory_event") return "The Lab";
        if (mapId == "RezervBase") return "Reserve";
        if (mapId == "TarkovStreets" || mapId == "tarkovstreets") return "Streets of Tarkov";
        if (mapId == "Sandbox" || mapId == "Sandbox_high") return "Ground Zero";
        return mapId.empty() ? "未知地图" : mapId.c_str();
        };

    const auto render地图s = [&](const std::vector<std::string>& maps) {
        if (maps.empty())
            return;

        ImGui::TextDisabled(maps.size() == 1 ? "地图" : "地图s");
        ImGui::Indent();

        for (const auto& map : maps)
            ImGui::BulletText("%s", mapDisplayName(map));

        ImGui::Unindent();
        };

    const auto render物品 = [&](const std::string& itemId) {
        if (itemId.empty())
            return;

        const std::string name = itemDisplayName(itemId);

        ImGui::BulletText("%s", name.empty() ? "未知物品" : name.c_str());
        };

    const auto renderAccepted物品s = [&](const TarkovObjective& objective) {
        if (!objective.itemIds.empty()) {
            ImGui::TextDisabled(objective.itemIds.size() == 1 ? "物品" : "可接受物品 (%zu)", objective.itemIds.size());
            ImGui::Indent();

            for (const auto& itemId : objective.itemIds)
                render物品(itemId);

            ImGui::Unindent();
        }
        else if (!objective.itemId.empty()) {
            ImGui::TextDisabled("物品");
            ImGui::Indent();
            render物品(objective.itemId);
            ImGui::Unindent();
        }

        if (!objective.quest物品Id.empty()) {
            ImGui::TextDisabled("任务物品");
            ImGui::Indent();
            render物品(objective.quest物品Id);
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
                ImGui::TextColored(ImVec4(0.45f, 0.72f, 0.95f, 1.0f), "%s", 任务ObjectiveTypeLabel(objective.type));
            }
            else {
                ImGui::Text("%zu. %s", index + 1, 任务ObjectiveTypeLabel(objective.type));
            }

            ImGui::Indent();

            renderObjectiveMeta(objective);
            renderAccepted物品s(objective);
            render地图s(objective.maps);

            if (!objective.zones.empty()) {
                ImGui::TextDisabled("地点 (%zu)", objective.zones.size());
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

    const auto render进行中Objectives = [&](const 任务Data& quest) {
        for (std::size_t index = 0; index < quest.objectives.size(); ++index) {
            const auto& objective = quest.objectives[index];
            const TarkovObjective* staticObjective = findStaticObjective(quest.questId, objective.objectiveId);
            ImGui::PushID(static_cast<int>(index));

            if (!objective.description.empty()) {
                ImGui::TextWrapped("%zu. %s", index + 1, objective.description.c_str());
                ImGui::TextColored(ImVec4(0.45f, 0.72f, 0.95f, 1.0f), "%s", 任务ObjectiveTypeLabel(objective.type));
            }
            else {
                ImGui::Text("%zu. %s", index + 1, 任务ObjectiveTypeLabel(objective.type));
            }

            ImGui::Indent();

            if (staticObjective) {
                renderObjectiveMeta(*staticObjective);
                renderAccepted物品s(*staticObjective);
            }
            else {
                if (!objective.itemId.empty()) {
                    ImGui::TextDisabled("物品");
                    ImGui::Indent();
                    render物品(objective.itemId);
                    ImGui::Unindent();
                }

                if (!objective.quest物品Id.empty()) {
                    ImGui::TextDisabled("任务物品");
                    ImGui::Indent();
                    render物品(objective.quest物品Id);
                    ImGui::Unindent();
                }
            }

            render地图s(objective.maps);

            if (!objective.zones.empty()) {
                ImGui::TextDisabled("地点 (%zu)", objective.zones.size());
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

    if (ImGui::BeginTable("##任务Database", 3, tableFlags, ImGui::GetContentRegionAvail())) {
        ImGui::TableSetupColumn("任务", ImGuiTableColumnFlags_WidthStretch, 0.30f);
        ImGui::TableSetupColumn("Objectives", ImGuiTableColumnFlags_WidthStretch, 0.70f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 92.0f);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();

        int rowId = 0;

        const auto renderStatic任务Row = [&](const TarkovDevTasks& quest) {
            const bool is进行中 = activeById.contains(quest.qID);
            const bool is已选择 = selectedById.contains(quest.qID);
            std::size_t locationCount = 0;
            std::size_t itemCount = 0;

            for (const auto& objective : quest.objectives) {
                locationCount += objective.zones.size();
                if (objective.zones.empty())
                    locationCount += objective.maps.size();
                itemCount += countObjective物品s(objective);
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

            if (ImGui::TreeNodeEx("##任务Details", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", summary.c_str())) {
                ImGui::Spacing();
                renderStaticObjectives(quest);
                ImGui::TreePop();
            }

            ImGui::TableSetColumnIndex(2);
            if (is进行中)
                ImGui::TextColored(ImVec4(0.32f, 0.85f, 0.48f, 1.0f), "进行中");

            if (is已选择) {
                if (ImGui::SmallButton("Remove"))
                    questManager.set任务已选择(quest.qID, false);
            }
            else if (ImGui::SmallButton("启用")) {
                questManager.set任务已选择(quest.qID, true);
            }

            ImGui::PopID();
            };

        if (questFilter == 0) {
            for (const TarkovDevTasks* quest : visible全部任务s)
                renderStatic任务Row(*quest);
        }
        else if (questFilter == 1) {
            for (const 任务Data* quest : visible进行中任务s) {
                std::size_t locationCount = 0;
                std::size_t itemCount = 0;

                for (const auto& objective : quest->objectives) {
                    locationCount += objective.zones.size();

                    if (objective.zones.empty())
                        locationCount += objective.maps.size();

                    const TarkovObjective* staticObjective = findStaticObjective(quest->questId, objective.objectiveId);

                    if (staticObjective)
                        itemCount += countObjective物品s(*staticObjective);
                    else {
                        if (!objective.itemId.empty())
                            ++itemCount;

                        if (!objective.quest物品Id.empty())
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

                if (ImGui::TreeNodeEx("##进行中任务Details", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", summary.c_str())) {
                    ImGui::Spacing();
                    render进行中Objectives(*quest);
                    ImGui::TreePop();
                }

                ImGui::TableSetColumnIndex(2);
                ImGui::TextColored(ImVec4(0.32f, 0.85f, 0.48f, 1.0f), "进行中");

                ImGui::PopID();
            }
        }
        else {
            for (const TarkovDevTasks* quest : visible已选择任务s)
                renderStatic任务Row(*quest);
        }

        ImGui::EndTable();
    }

    ImGui::End();
}



}
