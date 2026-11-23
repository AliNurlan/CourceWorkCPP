#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

using json = nlohmann::json;

std::string trim(std::string text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
        [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return text;
}

struct Tag {
    int id{};
    std::string name;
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
    std::string title;
    std::string genre;
    int year{};
    double rating{};
    bool watched{};
    std::vector<int> tag_ids;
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
    movie.tag_ids = value.value("tag_ids", std::vector<int>{});
}

void validate(const Movie& movie) {
    if (movie.id <= 0) {
        throw std::invalid_argument("ID must be a positive number.");
    }
    if (movie.title.empty()) {
        throw std::invalid_argument("Title cannot be empty.");
    }
    if (movie.genre.empty()) {
        throw std::invalid_argument("Genre cannot be empty.");
    }
    if (movie.year < 1888 || movie.year > 2100) {
        throw std::invalid_argument("Year must be between 1888 and 2100.");
    }
    if (movie.rating < 0.0 || movie.rating > 10.0) {
        throw std::invalid_argument("Rating must be between 0 and 10.");
    }
}

class TagCatalog {
public:
    void load(const std::string& file_name) {
        std::ifstream input(file_name);
        if (!input) {
            throw std::runtime_error("Cannot open file: " + file_name);
        }

        json data;
        input >> data;
        if (!data.is_object() || !data.contains("tags") || !data.at("tags").is_array()) {
            throw std::runtime_error("Tags JSON must contain a 'tags' array.");
        }

        std::vector<Tag> loaded = data.at("tags").get<std::vector<Tag>>();
        std::unordered_set<int> ids;
        std::unordered_set<std::string> names;
        for (const Tag& tag : loaded) {
            if (tag.id <= 0 || trim(tag.name).empty()) {
                throw std::runtime_error("Every tag must have a positive ID and a non-empty name.");
            }
            if (!ids.insert(tag.id).second || !names.insert(lower(trim(tag.name))).second) {
                throw std::runtime_error("Tags must have unique IDs and names.");
            }
        }
        tags_ = std::move(loaded);
    }

    void save(const std::string& file_name) const {
        std::ofstream output(file_name);
        if (!output) {
            throw std::runtime_error("Cannot write file: " + file_name);
        }
        output << json{{"tags", tags_}}.dump(4) << '\n';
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
        const std::string normalized = lower(name);
        if (std::any_of(tags_.begin(), tags_.end(), [&normalized](const Tag& tag) {
                return lower(tag.name) == normalized;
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

void validate_tag_ids(const Movie& movie, const TagCatalog& tags) {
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
    void load(const std::string& file_name, const TagCatalog& tags) {
        std::ifstream input(file_name);
        if (!input) {
            throw std::runtime_error("Cannot open file: " + file_name);
        }

        json data;
        input >> data;
        if (!data.is_array()) {
            throw std::runtime_error("Catalog JSON must contain an array of movies.");
        }

        std::vector<Movie> loaded = data.get<std::vector<Movie>>();
        for (const Movie& movie : loaded) {
            validate(movie);
            validate_tag_ids(movie, tags);
        }

        for (std::size_t index = 0; index < loaded.size(); ++index) {
            for (std::size_t other = index + 1; other < loaded.size(); ++other) {
                if (loaded[index].id == loaded[other].id) {
                    throw std::runtime_error("Duplicate movie ID: " + std::to_string(loaded[index].id));
                }
            }
        }
        movies_ = std::move(loaded);
    }

    void save(const std::string& file_name) const {
        std::ofstream output(file_name);
        if (!output) {
            throw std::runtime_error("Cannot write file: " + file_name);
        }
        output << json(movies_).dump(4) << '\n';
    }

    const std::vector<Movie>& all() const { return movies_; }

    bool contains_id(int id) const {
        return std::any_of(movies_.begin(), movies_.end(),
            [id](const Movie& movie) { return movie.id == id; });
    }

    void add(Movie movie, const TagCatalog& tags) {
        validate(movie);
        validate_tag_ids(movie, tags);
        if (contains_id(movie.id)) {
            throw std::invalid_argument("A movie with this ID already exists.");
        }
        movies_.push_back(std::move(movie));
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
        const std::string needle = lower(query);
        std::vector<Movie> result;
        for (const Movie& movie : movies_) {
            if (lower(movie.title).find(needle) != std::string::npos ||
                lower(movie.genre).find(needle) != std::string::npos) {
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
};

int read_int(const std::string& prompt) {
    int value{};
    while (true) {
        std::cout << prompt;
        if (std::cin >> value) {
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            return value;
        }
        std::cout << "Invalid number. Try again.\n";
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    }
}

double read_double(const std::string& prompt) {
    double value{};
    while (true) {
        std::cout << prompt;
        if (std::cin >> value) {
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            return value;
        }
        std::cout << "Invalid number. Try again.\n";
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    }
}

std::string read_text(const std::string& prompt) {
    std::string value;
    std::cout << prompt;
    std::getline(std::cin, value);
    return value;
}

bool read_bool(const std::string& prompt) {
    while (true) {
        const std::string value = lower(read_text(prompt + " (y/n): "));
        if (value == "y" || value == "yes") return true;
        if (value == "n" || value == "no") return false;
        std::cout << "Please enter y or n.\n";
    }
}

Movie read_movie(int id = 0) {
    Movie movie;
    movie.id = id == 0 ? read_int("ID: ") : id;
    movie.title = read_text("Title: ");
    movie.genre = read_text("Genre: ");
    movie.year = read_int("Year: ");
    movie.rating = read_double("Rating (0-10): ");
    movie.watched = read_bool("Watched");
    return movie;
}

std::vector<int> read_tag_ids(TagCatalog& tags) {
    std::cout << "\nAvailable tags:\n";
    for (const Tag& tag : tags.all()) {
        std::cout << "  " << tag.id << ". " << tag.name << '\n';
    }

    std::vector<int> selected;
    const std::string raw_ids = read_text("Tag IDs separated by spaces (0 for none): ");
    std::stringstream input(raw_ids);
    int tag_id{};
    while (input >> tag_id) {
        if (tag_id == 0) break;
        if (!tags.contains(tag_id)) {
            throw std::invalid_argument("Unknown tag ID: " + std::to_string(tag_id));
        }
        if (std::find(selected.begin(), selected.end(), tag_id) == selected.end()) {
            selected.push_back(tag_id);
        }
    }

    while (read_bool("Create a new tag")) {
        const int new_id = tags.add(read_text("New tag name: "));
        selected.push_back(new_id);
        std::cout << "Tag created with ID " << new_id << ".\n";
    }
    return selected;
}

Movie read_movie(int id, TagCatalog& tags) {
    Movie movie = read_movie(id);
    movie.tag_ids = read_tag_ids(tags);
    return movie;
}

void print_movies(const std::vector<Movie>& movies, const TagCatalog& tags) {
    if (movies.empty()) {
        std::cout << "No movies found.\n";
        return;
    }
    std::cout << std::left << std::setw(5) << "ID" << std::setw(28) << "Title"
              << std::setw(16) << "Genre" << std::setw(8) << "Year"
              << std::setw(8) << "Rating" << std::setw(10) << "Watched" << "Tags\n";
    std::cout << std::string(75, '-') << '\n';
    for (const Movie& movie : movies) {
        std::cout << std::left << std::setw(5) << movie.id
                  << std::setw(28) << movie.title.substr(0, 26)
                  << std::setw(16) << movie.genre.substr(0, 14)
                  << std::setw(8) << movie.year
                  << std::setw(8) << std::fixed << std::setprecision(1) << movie.rating
                  << std::setw(10) << (movie.watched ? "yes" : "no");
        for (const int tag_id : movie.tag_ids) {
            std::cout << tags.get(tag_id).name << ' ';
        }
        std::cout << '\n';
    }
}

void print_statistics(const Catalog& catalog) {
    const auto& movies = catalog.all();
    if (movies.empty()) {
        std::cout << "The catalog is empty.\n";
        return;
    }
    double total_rating = 0.0;
    int watched = 0;
    for (const Movie& movie : movies) {
        total_rating += movie.rating;
        watched += movie.watched ? 1 : 0;
    }
    std::cout << "Movies: " << movies.size() << '\n'
              << "Average rating: " << std::fixed << std::setprecision(2)
              << total_rating / movies.size() << '\n'
              << "Watched: " << watched << '\n'
              << "Unwatched: " << movies.size() - watched << '\n';
}

void print_menu() {
    std::cout << "\n=== Movie Catalog ===\n"
              << "1. Show all movies\n2. Add movie\n3. Edit movie\n"
              << "4. Delete movie\n5. Search by title or genre\n"
              << "6. Filter by minimum rating\n7. Sort by rating\n"
              << "8. Statistics\n9. Show tags\n10. Add tag\n"
              << "11. Filter by tag\n12. Save\n0. Exit\n";
}

void save_all(const Catalog& catalog, const TagCatalog& tags) {
    catalog.save("catalog.json");
    tags.save("tags.json");
}

int main() {
    constexpr const char* file_name = "catalog.json";
    constexpr const char* tags_file_name = "tags.json";
    TagCatalog tags;
    try {
        tags.load(tags_file_name);
    } catch (const std::exception& error) {
        std::cout << "Could not load tags: " << error.what() << '\n'
                  << "Starting with an empty tag list.\n";
    }

    Catalog catalog;
    try {
        catalog.load(file_name, tags);
    } catch (const std::exception& error) {
        std::cout << "Could not load catalog: " << error.what() << '\n'
                  << "Starting with an empty catalog.\n";
    }

    while (true) {
        print_menu();
        const int choice = read_int("Choose an action: ");
        try {
            if (choice == 0) {
                save_all(catalog, tags);
                std::cout << "Changes saved. Goodbye!\n";
                return 0;
            }
            if (choice == 1) {
                print_movies(catalog.all(), tags);
            } else if (choice == 2) {
                catalog.add(read_movie(0, tags), tags);
                save_all(catalog, tags);
                std::cout << "Movie added.\n";
            } else if (choice == 3) {
                const int id = read_int("ID to edit: ");
                catalog.update(id, read_movie(id, tags), tags);
                save_all(catalog, tags);
                std::cout << "Movie updated.\n";
            } else if (choice == 4) {
                catalog.remove(read_int("ID to delete: "));
                save_all(catalog, tags);
                std::cout << "Movie deleted.\n";
            } else if (choice == 5) {
                print_movies(catalog.search(read_text("Search text: ")), tags);
            } else if (choice == 6) {
                print_movies(catalog.by_rating(read_double("Minimum rating: ")), tags);
            } else if (choice == 7) {
                auto sorted = catalog.all();
                std::sort(sorted.begin(), sorted.end(),
                    [](const Movie& left, const Movie& right) { return left.rating > right.rating; });
                print_movies(sorted, tags);
            } else if (choice == 8) {
                print_statistics(catalog);
            } else if (choice == 9) {
                std::cout << "\nTags:\n";
                for (const Tag& tag : tags.all()) {
                    std::cout << tag.id << ". " << tag.name << '\n';
                }
            } else if (choice == 10) {
                const int id = tags.add(read_text("New tag name: "));
                tags.save(tags_file_name);
                std::cout << "Tag added with ID " << id << ".\n";
            } else if (choice == 11) {
                std::cout << "\nTags:\n";
                for (const Tag& tag : tags.all()) {
                    std::cout << tag.id << ". " << tag.name << '\n';
                }
                const int tag_id = read_int("Tag ID: ");
                if (!tags.contains(tag_id)) {
                    throw std::invalid_argument("Unknown tag ID.");
                }
                print_movies(catalog.by_tag(tag_id), tags);
            } else if (choice == 12) {
                save_all(catalog, tags);
                std::cout << "Catalog and tags saved.\n";
            } else {
                std::cout << "Unknown menu option.\n";
            }
        } catch (const json::exception& error) {
            std::cout << "JSON error: " << error.what() << '\n';
        } catch (const std::exception& error) {
            std::cout << "Error: " << error.what() << '\n';
        }
    }
}
