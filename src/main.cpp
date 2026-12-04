#include "model.h"
#include "utils.h"
#include "tui.h"

#include <SQLiteCpp/SQLiteCpp.h>

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <sstream>
#include <iomanip>

using namespace std;


int read_int(const string& prompt) {
    int value{};
    while (true) {
        cout << prompt;
        if (cin >> value) {
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            return value;
        }
        cout << "Invalid number. Try again.\n";
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
    }
}

double read_double(const string& prompt) {
    double value{};
    while (true) {
        cout << prompt;
        if (cin >> value) {
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            return value;
        }
        cout << "Invalid number. Try again.\n";
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
    }
}

string read_text(const string& prompt) {
    string value;
    cout << prompt;
    getline(cin, value);
    return value;
}

bool read_bool(const string& prompt) {
    while (true) {
        const string value = toLowerCase(read_text(prompt + " (y/n): "));
        if (value == "y" || value == "yes") return true;
        if (value == "n" || value == "no") return false;
        cout << "Please enter y or n.\n";
    }
}

vector<int> read_tag_ids(TagCatalog& tags) {
    cout << "\nAvailable tags:\n";
    for (const Tag& tag : tags.all()) {
        cout << "  " << tag.id << ". " << tag.name << '\n';
    }

    vector<int> selected;
    const string raw_ids = read_text("Tag IDs separated by spaces (0 for none): ");
    stringstream input(raw_ids);
    int tag_id{};
    while (input >> tag_id) {
        if (tag_id == 0) break;
        if (!tags.contains(tag_id)) {
            throw invalid_argument("Unknown tag ID: " + to_string(tag_id));
        }
        if (find(selected.begin(), selected.end(), tag_id) == selected.end()) {
            selected.push_back(tag_id);
        }
    }

    while (read_bool("Create a new tag")) {
        const int new_id = tags.add(read_text("New tag name: "));
        selected.push_back(new_id);
        cout << "Tag created with ID " << new_id << ".\n";
    }
    return selected;
}

Movie read_movie(TagCatalog& tags, int id = 0) {
    Movie movie;
    movie.id = id;
    movie.title = read_text("Title: ");
    movie.genre = read_text("Genre: ");
    movie.year = read_int("Year: ");
    movie.rating = read_double("Rating (0-10): ");
    movie.watched = read_bool("Watched");
    movie.tag_ids = read_tag_ids(tags);
    return movie;
}

void print_movies(const vector<Movie>& movies, const TagCatalog& tags) {
    if (movies.empty()) {
        cout << "No movies found.\n";
        return;
    }
    cout << left << setw(5) << "ID" << setw(28) << "Title"
              << setw(16) << "Genre" << setw(8) << "Year"
              << setw(8) << "Rating" << setw(10) << "Watched" << "Tags\n";
    cout << string(75, '-') << '\n';
    for (const Movie& movie : movies) {
        cout << left << setw(5) << movie.id
                  << setw(28) << movie.title.substr(0, 26)
                  << setw(16) << movie.genre.substr(0, 14)
                  << setw(8) << movie.year
                  << setw(8) << fixed << setprecision(1) << movie.rating
                  << setw(10) << (movie.watched ? "yes" : "no");
        for (const int tag_id : movie.tag_ids) {
            cout << tags.get(tag_id).name << ' ';
        }
        cout << '\n';
    }
}

void print_statistics(const Catalog& catalog) {
    const auto& movies = catalog.all();
    if (movies.empty()) {
        cout << "The catalog is empty.\n";
        return;
    }
    double total_rating = 0.0;
    int watched = 0;
    for (const Movie& movie : movies) {
        total_rating += movie.rating;
        watched += movie.watched ? 1 : 0;
    }
    cout << "Movies: " << movies.size() << '\n'
              << "Average rating: " << fixed << setprecision(2)
              << total_rating / movies.size() << '\n'
              << "Watched: " << watched << '\n'
              << "Unwatched: " << movies.size() - watched << '\n';
}

int main() {
    const bool database_existed = filesystem::exists(database_file_name);

    unique_ptr<SQLite::Database> db;
    try {
        db = make_unique<SQLite::Database>(
            database_file_name, SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        ensure_schema(*db);
    } catch (const exception& error) {
        cout << "Could not open database: " << error.what() << '\n';
        return 1;
    }

    if (!database_existed) {
        // try {
        //     import_legacy_data(*db);
        //     cout << "Imported legacy JSON data into " << database_file_name << ".\n";
        // } catch (const exception& error) {
        //     cout << "Could not import legacy JSON: " << error.what() << '\n'
        //               << "Starting with an empty catalog.\n";
        // }
    }

    TagCatalog tags;
    Catalog catalog;
    try {
        tags.load(*db);
        catalog.load(*db, tags);
    } catch (const exception& error) {
        cout << "Could not load database: " << error.what() << '\n';
        return 1;
    }

    movie_catalog_ui::ScreenState ui;
    const vector<movie_catalog_ui::Command> commands = {
        {"add", "add a movie"}, {"delete", "delete a movie"},
        {"edit", "edit a movie"}, {"filter", "filter by rating"},
        {"help", "show available commands"}, {"list", "show all movies"},
        {"save", "save catalog"}, {"search", "search movies"},
        {"sort", "sort by rating"}, {"stats", "show statistics"},
        {"tag", "filter movies by tag"}, {"tags", "show available tags"},
        {"exit", "save and exit"}, {"?", "show available commands"}
    };

    movie_catalog_ui::RunApplication(ui, commands,
        [&](const string& command, movie_catalog_ui::ScreenState& screen) {
            try {
                ostringstream output;
                if (command == "help" || command == "?") {
                    output << "Available commands:\n";
                    for (const auto& item : commands) {
                        if (item.name != "?") output << "  " << item.name << "  -  " << item.description << '\n';
                    }
                } else if (command == "list") {
                    if (catalog.all().empty()) output << "No movies in catalog.";
                    for (const Movie& movie : catalog.all()) {
                        output << movie.id << " | " << movie.title << " | " << movie.genre
                               << " | " << movie.year << " | " << fixed << setprecision(1)
                               << movie.rating << " | " << (movie.watched ? "watched" : "unwatched") << " | ";
                        for (const int tag_id : movie.tag_ids) output << tags.get(tag_id).name << ' ';
                        output << '\n';
                    }
                } else if (command == "tags") {
                    for (const Tag& tag : tags.all()) output << tag.id << " | " << tag.name << '\n';
                    if (tags.all().empty()) output << "No tags available.";
                } else if (command == "stats") {
                    const auto& movies = catalog.all();
                    const double average = movies.empty() ? 0.0 :
                        accumulate(movies.begin(), movies.end(), 0.0,
                            [](double total, const Movie& movie) { return total + movie.rating; }) / movies.size();
                    output << "Movies: " << movies.size() << "\nAverage rating: " << fixed
                           << setprecision(2) << average;
                } else if (command == "save" || command == "exit") {
                    save_all(*db, catalog, tags);
                    output << "Catalog saved.";
                } else {
                    output << "The '" << command << "' command is selected. Its data-entry form is not wired to the TUI yet.";
                }
                screen.current_content = output.str();
                if (command == "exit") screen.status = "Catalog saved. Close the window with Ctrl+C.";
            } catch (const SQLite::Exception& error) {
                throw runtime_error(string("Database error: ") + error.what());
            }
        });
    save_all(*db, catalog, tags);
    return 0;
}
