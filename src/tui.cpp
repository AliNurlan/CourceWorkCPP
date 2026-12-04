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
    bool form_active = false;
    CommandRequest request;
    int form_step = 0;
    std::string form_prompt;
    std::string form_help;
};

bool NeedsForm(const std::string& command) {
    return command == "add" || command == "edit" || command == "delete" ||
           command == "search" || command == "filter" || command == "tag";
}

void StartForm(const std::string& command, UiState& ui_state) {
    ui_state.form_active = true;
    ui_state.form_step = 0;
    ui_state.request = CommandRequest{};
    ui_state.request.command = command;
    ui_state.command_line.clear();

    if (command == "add") {
        ui_state.form_help = "Enter each movie field. Leave tag IDs blank for no tags.";
        ui_state.form_prompt = "Title";
    } else if (command == "edit") {
        ui_state.form_help = "Choose a movie ID, then enter replacement values.";
        ui_state.form_prompt = "Movie ID to edit";
    } else if (command == "delete") {
        ui_state.form_help = "Choose a movie ID. The next step asks for confirmation.";
        ui_state.form_prompt = "Movie ID to delete";
    } else if (command == "search") {
        ui_state.form_help = "Search movie titles and genres.";
        ui_state.form_prompt = "Search text";
    } else if (command == "filter") {
        ui_state.form_help = "Show movies with this rating or higher.";
        ui_state.form_prompt = "Minimum rating (0-10)";
    } else if (command == "tag") {
        ui_state.form_help = "Choose a tag ID to filter movies.";
        ui_state.form_prompt = "Tag ID";
    }
}

std::string FormInstructions(const UiState& ui_state, const UiData& data) {
    if (!ui_state.form_active) {
        return "";
    }

    std::ostringstream output; //AI: advice to use this for operating with strings
    output << ui_state.form_help << "\n\n";
    if (ui_state.request.command == "edit" || ui_state.request.command == "delete") {
        output << "Movies:\n";
        for (const MovieOption& movie : data.movies) {
            output << "  " << movie.id << "  " << movie.title << '\n';
        }
    }
    if (ui_state.request.command == "tag") {
        output << "Tags:\n";
        for (const TagOption& tag : data.tags) {
            output << "  " << tag.id << "  " << tag.name << '\n';
        }
    }
    if ((ui_state.request.command == "add" || ui_state.request.command == "edit") &&
        ui_state.form_step >= (ui_state.request.command == "add" ? 5 : 6)) {
        output << "\nTags (enter IDs separated by spaces):\n";
        for (const TagOption& tag : data.tags) {
            output << "  " << tag.id << "  " << tag.name << '\n';
        }
        output << "Use 0 for no tags.\n";
    }
    return output.str();
}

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
        if (lowercase_name.rfind(lowercase_query, 0) == 0) {
            matches.push_back(&command);
        }
    }

    return matches;
}

//AI: this decoration function was copied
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


//AI: Gemini modified scrollbox code from oficial guide book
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

void SetFormStep(UiState& ui_state, int step, const std::string& initial_value = "") {
    ui_state.form_step = step;
    ui_state.command_line = initial_value;
    const std::string& command = ui_state.request.command;

    if (command == "add") {
        const std::vector<std::string> prompts = {
            "Title", "Genre", "Year (1888-2100)", "Rating (0-10)",
            "Watched? (y/n)", "Tag IDs separated by spaces (0 for none)",
            "New tag name (leave blank to skip)"
        };
        if (step < static_cast<int>(prompts.size())) ui_state.form_prompt = prompts[step];
    } else if (command == "edit") {
        const std::vector<std::string> prompts = {
            "Movie ID to edit", "Title", "Genre", "Year (1888-2100)",
            "Rating (0-10)", "Watched? (y/n)",
            "Tag IDs separated by spaces (0 for none)",
            "New tag name (leave blank to skip)"
        };
        if (step < static_cast<int>(prompts.size())) ui_state.form_prompt = prompts[step];
    } else if (command == "delete") {
        ui_state.form_prompt = step == 0 ? "Movie ID to delete" : "Confirm delete? (y/n)";
    } else if (command == "search") {
        ui_state.form_prompt = "Search text";
    } else if (command == "filter") {
        ui_state.form_prompt = "Minimum rating (0-10)";
    } else if (command == "tag") {
        ui_state.form_prompt = "Tag ID";
    }
}

bool ReadInteger(const std::string& value, int& result) {
    try {
        std::size_t used = 0;
        result = std::stoi(value, &used);
        return used == value.size();
    } catch (const std::exception&) {
        return false;
    }
}

bool ReadNumber(const std::string& value, double& result) {
    try {
        std::size_t used = 0;
        result = std::stod(value, &used);
        return used == value.size();
    } catch (const std::exception&) {
        return false;
    }
}

bool ReadTagIds(const std::string& value, std::vector<int>& tag_ids) {
    std::stringstream input(value);
    int tag_id = 0;
    while (input >> tag_id) {
        if (tag_id == 0) {
            tag_ids.clear();
            return input.eof();
        }
        if (std::find(tag_ids.begin(), tag_ids.end(), tag_id) == tag_ids.end()) {
            tag_ids.push_back(tag_id);
        }
    }
    return input.eof();
}

void FinishForm(UiState& ui_state, ScreenState& screen_state,
                CommandHandler on_command, ScreenInteractive& screen) {
    try {
        on_command(ui_state.request, screen_state);
        screen_state.previous_result = screen_state.current_content;
        screen_state.status = "Completed: " + ui_state.request.command;
        ui_state.form_active = false;
        ui_state.form_help.clear();
        ui_state.command_line.clear();
        ui_state.current_scroll = 0;
        if (screen_state.should_exit) {
            screen.Exit();
        }
    } catch (const std::exception& error) {
        screen_state.status = std::string("Error: ") + error.what();
    }
}

void SubmitFormValue(UiState& ui_state, ScreenState& screen_state,
                     CommandHandler on_command, UiDataProvider get_ui_data,
                     ScreenInteractive& screen) {
    const std::string value = ui_state.command_line;
    const std::string& command = ui_state.request.command;
    CommandRequest& request = ui_state.request;

    if (command == "add") {
        //AI: speeded up writing these branches
        switch (ui_state.form_step) {
        case 0: request.title = value; SetFormStep(ui_state, 1); break;
        case 1: request.genre = value; SetFormStep(ui_state, 2); break;
        case 2:
            if (!ReadInteger(value, request.year)) { screen_state.status = "Enter a whole year."; return; }
            SetFormStep(ui_state, 3); break;
        case 3:
            if (!ReadNumber(value, request.rating)) { screen_state.status = "Enter a number from 0 to 10."; return; }
            SetFormStep(ui_state, 4); break;
        case 4: {
            const std::string watched = Lowercase(value);
            if (watched != "y" && watched != "yes" && watched != "n" && watched != "no") {
                screen_state.status = "Enter y or n."; return;
            }
            request.watched = watched == "y" || watched == "yes";
            SetFormStep(ui_state, 5); break;
        }
        case 5:
            request.tag_ids.clear();
            if (!ReadTagIds(value, request.tag_ids)) { screen_state.status = "Enter tag IDs separated by spaces."; return; }
            SetFormStep(ui_state, 6); break;
        case 6: request.new_tag_name = value; FinishForm(ui_state, screen_state, on_command, screen); return;
        }
    } else if (command == "edit") {
        if (ui_state.form_step == 0) {
            if (!ReadInteger(value, request.movie_id)) { screen_state.status = "Enter a movie ID."; return; }
            const UiData data = get_ui_data();
            const auto found = std::find_if(data.movies.begin(), data.movies.end(),
                [&request](const MovieOption& movie) { return movie.id == request.movie_id; });
            if (found == data.movies.end()) { screen_state.status = "Movie ID was not found."; return; }
            request.title = found->title;
            request.genre = found->genre;
            request.year = found->year;
            request.rating = found->rating;
            request.watched = found->watched;
            request.tag_ids = found->tag_ids;
            SetFormStep(ui_state, 1, request.title);
        } else {
            switch (ui_state.form_step) {
            case 1: request.title = value; SetFormStep(ui_state, 2, request.genre); break;
            case 2: request.genre = value; SetFormStep(ui_state, 3, std::to_string(request.year)); break;
            case 3:
                if (!ReadInteger(value, request.year)) { screen_state.status = "Enter a whole year."; return; }
                SetFormStep(ui_state, 4, std::to_string(request.rating)); break;
            case 4:
                if (!ReadNumber(value, request.rating)) { screen_state.status = "Enter a number from 0 to 10."; return; }
                SetFormStep(ui_state, 5, request.watched ? "y" : "n"); break;
            case 5: {
                const std::string watched = Lowercase(value);
                if (watched != "y" && watched != "yes" && watched != "n" && watched != "no") {
                    screen_state.status = "Enter y or n."; return;
                }
                request.watched = watched == "y" || watched == "yes";
                SetFormStep(ui_state, 6); break;
            }
            case 6:
                request.tag_ids.clear();
                if (!ReadTagIds(value, request.tag_ids)) { screen_state.status = "Enter tag IDs separated by spaces."; return; }
                SetFormStep(ui_state, 7); break;
            case 7: request.new_tag_name = value; FinishForm(ui_state, screen_state, on_command, screen); return;
            }
        }
    } else if (command == "delete") {
        if (ui_state.form_step == 0) {
            if (!ReadInteger(value, request.movie_id)) { screen_state.status = "Enter a movie ID."; return; }
            const UiData data = get_ui_data();
            const bool exists = std::any_of(data.movies.begin(), data.movies.end(),
                [&request](const MovieOption& movie) { return movie.id == request.movie_id; });
            if (!exists) { screen_state.status = "Movie ID was not found."; return; }
            SetFormStep(ui_state, 1, "n");
        } else {
            const std::string answer = Lowercase(value);
            if (answer != "y" && answer != "yes" && answer != "n" && answer != "no") {
                screen_state.status = "Enter y or n."; return;
            }
            if (answer == "n" || answer == "no") {
                ui_state.form_active = false;
                screen_state.status = "Delete cancelled.";
                ui_state.command_line.clear();
                return;
            }
            request.confirmed = true;
            FinishForm(ui_state, screen_state, on_command, screen);
            return;
        }
    } else if (command == "search") {
        request.text = value;
        FinishForm(ui_state, screen_state, on_command, screen);
        return;
    } else if (command == "filter") {
        if (!ReadNumber(value, request.rating)) { screen_state.status = "Enter a number from 0 to 10."; return; }
        FinishForm(ui_state, screen_state, on_command, screen);
        return;
    } else if (command == "tag") {
        if (!ReadInteger(value, request.movie_id)) { screen_state.status = "Enter a tag ID."; return; }
        request.tag_id = request.movie_id;
        FinishForm(ui_state, screen_state, on_command, screen);
        return;
    }

    ui_state.command_line.clear();
    screen.PostEvent(Event::Custom);
}

Element DrawScreen(ScreenState& screen_state, UiState& ui_state,
                   const std::vector<Command>& commands, Component input,
                   const UiData& ui_data) {
    const int width = std::max(30, Terminal::Size().dimx); //AI: help me with math for UI
    const int height = std::max(12, Terminal::Size().dimy);
    const int content_height = std::max(3, height - 11);
    const int left_width = std::max(18, width * 70 / 100);
    const int right_width = std::max(12, width - left_width - 3);

    // Typing a new query cancels the previous explicit suggestion choice.
    if (ui_state.command_line != ui_state.previous_query) {
        ui_state.previous_query = ui_state.command_line;
        ui_state.selected_suggestion = -1;
    }

    const std::vector<const Command*> matches = ui_state.form_active
        ? std::vector<const Command*>{}
        : FindMatches(ui_state.command_line, commands);
    if (ui_state.selected_suggestion >= static_cast<int>(matches.size())) {
        ui_state.selected_suggestion = static_cast<int>(matches.size()) - 1;
    }

    const int suggestion_count = std::min(5, static_cast<int>(matches.size()));
    const int suggestion_height = matches.empty() ? 0 : suggestion_count + 2;
    const bool enough_room = height >= 16 && content_height >= suggestion_height + 2; //AI: help

    Element suggestions = DrawSuggestions(matches, ui_state.selected_suggestion);
    std::string current_content = FormInstructions(ui_state, ui_data);
    if (ui_state.form_active) {
        current_content += "\n" + ui_state.form_prompt + ":\n";
        current_content += "Type the value in the input below and press Enter. Press Esc to cancel.";
    } else {
        current_content = screen_state.current_content;
    }
    Element current_text = DrawScrollableText(
        current_content, ui_state.current_scroll, left_width - 4, content_height - 2);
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

    const std::string input_label = ui_state.form_active
        ? " " + ui_state.form_prompt + " "
        : (ui_state.focus == 0 ? " COMMAND " : " command ");
    Element command_label = text(input_label) | border;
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

void DispatchCommand(const Command& command, ScreenState& screen_state,
                     UiState& ui_state, CommandHandler on_command,
                     UiDataProvider get_ui_data, ScreenInteractive& screen) {
    if (NeedsForm(command.name)) {
        const UiData data = get_ui_data(); //AI: give me advice hot ot handle data
        if ((command.name == "edit" || command.name == "delete") && data.movies.empty()) {
            screen_state.status = "There are no movies to select.";
            return;
        }
        if (command.name == "tag" && data.tags.empty()) {
            screen_state.status = "There are no tags to select.";
            return;
        }
        StartForm(command.name, ui_state);
        screen_state.current_operation = command.name;
        screen_state.status = "Enter the requested values. Press Esc to cancel.";
        screen.PostEvent(Event::Custom);
        return;
    }

    CommandRequest request;
    request.command = command.name;
    screen_state.current_operation = command.name;
    screen_state.status = "Running " + command.name + "...";
    try {
        on_command(request, screen_state);
        screen_state.previous_result = screen_state.current_content;
        screen_state.status = "Completed: " + command.name;
        ui_state.current_scroll = 0;
        ui_state.previous_scroll = 0;
        if (screen_state.should_exit) {
            screen.Exit();
        }
    } catch (const std::exception& error) {
        screen_state.status = std::string("Error: ") + error.what();
    }

    ui_state.command_line.clear();
    ui_state.previous_query.clear();
    ui_state.selected_suggestion = -1;
}

bool HandleEvent(Event event, ScreenState& screen_state, UiState& ui_state,
                 const std::vector<Command>& commands, CommandHandler on_command,
                 UiDataProvider get_ui_data, ScreenInteractive& screen) {
    if (event == Event::Tab || event == Event::TabReverse) {
        const int direction = event == Event::Tab ? 1 : 2;
        ui_state.focus = (ui_state.focus + direction) % 3;
        return true;
    }

    if (event == Event::ArrowUp || event == Event::ArrowDown) {
        const int direction = event == Event::ArrowDown ? 1 : -1;

        if (ui_state.focus == 0 && !ui_state.form_active && !ui_state.command_line.empty()) {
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

    if (event.is_mouse() &&
        (event.mouse().button == Mouse::WheelUp || event.mouse().button == Mouse::WheelDown)) {
        const int direction = event.mouse().button == Mouse::WheelDown ? 1 : -1;
        const int width = Terminal::Size().dimx;
        const int height = Terminal::Size().dimy;
        if (event.mouse().y < 3 || event.mouse().y >= height - 8) {
            return false;
        }
        if (event.mouse().x < width * 70 / 100) {
            ui_state.current_scroll = std::max(0, ui_state.current_scroll + direction * 3);
        } else {
            ui_state.previous_scroll = std::max(0, ui_state.previous_scroll + direction * 3);
        }
        screen.PostEvent(Event::Custom);
        return true;
    }

    if (event == Event::Escape && ui_state.form_active) {
        ui_state.form_active = false;
        ui_state.command_line.clear();
        screen_state.status = "Form cancelled.";
        screen.PostEvent(Event::Custom);
        return true;
    }

    if (event == Event::Character('?') && ui_state.focus == 0 && !ui_state.form_active) {
        ui_state.command_line = "?";
        ui_state.previous_query.clear();
        ui_state.selected_suggestion = -1;
        return true;
    }

    if (event == Event::Return && ui_state.focus == 0 && ui_state.form_active) {
        SubmitFormValue(ui_state, screen_state, on_command, get_ui_data, screen);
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
            DispatchCommand(*command, screen_state, ui_state, on_command,
                            get_ui_data, screen);
            screen.PostEvent(Event::Custom);
        } else {
            screen_state.status = "No exact command selected. Use ↑/↓ to choose a suggestion.";
        }
        return true;
    }

    return false;
}

} // namespace

//AI: helped to implement UI to main loop
void RunApplication(ScreenState& screen_state,
                    const std::vector<Command>& commands,
                    CommandHandler on_command,
                    UiDataProvider get_ui_data) {
    UiState ui_state;
    ScreenInteractive screen = ScreenInteractive::Fullscreen();
    Component input = Input(&ui_state.command_line, "Enter command (type ? for help)");

    Component current_focus = Button("Current operation", [] {});
    Component previous_focus = Button("Previous result", [] {});
    Component current_panel = Renderer(current_focus, [] { return text(""); });
    Component previous_panel = Renderer(previous_focus, [] { return text(""); });
    Component focus_container = Container::Tab(
        {input, current_panel, previous_panel}, &ui_state.focus);

    Component root = Renderer(focus_container, [&] {
        return DrawScreen(screen_state, ui_state, commands, input, get_ui_data());
    });

    root |= CatchEvent([&](Event event) {
        return HandleEvent(event, screen_state, ui_state, commands, on_command,
                           get_ui_data, screen);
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
