#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ftxui {
class ComponentBase;
using Component = std::shared_ptr<ComponentBase>;
}

namespace movie_catalog_ui {

struct Command {
    std::string name;
    std::string description;
};

struct MovieOption {
    int id{};
    std::string title;
    std::string genre;
    int year{};
    double rating{};
    bool watched{};
    std::vector<int> tag_ids;
};

struct TagOption {
    int id{};
    std::string name;
};

struct UiData {
    std::vector<MovieOption> movies;
    std::vector<TagOption> tags;
};

struct CommandRequest {
    std::string command;
    std::string text;
    std::string title;
    std::string genre;
    std::string new_tag_name;
    int movie_id{};
    int tag_id{};
    int year{};
    double rating{};
    bool watched{};
    bool confirmed{};
    std::vector<int> tag_ids;
};

struct ScreenState {
    std::string current_operation = "Ready";
    std::string current_content = "Type a command below. Press ? to list commands.";
    std::string previous_result = "No previous operation.";
    std::string status = "Ready";
    bool should_exit = false;
};

using CommandHandler = std::function<void(const CommandRequest&, ScreenState&)>;
using UiDataProvider = std::function<UiData()>;

void RunApplication(ScreenState& state,
                    const std::vector<Command>& commands,
                    CommandHandler on_command,
                    UiDataProvider get_ui_data);

} // namespace movie_catalog_ui
