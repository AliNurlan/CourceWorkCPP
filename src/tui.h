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

struct ScreenState {
    std::string current_operation = "Ready";
    std::string current_content = "Type a command below. Press ? to list commands.";
    std::string previous_result = "No previous operation.";
    std::string status = "Ready";
};

using CommandHandler = std::function<void(const std::string&, ScreenState&)>;

void RunApplication(ScreenState& state,
                    const std::vector<Command>& commands,
                    CommandHandler on_command);

} // namespace movie_catalog_ui
