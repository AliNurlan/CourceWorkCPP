#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>
#include <SQLiteCpp/SQLiteCpp.h>


#include <algorithm>
#include <cctype>
#include <string>

using namespace ftxui;
using namespace std;

struct Tag {
    int id{};
    string name;
};

SQLite::Database db("test.db3", SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);

void saveTestData(SQLite::Database& db, const Tag& s) {
    // Если запись с таким name уже есть, обновим координаты и энергию
    SQLite::Statement stmt(db, R"(
        INSERT INTO test (name)
        VALUES (?)
        ON CONFLICT(name) DO UPDATE SET
    )");

    stmt.bind(1, s.name);

    stmt.exec(); // Выполняем INSERT / UPDATE
}

std::string lower_copy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return value;
}

int main() {
    try
    {
        /* code */
        // SQLite::Database db("test.db3", SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        
            db.exec(R"(
                CREATE TABLE IF NOT EXISTS test (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    name TEXT NOT NULL UNIQUE
                )
            )");
    }
    catch(const SQLite::Exception& e)
    {
        //code
        return 0;
    }
    


    auto screen = ScreenInteractive::Fullscreen();
    std::string command;

    auto input = Input(&command, "Type a command");
    auto exit_loop = screen.ExitLoopClosure();

    // FTXUI normally exits on Ctrl+C before a component can handle the event.
    // Disable that default so the exit path is explicit and visible here.
    screen.ForceHandleCtrlC(false);
    Tag smth = {0, "HI!"};

    auto content = Renderer(input, [&] {
        const bool exit_typed = lower_copy(command) == "exit";

        return vbox({
            text("Movie Catalog TUI test") | bold | center,
            separator(),
            text("This window stays open until you type exit and press Enter."),
            text("You can also press Ctrl+C to stop the application."),
            separator(),
            hbox({text("Command: "), input->Render()}) | border,
            separator(),
            text(exit_typed ? "Press Enter to exit." : "Waiting for a command...") |
                color(exit_typed ? Color::Green : Color::GrayDark),
            separator(),
            hbox({
                text("one") | border,
                text("two") | border | flex,
                text("three") | border | flex,
            }),
            gauge(0.25) | color(Color::Red),
            gauge(0.50) | color(Color::White),
            gauge(0.75) | color(Color::Blue),
        }) | border;
    });

    auto application = CatchEvent(content, [&](const Event& event) {
        if (event == Event::CtrlC) {
            exit_loop();
            return true;
        }

        if (event == Event::Return && lower_copy(command) == "exit") {
            exit_loop();
            return true;
        }
        
        if (event == Event::Return && lower_copy(command) == "save") {
            saveTestData(db, smth);
            return true;
        }

        return false;
    });

    screen.Loop(application);
    return 0;
}
