#include "model.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <stdexcept>

using namespace std;

using nlohmann::json;

void validate(const Movie& movie) {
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

void import_legacy_data(SQLite::Database& db) {
    ifstream catalog_file(legacy_catalog_file_name);
    ifstream tags_file(legacy_tags_file_name);
    if (!catalog_file || !tags_file) {
        throw runtime_error("Legacy catalog.json or tags.json could not be opened.");
    }

    const json movie_data = json::parse(catalog_file);
    const json tag_data = json::parse(tags_file);
    if (!movie_data.is_array() || !tag_data.contains("tags") || !tag_data["tags"].is_array()) {
        throw runtime_error("Legacy JSON files have an unexpected format.");
    }

    vector<Tag> imported_tags;
    for (const json& item : tag_data["tags"]) {
        Tag tag{item.at("id").get<int>(), item.at("name").get<string>()};
        if (tag.id <= 0 || trim(tag.name).empty()) {
            throw runtime_error("Legacy tags must have positive IDs and non-empty names.");
        }
        imported_tags.push_back(std::move(tag));
    }

    vector<Movie> imported_movies;
    for (const json& item : movie_data) {
        Movie movie;
        movie.id = item.at("id").get<int>();
        movie.title = item.at("title").get<string>();
        movie.genre = item.at("genre").get<string>();
        movie.year = item.at("year").get<int>();
        movie.rating = item.at("rating").get<double>();
        movie.watched = item.at("watched").get<bool>();
        movie.tag_ids = item.at("tag_ids").get<vector<int>>();
        validate(movie);
        for (const int tag_id : movie.tag_ids) {
            const bool tag_exists = any_of(imported_tags.begin(), imported_tags.end(),
                [tag_id](const Tag& tag) { return tag.id == tag_id; });
            if (!tag_exists) {
                throw runtime_error("Legacy movie references an unknown tag ID.");
            }
        }
        imported_movies.push_back(std::move(movie));
    }

    SQLite::Transaction transaction(db);
    SQLite::Statement insert_tag(db, "INSERT INTO tags (id, name) VALUES (?, ?);");
    for (const Tag& tag : imported_tags) {
        insert_tag.bind(1, tag.id);
        insert_tag.bind(2, tag.name);
        insert_tag.exec();
        insert_tag.reset();
    }

    SQLite::Statement insert_movie(
        db, "INSERT INTO movies (id, title, genre, year, rating, watched) VALUES (?, ?, ?, ?, ?, ?);");
    SQLite::Statement insert_link(db, "INSERT INTO movie_tags (movie_id, tag_id) VALUES (?, ?);");
    for (const Movie& movie : imported_movies) {
        insert_movie.bind(1, movie.id);
        insert_movie.bind(2, movie.title);
        insert_movie.bind(3, movie.genre);
        insert_movie.bind(4, movie.year);
        insert_movie.bind(5, movie.rating);
        insert_movie.bind(6, movie.watched ? 1 : 0);
        insert_movie.exec();
        insert_movie.reset();

        for (const int tag_id : movie.tag_ids) {
            insert_link.bind(1, movie.id);
            insert_link.bind(2, tag_id);
            insert_link.exec();
            insert_link.reset();
        }
    }
    transaction.commit();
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
