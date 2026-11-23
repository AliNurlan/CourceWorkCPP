# Movie Catalog

Console course-work project in C++17. The application stores a movie catalog in JSON and demonstrates the `nlohmann/json` library.

## Features

- load and save `catalog.json`;
- load and save a separate `tags.json` dictionary;
- add, edit and delete movies;
- assign existing tags or create new tags while adding a movie;
- list tags and filter movies by tag;
- search by title or genre;
- filter by minimum rating;
- sort by rating;
- show summary statistics;
- validate user input and JSON data.

## Build

The project uses CMake and downloads the header-only `nlohmann/json` library automatically during configuration. No JSON DLL is needed at runtime.

```powershell
cmake -S . -B build
cmake --build build --config Release
Push-Location build\Release
.\movie_catalog.exe
Pop-Location
```

On a single-configuration generator, use `Push-Location build` instead. The working directory must contain `catalog.json`; CMake copies the sample file next to the executable after a successful build.

## Demonstration scenario

1. Show the initial catalog.
2. Search for `Sci-Fi`.
3. Filter movies with rating at least `8.5`.
4. Add a movie and save it.
5. Select existing tag IDs and create a new tag during movie entry.
6. Use `Show tags` and `Filter by tag`.
7. Enter an invalid rating to demonstrate validation.
8. Open both JSON files to show serialization.
9. Restart the application to show deserialization.

## JSON library example

The program uses `json(movies_)` to serialize C++ objects into JSON and `data.get<std::vector<Movie>>()` to deserialize JSON into C++ objects. The `to_json` and `from_json` functions connect the `Movie` and `Tag` types to the library. Movies store stable tag IDs, while `tags.json` stores the names.
