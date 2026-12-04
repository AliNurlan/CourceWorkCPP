#include "model.h"
#include "utils.h"

#include <SQLiteCpp/SQLiteCpp.h>

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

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

void print_menu() {
    cout << "\n=== Movie Catalog ===\n"
              << "1. Show all movies\n2. Add movie\n3. Edit movie\n"
              << "4. Delete movie\n5. Search by title or genre\n"
              << "6. Filter by minimum rating\n7. Sort by rating\n"
              << "8. Statistics\n9. Show tags\n10. Add tag\n"
              << "11. Filter by tag\n12. Save\n0. Exit\n";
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

    while (true) {
        print_menu();
        const int choice = read_int("Choose an action: ");
        try {
            if (choice == 0) {
                save_all(*db, catalog, tags);
                cout << "Changes saved. Goodbye!\n";
                return 0;
            }
            if (choice == 1) {
                print_movies(catalog.all(), tags);
            } else if (choice == 2) {
                const int id = catalog.add(read_movie(tags), tags);
                save_all(*db, catalog, tags);
                cout << "Movie added with ID " << id << ".\n";
            } else if (choice == 3) {
                const int id = read_int("ID to edit: ");
                catalog.update(id, read_movie(tags, id), tags);
                save_all(*db, catalog, tags);
                cout << "Movie updated.\n";
            } else if (choice == 4) {
                catalog.remove(read_int("ID to delete: "));
                save_all(*db, catalog, tags);
                cout << "Movie deleted.\n";
            } else if (choice == 5) {
                print_movies(catalog.search(read_text("Search text: ")), tags);
            } else if (choice == 6) {
                print_movies(catalog.by_rating(read_double("Minimum rating: ")), tags);
            } else if (choice == 7) {
                auto sorted = catalog.all();
                sort(sorted.begin(), sorted.end(),
                    [](const Movie& left, const Movie& right) { return left.rating > right.rating; });
                print_movies(sorted, tags);
            } else if (choice == 8) {
                print_statistics(catalog);
            } else if (choice == 9) {
                cout << "\nTags:\n";
                for (const Tag& tag : tags.all()) {
                    cout << tag.id << ". " << tag.name << '\n';
                }
            } else if (choice == 10) {
                const int id = tags.add(read_text("New tag name: "));
                save_all(*db, catalog, tags);
                cout << "Tag added with ID " << id << ".\n";
            } else if (choice == 11) {
                cout << "\nTags:\n";
                for (const Tag& tag : tags.all()) {
                    cout << tag.id << ". " << tag.name << '\n';
                }
                const int tag_id = read_int("Tag ID: ");
                if (!tags.contains(tag_id)) {
                    throw invalid_argument("Unknown tag ID.");
                }
                print_movies(catalog.by_tag(tag_id), tags);
            } else if (choice == 12) {
                save_all(*db, catalog, tags);
                cout << "Catalog and tags saved.\n";
            } else {
                cout << "Unknown menu option.\n";
            }
        } catch (const SQLite::Exception& error) {
            cout << "Database error: " << error.what() << '\n';
        } catch (const exception& error) {
            cout << "Error: " << error.what() << '\n';
        }
    }
}
