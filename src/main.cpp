#include "model.h"
#include "tui.h"

#include <SQLiteCpp/SQLiteCpp.h>

#include <algorithm>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

namespace {

string FormatMovies(const vector<Movie>& movies, const TagCatalog& tags) {
    if (movies.empty()) {
        return "No movies found.";
    }

    ostringstream output;
    for (const Movie& movie : movies) {
        output << "ID: " << movie.id << " | " << movie.title << " | " << movie.genre
               << " | " << movie.year << " | " << fixed << setprecision(1)
               << movie.rating << " | " << (movie.watched ? "watched" : "unwatched")
               << " | Tags: ";
        if (movie.tag_ids.empty()) {
            output << "none";
        }
        for (std::size_t index = 0; index < movie.tag_ids.size(); ++index) {
            if (index > 0) {
                output << ", ";
            }
            output << tags.get(movie.tag_ids[index]).name;
        }
        output << '\n';
    }
    return output.str();
}

void AddRequestedTag(const movie_catalog_ui::CommandRequest& request, TagCatalog& tags,
                     vector<int>& tag_ids) {
    if (!request.new_tag_name.empty()) {
        tag_ids.push_back(tags.add(request.new_tag_name));
    }
}

} // namespace

int main() {
    const bool database_existed = filesystem::exists(database_file_name);

    unique_ptr<SQLite::Database> db;
    try {
        db = make_unique<SQLite::Database>(
            database_file_name, SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        ensure_schema(*db);
    } catch (const exception& error) {
        cerr << "Could not open database: " << error.what() << '\n';
        return 1;
    }

    if (!database_existed) {
        try {
            import_legacy_data(*db);
        } catch (const exception& error) {
            cerr << "Could not import legacy JSON: " << error.what()
                 << " Starting with an empty catalog.\n";
        }
    }

    TagCatalog tags;
    Catalog catalog;
    try {
        tags.load(*db);
        catalog.load(*db, tags);
    } catch (const exception& error) {
        cerr << "Could not load database: " << error.what() << '\n';
        return 1;
    }

    movie_catalog_ui::ScreenState screen;
    const vector<movie_catalog_ui::Command> commands = {
        {"add", "add a movie"}, {"delete", "delete a movie"},
        {"edit", "edit a movie"}, {"filter", "filter by rating"},
        {"help", "show available commands"}, {"list", "show all movies"},
        {"save", "save catalog"}, {"search", "search movies"},
        {"sort", "sort by rating"}, {"stats", "show statistics"},
        {"tag", "filter movies by tag"}, {"tags", "show available tags"},
        {"exit", "save and exit"}, {"?", "show available commands"}
    };

    const auto get_ui_data = [&]() {
        movie_catalog_ui::UiData data;
        for (const Movie& movie : catalog.all()) {
            data.movies.push_back({movie.id, movie.title, movie.genre, movie.year,
                                   movie.rating, movie.watched, movie.tag_ids});
        }
        for (const Tag& tag : tags.all()) {
            data.tags.push_back({tag.id, tag.name});
        }
        return data;
    };

    movie_catalog_ui::RunApplication(screen, commands,
        [&](const movie_catalog_ui::CommandRequest& request,
            movie_catalog_ui::ScreenState& ui) {
            ostringstream output;
            ui.should_exit = false;

            if (request.command == "help" || request.command == "?") {
                output << "Available commands:\n";
                for (const auto& command : commands) {
                    if (command.name != "?") {
                        output << "  " << command.name << "  -  "
                               << command.description << '\n';
                    }
                }
            } else if (request.command == "list") {
                output << FormatMovies(catalog.all(), tags);
            } else if (request.command == "add") {
                Catalog updated_catalog = catalog;
                TagCatalog updated_tags = tags;
                vector<int> tag_ids = request.tag_ids;
                AddRequestedTag(request, updated_tags, tag_ids);

                Movie movie;
                movie.title = request.title;
                movie.genre = request.genre;
                movie.year = request.year;
                movie.rating = request.rating;
                movie.watched = request.watched;
                movie.tag_ids = tag_ids;
                const int id = updated_catalog.add(movie, updated_tags);
                save_all(*db, updated_catalog, updated_tags);
                catalog = std::move(updated_catalog);
                tags = std::move(updated_tags);
                output << "Added movie with ID " << id << ".\n"
                       << FormatMovies({catalog.all().back()}, tags);
            } else if (request.command == "edit") {
                Catalog updated_catalog = catalog;
                TagCatalog updated_tags = tags;
                vector<int> tag_ids = request.tag_ids;
                AddRequestedTag(request, updated_tags, tag_ids);

                Movie movie;
                movie.id = request.movie_id;
                movie.title = request.title;
                movie.genre = request.genre;
                movie.year = request.year;
                movie.rating = request.rating;
                movie.watched = request.watched;
                movie.tag_ids = tag_ids;
                updated_catalog.update(request.movie_id, movie, updated_tags);
                save_all(*db, updated_catalog, updated_tags);
                catalog = std::move(updated_catalog);
                tags = std::move(updated_tags);
                output << "Updated movie " << request.movie_id << ".\n";
            } else if (request.command == "delete") {
                if (!request.confirmed) {
                    throw invalid_argument("Delete was not confirmed.");
                }
                Catalog updated_catalog = catalog;
                updated_catalog.remove(request.movie_id);
                save_all(*db, updated_catalog, tags);
                catalog = std::move(updated_catalog);
                output << "Deleted movie " << request.movie_id << ".";
            } else if (request.command == "search") {
                output << FormatMovies(catalog.search(request.text), tags);
            } else if (request.command == "filter") {
                if (request.rating < 0.0 || request.rating > 10.0) {
                    throw invalid_argument("Minimum rating must be between 0 and 10.");
                }
                output << FormatMovies(catalog.by_rating(request.rating), tags);
            } else if (request.command == "tag") {
                if (!tags.contains(request.tag_id)) {
                    throw invalid_argument("Unknown tag ID.");
                }
                output << FormatMovies(catalog.by_tag(request.tag_id), tags);
            } else if (request.command == "sort") {
                vector<Movie> sorted_movies = catalog.all();
                sort(sorted_movies.begin(), sorted_movies.end(),
                    [](const Movie& left, const Movie& right) {
                        return left.rating > right.rating;
                    });
                output << FormatMovies(sorted_movies, tags);
            } else if (request.command == "tags") {
                if (tags.all().empty()) {
                    output << "No tags available.";
                }
                for (const Tag& tag : tags.all()) {
                    output << tag.id << " | " << tag.name << '\n';
                }
            } else if (request.command == "stats") {
                const vector<Movie>& movies = catalog.all();
                const auto watched_count = count_if(movies.begin(), movies.end(),
                    [](const Movie& movie) { return movie.watched; });
                const double average = movies.empty() ? 0.0 :
                    accumulate(movies.begin(), movies.end(), 0.0,
                        [](double sum, const Movie& movie) { return sum + movie.rating; }) /
                    movies.size();
                output << "Movies: " << movies.size() << "\nAverage rating: "
                       << fixed << setprecision(2) << average
                       << "\nWatched: " << watched_count
                       << "\nUnwatched: " << movies.size() - watched_count;
            } else if (request.command == "save" || request.command == "exit") {
                save_all(*db, catalog, tags);
                output << "Catalog saved.";
                if (request.command == "exit") {
                    ui.should_exit = true;
                }
            }

            ui.current_content = output.str();
        }, get_ui_data);

    return 0;
}
