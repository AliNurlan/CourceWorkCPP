#include "tui.h"

#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>

#include <algorithm>
#include <cctype>
#include <exception>
#include <sstream>
#include <string>
#include <vector>

namespace movie_catalog_ui {
namespace {

using namespace ftxui;

// Values that change while the interface is running.
struct UiState {
    std::string command_line;
    std::string previous_query;
    int selected_suggestion = -1;
    int focus = 0;
    int current_scroll = 0;
    int previous_scroll = 0;
};

std::string Lowercase(std::string value) {
    for (char& character : value) {
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    }
    return value;
}

// The function receives a search text and a list of commands and returns pointers to the matching commands
std::vector<const Command*> FindMatches(const std::string& query,
                                        const std::vector<Command>& commands) {
    std::vector<const Command*> matches;
    const std::string lowercase_query = Lowercase(query);

    if (lowercase_query.empty()) {
        return matches;
    }

    for (const Command& command : commands) {
        const std::string lowercase_name = Lowercase(command.name);
        if (lowercase_name.find(lowercase_query) != std::string::npos) {
            matches.push_back(&command);
        }
    }

    return matches;
}

// splits text into lines of a given width.
std::vector<std::string> WrapLines(const std::string& value, int width) {
    std::vector<std::string> lines;
    std::stringstream input(value);
    std::string source_line;
    const std::size_t safe_width = static_cast<std::size_t>(std::max(1, width));

    while (std::getline(input, source_line)) {
        if (source_line.empty()) {
            lines.push_back("");
            continue;
        }

        std::stringstream words(source_line);
        std::string word;
        std::string wrapped_line;

        while (words >> word) {
            if (wrapped_line.empty()) {
                wrapped_line = word;
            } else if (wrapped_line.size() + 1 + word.size() <= safe_width) {
                wrapped_line += " " + word;
            } else {
                lines.push_back(wrapped_line);
                wrapped_line = word;
            }
        }

        if (!wrapped_line.empty()) {
            lines.push_back(wrapped_line);
        }
    }

    if (lines.empty()) {
        lines.push_back("");
    }

    return lines;
}


Element DrawScrollableText(const std::string& value, int& scroll_offset,
                           int width, int height) {
    const std::vector<std::string> lines = WrapLines(value, width);
    const int last_offset = std::max(0, static_cast<int>(lines.size()) - height);
    scroll_offset = std::clamp(scroll_offset, 0, last_offset);

    Elements visible_lines;
    const int end = std::min(static_cast<int>(lines.size()), scroll_offset + height);
    for (int line_number = scroll_offset; line_number < end; ++line_number) {
        visible_lines.push_back(text(lines[static_cast<std::size_t>(line_number)]));
    }

    while (static_cast<int>(visible_lines.size()) < height) {
        visible_lines.push_back(text(""));
    }

    return vbox(std::move(visible_lines)) | frame;
}

Element DrawSuggestions(const std::vector<const Command*>& matches,
                        int selected_suggestion) {
    if (matches.empty()) {
        return text("");
    }

    const int shown_count = std::min(5, static_cast<int>(matches.size()));
    const int selected_index = std::clamp(selected_suggestion, 0,
                                          static_cast<int>(matches.size()) - 1);
    const int first_index = std::clamp(selected_index - 2, 0,
                                       static_cast<int>(matches.size()) - shown_count);

    Elements suggestion_lines;
    for (int index = first_index; index < first_index + shown_count; ++index) {
        const Command& command = *matches[static_cast<std::size_t>(index)];
        const bool is_selected = index == selected_suggestion;

        Element marker = text(is_selected ? "> " : "  ");
        if (is_selected) {
            marker = marker | color(Color::Cyan);
        } else {
            marker = marker | dim;
        }

        Element suggestion = hbox({
            marker,
            text(command.name) | bold,
            text("  " + command.description) | dim,
        });

        if (is_selected) {
            suggestion = suggestion | bgcolor(Color::GrayDark);
        }
        suggestion_lines.push_back(suggestion);
    }

    return vbox({
        text("Suggestions") | bold,
        vbox(std::move(suggestion_lines)) | border,
    });
}

Element DrawScreen(ScreenState& screen_state, UiState& ui_state,
                   const std::vector<Command>& commands, Component input) {
    const int width = std::max(30, Terminal::Size().dimx);
    const int height = std::max(12, Terminal::Size().dimy);
    const int content_height = std::max(3, height - 11);
    const int left_width = std::max(18, width * 70 / 100);
    const int right_width = std::max(12, width - left_width - 3);

    // Typing a new query cancels the previous explicit suggestion choice.
    if (ui_state.command_line != ui_state.previous_query) {
        ui_state.previous_query = ui_state.command_line;
        ui_state.selected_suggestion = -1;
    }

    const std::vector<const Command*> matches =
        FindMatches(ui_state.command_line, commands);
    if (ui_state.selected_suggestion >= static_cast<int>(matches.size())) {
        ui_state.selected_suggestion = static_cast<int>(matches.size()) - 1;
    }

    const int suggestion_count = std::min(5, static_cast<int>(matches.size()));
    const int suggestion_height = matches.empty() ? 0 : suggestion_count + 2;
    const bool enough_room = height >= 16 && content_height >= suggestion_height + 2;

    Element suggestions = DrawSuggestions(matches, ui_state.selected_suggestion);
    Element current_text = DrawScrollableText(
        screen_state.current_content, ui_state.current_scroll, left_width - 4, content_height - 2);
    Element previous_text = DrawScrollableText(
        screen_state.previous_result, ui_state.previous_scroll, right_width - 4, content_height - 2);

    Element current_panel = vbox({
        text(screen_state.current_operation) | bold,
        separator(),
        current_text,
    }) | size(WIDTH, EQUAL, left_width) | size(HEIGHT, EQUAL, content_height) | border;
    if (ui_state.focus == 1) {
        current_panel = current_panel | color(Color::Cyan);
    }

    Element previous_panel = vbox({
        text("Previous operation") | bold,
        separator(),
        previous_text,
    }) | size(WIDTH, EQUAL, right_width) | size(HEIGHT, EQUAL, content_height) | border;
    if (ui_state.focus == 2) {
        previous_panel = previous_panel | color(Color::Cyan);
    }

    Element command_label = text(ui_state.focus == 0 ? " COMMAND " : " command ") | border;
    if (ui_state.focus == 0) {
        command_label = command_label | bold | color(Color::Cyan);
    } else {
        command_label = command_label | dim;
    }

    Element command_row = hbox({
        command_label,
        input->Render() | flex | border,
    }) | size(HEIGHT, EQUAL, 3);

    Elements layout = {
        text("MOVIE CATALOG") | bold | center,
        separator(),
        hbox({current_panel | flex, previous_panel}),
    };

    if (!matches.empty()) {
        if (enough_room) {
            layout.push_back(suggestions);
        } else {
            Element current_panel_with_suggestions = vbox({
                text(screen_state.current_operation) | bold,
                separator(),
                current_text,
                suggestions | flex,
            }) | size(WIDTH, EQUAL, left_width) |
                size(HEIGHT, EQUAL, content_height) | border;
            if (ui_state.focus == 1) {
                current_panel_with_suggestions = current_panel_with_suggestions | color(Color::Cyan);
            }
            layout[2] = hbox({current_panel_with_suggestions | flex, previous_panel});
        }
    }

    layout.push_back(command_row);
    layout.push_back(text(screen_state.status +
        "   |   ↑/↓ navigate  Enter run  Tab/Shift+Tab focus  ? commands"));
    return vbox(std::move(layout));
}

const Command* FindExactCommand(const std::string& query,
                                const std::vector<Command>& commands) {
    const std::string lowercase_query = Lowercase(query);
    for (const Command& command : commands) {
        if (Lowercase(command.name) == lowercase_query) {
            return &command;
        }
    }
    return nullptr;
}

void RunCommand(const Command& command, ScreenState& screen_state,
                CommandHandler on_command, UiState& ui_state) {
    screen_state.current_operation = command.name;
    screen_state.status = "Running " + command.name + "...";

    try {
        on_command(command.name, screen_state);
        screen_state.previous_result = screen_state.current_content;
        screen_state.status = "Completed: " + command.name;
    } catch (const std::exception& error) {
        screen_state.status = std::string("Error: ") + error.what();
    }

    ui_state.command_line.clear();
    ui_state.previous_query.clear();
    ui_state.selected_suggestion = -1;
    ui_state.current_scroll = 0;
}

bool HandleEvent(Event event, ScreenState& screen_state, UiState& ui_state,
                 const std::vector<Command>& commands, CommandHandler on_command,
                 ScreenInteractive& screen) {
    if (event == Event::Tab || event == Event::TabReverse) {
        const int direction = event == Event::Tab ? 1 : 2;
        ui_state.focus = (ui_state.focus + direction) % 3;
        return true;
    }

    if (event == Event::ArrowUp || event == Event::ArrowDown) {
        const int direction = event == Event::ArrowDown ? 1 : -1;

        if (ui_state.focus == 0 && !ui_state.command_line.empty()) {
            const std::vector<const Command*> matches =
                FindMatches(ui_state.command_line, commands);
            if (!matches.empty()) {
                if (ui_state.selected_suggestion == -1) {
                    ui_state.selected_suggestion = direction == 1
                        ? 0 : static_cast<int>(matches.size()) - 1;
                } else {
                    ui_state.selected_suggestion = std::clamp(
                        ui_state.selected_suggestion + direction, 0,
                        static_cast<int>(matches.size()) - 1);
                }
            }
        } else if (ui_state.focus == 1) {
            ui_state.current_scroll = std::max(0, ui_state.current_scroll + direction);
        } else if (ui_state.focus == 2) {
            ui_state.previous_scroll = std::max(0, ui_state.previous_scroll + direction);
        }

        screen.PostEvent(Event::Custom);
        return true;
    }

    if (event == Event::PageUp || event == Event::PageDown) {
        const int distance = event == Event::PageDown ? 8 : -8;
        if (ui_state.focus == 1) {
            ui_state.current_scroll = std::max(0, ui_state.current_scroll + distance);
        }
        if (ui_state.focus == 2) {
            ui_state.previous_scroll = std::max(0, ui_state.previous_scroll + distance);
        }
        screen.PostEvent(Event::Custom);
        return true;
    }

    if (event == Event::Character('?') && ui_state.focus == 0) {
        ui_state.command_line = "?";
        ui_state.previous_query.clear();
        ui_state.selected_suggestion = -1;
        return true;
    }

    if (event == Event::Return && ui_state.focus == 0) {
        const Command* command = FindExactCommand(ui_state.command_line, commands);
        if (command == nullptr && ui_state.selected_suggestion >= 0) {
            const std::vector<const Command*> matches =
                FindMatches(ui_state.command_line, commands);
            if (ui_state.selected_suggestion < static_cast<int>(matches.size())) {
                command = matches[static_cast<std::size_t>(ui_state.selected_suggestion)];
            }
        }

        if (command != nullptr) {
            RunCommand(*command, screen_state, on_command, ui_state);
            screen.PostEvent(Event::Custom);
        } else {
            screen_state.status = "No exact command selected. Use ↑/↓ to choose a suggestion.";
        }
        return true;
    }

    return false;
}

} // namespace

void RunApplication(ScreenState& screen_state,
                    const std::vector<Command>& commands,
                    CommandHandler on_command) {
    UiState ui_state;
    ScreenInteractive screen = ScreenInteractive::Fullscreen();
    Component input = Input(&ui_state.command_line, "Enter command (type ? for help)");

    Component root = Renderer(input, [&] {
        return DrawScreen(screen_state, ui_state, commands, input);
    });

    root |= CatchEvent([&](Event event) {
        return HandleEvent(event, screen_state, ui_state, commands, on_command, screen);
    });
    root |= CatchEvent([&](Event event) {
        if (event == Event::CtrlC) {
            screen.Exit();
            return true;
        }
        return false;
    });

    screen.Loop(root);
}

} // namespace movie_catalog_ui
