#pragma once

#include "utils.h"

#include <SQLiteCpp/SQLiteCpp.h>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

inline constexpr const char* database_file_name = "catalog.db";
inline constexpr const char* legacy_catalog_file_name = "catalog.json";
inline constexpr const char* legacy_tags_file_name = "tags.json";

struct Tag {
    int id{};
    std::string name;
};

struct Movie {
    int id{};
    std::string title;
    std::string genre;
    int year{};
    double rating{};
    bool watched{};
    std::vector<int> tag_ids;
};

void validate(const Movie& movie);

class TagCatalog {
public:
    void load(SQLite::Database& db) {
        SQLite::Statement query(db, "SELECT id, name FROM tags ORDER BY id;");
        std::vector<Tag> loaded;
        while (query.executeStep()) {
            loaded.push_back({query.getColumn(0).getInt(),
                              query.getColumn(1).getString()});
        }
        tags_ = std::move(loaded);
    }

    const std::vector<Tag>& all() const { return tags_; }

    bool contains(int id) const {
        return std::any_of(tags_.begin(), tags_.end(),
            [id](const Tag& tag) { return tag.id == id; });
    }

    const Tag& get(int id) const {
        const auto found = std::find_if(tags_.begin(), tags_.end(),
            [id](const Tag& tag) { return tag.id == id; });
        if (found == tags_.end()) {
            throw std::invalid_argument("Tag with this ID was not found.");
        }
        return *found;
    }

    int add(std::string name) {
        name = trim(std::move(name));
        if (name.empty()) {
            throw std::invalid_argument("Tag name cannot be empty.");
        }
        const std::string normalized = toLowerCase(name);
        if (std::any_of(tags_.begin(), tags_.end(), [&normalized](const Tag& tag) {
                return toLowerCase(tag.name) == normalized;
            })) {
            throw std::invalid_argument("A tag with this name already exists.");
        }

        const int next_id = tags_.empty()
            ? 1
            : std::max_element(tags_.begin(), tags_.end(),
                [](const Tag& left, const Tag& right) { return left.id < right.id; })->id + 1;
        tags_.push_back({next_id, std::move(name)});
        return next_id;
    }

private:
    std::vector<Tag> tags_;
};

inline void validate_tag_ids(const Movie& movie, const TagCatalog& tags) {
    std::unordered_set<int> unique_ids;
    for (const int tag_id : movie.tag_ids) {
        if (!tags.contains(tag_id)) {
            throw std::invalid_argument("Movie references an unknown tag ID: " + std::to_string(tag_id));
        }
        if (!unique_ids.insert(tag_id).second) {
            throw std::invalid_argument("A movie cannot contain the same tag twice.");
        }
    }
}

class Catalog {
public:
    void load(SQLite::Database& db, const TagCatalog& tags) {
        std::unordered_map<int, std::vector<int>> tags_by_movie;

        SQLite::Statement tag_query(
            db, "SELECT movie_id, tag_id FROM movie_tags ORDER BY movie_id, tag_id;");
        while (tag_query.executeStep()) {
            tags_by_movie[tag_query.getColumn(0).getInt()].push_back(
                tag_query.getColumn(1).getInt());
        }

        SQLite::Statement movie_query(
            db, "SELECT id, title, genre, year, rating, watched FROM movies ORDER BY id;");
        std::vector<Movie> loaded;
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
            loaded.push_back(std::move(movie));
        }

        SQLite::Statement sequence_query(
            db, "SELECT COALESCE((SELECT seq FROM sqlite_sequence WHERE name = 'movies'), 0) + 1;");
        next_id_ = sequence_query.executeStep()
            ? sequence_query.getColumn(0).getInt()
            : 1;

        movies_ = std::move(loaded);
    }

    const std::vector<Movie>& all() const { return movies_; }

    bool contains_id(int id) const {
        return std::any_of(movies_.begin(), movies_.end(),
            [id](const Movie& movie) { return movie.id == id; });
    }

    int add(Movie movie, const TagCatalog& tags) {
        movie.id = next_id_;
        validate(movie);
        validate_tag_ids(movie, tags);
        if (contains_id(movie.id)) {
            throw std::invalid_argument("A movie with this ID already exists.");
        }
        movies_.push_back(std::move(movie));
        ++next_id_;
        return movies_.back().id;
    }

    void update(int id, Movie replacement, const TagCatalog& tags) {
        validate(replacement);
        validate_tag_ids(replacement, tags);
        auto found = find(id);
        if (replacement.id != id && contains_id(replacement.id)) {
            throw std::invalid_argument("A movie with the new ID already exists.");
        }
        replacement.id = id;
        *found = std::move(replacement);
    }

    void remove(int id) {
        auto found = find(id);
        movies_.erase(found);
    }

    std::vector<Movie> search(const std::string& query) const {
        const std::string needle = toLowerCase(query);
        std::vector<Movie> result;
        for (const Movie& movie : movies_) {
            if (toLowerCase(movie.title).find(needle) != std::string::npos ||
                toLowerCase(movie.genre).find(needle) != std::string::npos) {
                result.push_back(movie);
            }
        }
        return result;
    }

    std::vector<Movie> by_rating(double minimum) const {
        std::vector<Movie> result;
        std::copy_if(movies_.begin(), movies_.end(), std::back_inserter(result),
            [minimum](const Movie& movie) { return movie.rating >= minimum; });
        return result;
    }

    std::vector<Movie> by_tag(int tag_id) const {
        std::vector<Movie> result;
        std::copy_if(movies_.begin(), movies_.end(), std::back_inserter(result),
            [tag_id](const Movie& movie) {
                return std::find(movie.tag_ids.begin(), movie.tag_ids.end(), tag_id) != movie.tag_ids.end();
            });
        return result;
    }

    std::vector<Movie>::iterator find(int id) {
        auto found = std::find_if(movies_.begin(), movies_.end(),
            [id](const Movie& movie) { return movie.id == id; });
        if (found == movies_.end()) {
            throw std::invalid_argument("Movie with this ID was not found.");
        }
        return found;
    }

private:
    std::vector<Movie> movies_;
    int next_id_{1};
};

void ensure_schema(SQLite::Database& db);
void import_legacy_data(SQLite::Database& db);
void save_all(SQLite::Database& db, const Catalog& catalog, const TagCatalog& tags);
