#include <nlohmann/json.hpp>
#include <SQLiteCpp/SQLiteCpp.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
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

using json = nlohmann::json;
using namespace std;

constexpr const char* database_file_name = "catalog.db";
constexpr const char* legacy_catalog_file_name = "catalog.json";
constexpr const char* legacy_tags_file_name = "tags.json";

//# Block of string functions
string trim(string text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

string lower(string text) {
    transform(text.begin(), text.end(), text.begin(),
        [](unsigned char character) { return static_cast<char>(tolower(character)); });
    return text;
}
//End of the block

struct Tag {
    int id{};
    string name;
};

void to_json(json& value, const Tag& tag) {
    value = json{{"id", tag.id}, {"name", tag.name}};
}

void from_json(const json& value, Tag& tag) {
    value.at("id").get_to(tag.id);
    value.at("name").get_to(tag.name);
}

struct Movie {
    int id{};
    string title;
    string genre;
    int year{};
    double rating{};
    bool watched{};
    vector<int> tag_ids;
};

void to_json(json& value, const Movie& movie) {
    value = json{
        {"id", movie.id},
        {"title", movie.title},
        {"genre", movie.genre},
        {"year", movie.year},
        {"rating", movie.rating},
        {"watched", movie.watched},
        {"tag_ids", movie.tag_ids}
    };
}

void from_json(const json& value, Movie& movie) {
    value.at("id").get_to(movie.id);
    value.at("title").get_to(movie.title);
    value.at("genre").get_to(movie.genre);
    value.at("year").get_to(movie.year);
    value.at("rating").get_to(movie.rating);
    value.at("watched").get_to(movie.watched);
    movie.tag_ids = value.value("tag_ids", vector<int>{});
}

void validate(const Movie& movie) {
    if (movie.id <= 0) {
        throw invalid_argument("ID must be a positive number.");
    }
    if (movie.title.empty()) {
        throw invalid_argument("Title cannot be empty.");
    }
    if (movie.genre.empty()) {
        throw invalid_argument("Genre cannot be empty.");
    }
    if (movie.year < 1888 || movie.year > 2100) {
        throw invalid_argument("Year must be between 1888 and 2100.");
    }
    if (movie.rating < 0.0 || movie.rating > 10.0) {
        throw invalid_argument("Rating must be between 0 and 10.");
    }
}

void ensure_schema(SQLite::Database& db) {
    db.exec("PRAGMA foreign_keys = ON;");
    db.exec(R"sql(
        CREATE TABLE IF NOT EXISTS tags (
            id   INTEGER PRIMARY KEY,
            name TEXT NOT NULL UNIQUE COLLATE NOCASE
        );
    )sql");
    db.exec(R"sql(
        CREATE TABLE IF NOT EXISTS movies (
            id      INTEGER PRIMARY KEY AUTOINCREMENT,
            title   TEXT NOT NULL,
            genre   TEXT NOT NULL,
            year    INTEGER NOT NULL CHECK (year BETWEEN 1888 AND 2100),
            rating  REAL NOT NULL CHECK (rating BETWEEN 0 AND 10),
            watched INTEGER NOT NULL CHECK (watched IN (0, 1))
        );
    )sql");
    db.exec(R"sql(
        CREATE TABLE IF NOT EXISTS movie_tags (
            movie_id INTEGER NOT NULL REFERENCES movies(id) ON DELETE CASCADE,
            tag_id   INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE,
            PRIMARY KEY (movie_id, tag_id)
        );
    )sql");
    db.exec("PRAGMA user_version = 1;");
}

class TagCatalog {
public:
    void load(SQLite::Database& db) {
        SQLite::Statement query(db, "SELECT id, name FROM tags ORDER BY id;");
        vector<Tag> loaded;
        while (query.executeStep()) {
            loaded.push_back({query.getColumn(0).getInt(),
                              query.getColumn(1).getString()});
        }
        tags_ = move(loaded);
    }

    void load_json(const string& file_name) {
        ifstream input(file_name);
        if (!input) {
            throw runtime_error("Cannot open file: " + file_name);
        }

        json data;
        input >> data;
        if (!data.is_object() || !data.contains("tags") || !data.at("tags").is_array()) {
            throw runtime_error("Tags JSON must contain a 'tags' array.");
        }

        vector<Tag> loaded = data.at("tags").get<vector<Tag>>();
        unordered_set<int> ids;
        unordered_set<string> names;
        for (const Tag& tag : loaded) {
            if (tag.id <= 0 || trim(tag.name).empty()) {
                throw runtime_error("Every tag must have a positive ID and a non-empty name.");
            }
            if (!ids.insert(tag.id).second || !names.insert(lower(trim(tag.name))).second) {
                throw runtime_error("Tags must have unique IDs and names.");
            }
        }
        tags_ = move(loaded);
    }

    const vector<Tag>& all() const { return tags_; }

    bool contains(int id) const {
        return any_of(tags_.begin(), tags_.end(),
            [id](const Tag& tag) { return tag.id == id; });
    }

    const Tag& get(int id) const {
        const auto found = find_if(tags_.begin(), tags_.end(),
            [id](const Tag& tag) { return tag.id == id; });
        if (found == tags_.end()) {
            throw invalid_argument("Tag with this ID was not found.");
        }
        return *found;
    }

    int add(string name) {
        name = trim(move(name));
        if (name.empty()) {
            throw invalid_argument("Tag name cannot be empty.");
        }
        const string normalized = lower(name);
        if (any_of(tags_.begin(), tags_.end(), [&normalized](const Tag& tag) {
                return lower(tag.name) == normalized;
            })) {
            throw invalid_argument("A tag with this name already exists.");
        }

        const int next_id = tags_.empty()
            ? 1
            : max_element(tags_.begin(), tags_.end(),
                [](const Tag& left, const Tag& right) { return left.id < right.id; })->id + 1;
        tags_.push_back({next_id, move(name)});
        return next_id;
    }

private:
    vector<Tag> tags_;
};

void validate_tag_ids(const Movie& movie, const TagCatalog& tags) {
    unordered_set<int> unique_ids;
    for (const int tag_id : movie.tag_ids) {
        if (!tags.contains(tag_id)) {
            throw invalid_argument("Movie references an unknown tag ID: " + to_string(tag_id));
        }
        if (!unique_ids.insert(tag_id).second) {
            throw invalid_argument("A movie cannot contain the same tag twice.");
        }
    }
}

class Catalog {
public:
    void load(SQLite::Database& db, const TagCatalog& tags) {
        unordered_map<int, vector<int>> tags_by_movie;

        SQLite::Statement tag_query(
            db, "SELECT movie_id, tag_id FROM movie_tags ORDER BY movie_id, tag_id;");
        while (tag_query.executeStep()) {
            tags_by_movie[tag_query.getColumn(0).getInt()].push_back(
                tag_query.getColumn(1).getInt());
        }

        SQLite::Statement movie_query(
            db, "SELECT id, title, genre, year, rating, watched FROM movies ORDER BY id;");
        vector<Movie> loaded;
        while (movie_query.executeStep()) {
            Movie movie;
            movie.id = movie_query.getColumn(0).getInt();
            movie.title = movie_query.getColumn(1).getString();
            movie.genre = movie_query.getColumn(2).getString();
            movie.year = movie_query.getColumn(3).getInt();
            movie.rating = movie_query.getColumn(4).getDouble();
            movie.watched = movie_query.getColumn(5).getInt() != 0;
            movie.tag_ids = tags_by_movie[movie.id];
            validate(movie);
            validate_tag_ids(movie, tags);
            loaded.push_back(move(movie));
        }

        SQLite::Statement sequence_query(
            db, "SELECT COALESCE((SELECT seq FROM sqlite_sequence WHERE name = 'movies'), 0) + 1;");
        next_id_ = sequence_query.executeStep()
            ? sequence_query.getColumn(0).getInt()
            : 1;

        movies_ = move(loaded);
    }

    void load_json(const string& file_name, const TagCatalog& tags) {
        ifstream input(file_name);
        if (!input) {
            throw runtime_error("Cannot open file: " + file_name);
        }

        json data;
        input >> data;
        if (!data.is_array()) {
            throw runtime_error("Catalog JSON must contain an array of movies.");
        }

        vector<Movie> loaded = data.get<vector<Movie>>();
        for (const Movie& movie : loaded) {
            validate(movie);
            validate_tag_ids(movie, tags);
        }

        for (size_t index = 0; index < loaded.size(); ++index) {
            for (size_t other = index + 1; other < loaded.size(); ++other) {
                if (loaded[index].id == loaded[other].id) {
                    throw runtime_error("Duplicate movie ID: " + to_string(loaded[index].id));
                }
            }
        }
        movies_ = move(loaded);
    }

    const vector<Movie>& all() const { return movies_; }

    bool contains_id(int id) const {
        return any_of(movies_.begin(), movies_.end(),
            [id](const Movie& movie) { return movie.id == id; });
    }

    int add(Movie movie, const TagCatalog& tags) {
        movie.id = next_id_;
        validate(movie);
        validate_tag_ids(movie, tags);
        if (contains_id(movie.id)) {
            throw invalid_argument("A movie with this ID already exists.");
        }
        movies_.push_back(move(movie));
        ++next_id_;
        return movies_.back().id;
    }

    void update(int id, Movie replacement, const TagCatalog& tags) {
        validate(replacement);
        validate_tag_ids(replacement, tags);
        auto found = find(id);
        if (replacement.id != id && contains_id(replacement.id)) {
            throw invalid_argument("A movie with the new ID already exists.");
        }
        replacement.id = id;
        *found = move(replacement);
    }

    void remove(int id) {
        auto found = find(id);
        movies_.erase(found);
    }

    vector<Movie> search(const string& query) const {
        const string needle = lower(query);
        vector<Movie> result;
        for (const Movie& movie : movies_) {
            if (lower(movie.title).find(needle) != string::npos ||
                lower(movie.genre).find(needle) != string::npos) {
                result.push_back(movie);
            }
        }
        return result;
    }

    vector<Movie> by_rating(double minimum) const {
        vector<Movie> result;
        copy_if(movies_.begin(), movies_.end(), back_inserter(result),
            [minimum](const Movie& movie) { return movie.rating >= minimum; });
        return result;
    }

    vector<Movie> by_tag(int tag_id) const {
        vector<Movie> result;
        copy_if(movies_.begin(), movies_.end(), back_inserter(result),
            [tag_id](const Movie& movie) {
                return std::find(movie.tag_ids.begin(), movie.tag_ids.end(), tag_id) != movie.tag_ids.end();
            });
        return result;
    }

    vector<Movie>::iterator find(int id) {
        auto found = find_if(movies_.begin(), movies_.end(),
            [id](const Movie& movie) { return movie.id == id; });
        if (found == movies_.end()) {
            throw invalid_argument("Movie with this ID was not found.");
        }
        return found;
    }

private:
    vector<Movie> movies_;
    int next_id_{1};
};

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
        const string value = lower(read_text(prompt + " (y/n): "));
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

void save_all(SQLite::Database& db, const Catalog& catalog, const TagCatalog& tags) {
    SQLite::Transaction transaction(db);

    db.exec("DELETE FROM movie_tags;");
    db.exec("DELETE FROM movies;");
    db.exec("DELETE FROM tags;");

    {
        SQLite::Statement insert_tag(db, "INSERT INTO tags (id, name) VALUES (?, ?);");
        for (const Tag& tag : tags.all()) {
            insert_tag.bind(1, tag.id);
            insert_tag.bind(2, tag.name);
            insert_tag.exec();
            insert_tag.reset();
        }
    }

    {
        SQLite::Statement insert_movie(
            db, "INSERT INTO movies (id, title, genre, year, rating, watched) VALUES (?, ?, ?, ?, ?, ?);");
        for (const Movie& movie : catalog.all()) {
            insert_movie.bind(1, movie.id);
            insert_movie.bind(2, movie.title);
            insert_movie.bind(3, movie.genre);
            insert_movie.bind(4, movie.year);
            insert_movie.bind(5, movie.rating);
            insert_movie.bind(6, movie.watched ? 1 : 0);
            insert_movie.exec();
            insert_movie.reset();
        }
    }

    {
        SQLite::Statement insert_link(
            db, "INSERT INTO movie_tags (movie_id, tag_id) VALUES (?, ?);");
        for (const Movie& movie : catalog.all()) {
            for (const int tag_id : movie.tag_ids) {
                insert_link.bind(1, movie.id);
                insert_link.bind(2, tag_id);
                insert_link.exec();
                insert_link.reset();
            }
        }
    }

    transaction.commit();
}

void import_legacy_data(SQLite::Database& db) {
    TagCatalog tags;
    tags.load_json(legacy_tags_file_name);

    Catalog catalog;
    catalog.load_json(legacy_catalog_file_name, tags);

    save_all(db, catalog, tags);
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
        try {
            import_legacy_data(*db);
            cout << "Imported legacy JSON data into " << database_file_name << ".\n";
        } catch (const exception& error) {
            cout << "Could not import legacy JSON: " << error.what() << '\n'
                      << "Starting with an empty catalog.\n";
        }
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
        } catch (const json::exception& error) {
            cout << "JSON error: " << error.what() << '\n';
        } catch (const exception& error) {
            cout << "Error: " << error.what() << '\n';
        }
    }
}
