cmake_minimum_required(VERSION 3.20)
project(MovieCatalog VERSION 1.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

FetchContent_Declare(
  SQLiteCpp
  GIT_REPOSITORY https://github.com/SRombauts/SQLiteCpp.git
  GIT_TAG master
)
set(SQLITECPP_RUN_CPPCHECK OFF CACHE BOOL "" FORCE)
set(SQLITECPP_RUN_CPPLINT OFF CACHE BOOL "" FORCE)
set(SQLITECPP_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SQLITECPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SQLiteCpp)

FetchContent_Declare(ftxui
  GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI
  GIT_TAG v7.0.3  # Replace with a version, tag, or commit hash
)
FetchContent_MakeAvailable(ftxui)

add_executable(test
    src/TUI_test.cpp
)

add_executable(movie_catalog
    src/main.cpp
    src/model.cpp
    src/utils.cpp
    src/tui.cpp
)

target_link_libraries(movie_catalog PRIVATE nlohmann_json::nlohmann_json 
    ftxui::screen
    ftxui::dom
    ftxui::component
    SQLiteCpp

)

target_link_libraries(test PRIVATE nlohmann_json::nlohmann_json
    ftxui::dom
    ftxui::component
    SQLiteCpp
)

target_compile_features(movie_catalog PRIVATE cxx_std_17)
target_compile_features(test PRIVATE cxx_std_17)

if(MSVC)
    target_compile_options(movie_catalog PRIVATE /W4 /permissive-)
    target_compile_options(test PRIVATE /W4 /permissive-)
else()
    target_compile_options(movie_catalog PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(test PRIVATE -Wall -Wextra -Wpedantic)
endif()

function(copy_data_files target_name)
    # if(EXISTS ${CMAKE_SOURCE_DIR}/data/catalog.json)
    #     add_custom_command(TARGET ${target_name} POST_BUILD
    #         COMMAND ${CMAKE_COMMAND} -E copy_if_different
    #                 ${CMAKE_SOURCE_DIR}/data/catalog.json
    #                 $<TARGET_FILE_DIR:${target_name}>/catalog.json
    #     )
    # endif()
    # if(EXISTS ${CMAKE_SOURCE_DIR}/data/tags.json)
    #     add_custom_command(TARGET ${target_name} POST_BUILD
    #         COMMAND ${CMAKE_COMMAND} -E copy_if_different
    #                 ${CMAKE_SOURCE_DIR}/data/tags.json
    #                 $<TARGET_FILE_DIR:${target_name}>/tags.json
    #     )
    # endif()
    if(EXISTS ${CMAKE_SOURCE_DIR}/data/catalog.db)
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${CMAKE_SOURCE_DIR}/data/catalog.db
                    $<TARGET_FILE_DIR:${target_name}>/catalog.db
        )
    endif()
endfunction()

copy_data_files(movie_catalog)
copy_data_files(test)
