cmake_minimum_required(VERSION 3.16)
project(wow_discord_bot LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_executable(wow_discord_bot
    src/main.cpp
    src/auth.cpp
    src/api_request_wow.cpp
    src/character_db.cpp
    src/wow_api_types.cpp
    src/discord_bot.cpp
    src/ollama_db_assistant.cpp
)

target_include_directories(wow_discord_bot PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/headers
)
include(FetchContent)
FetchContent_Declare(cpr GIT_REPOSITORY https://github.com/libcpr/cpr.git
                         GIT_TAG 3139b2682f0b1d6af8c7ae48cf400f9d9988deec) # Replace with your desired git commit from: https://github.com/libcpr/cpr/releases
FetchContent_Declare(json
    GIT_REPOSITORY https://github.com/nlohmann/json
    GIT_TAG v3.12.0
)
# SQLite amalgamation (no system dev package needed)
FetchContent_Declare(sqlite3
    URL https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip
    URL_HASH SHA3_256=d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214
)
# D++ (Discord API library). Needs libssl-dev and zlib1g-dev installed.
set(DPP_BUILD_TEST OFF CACHE BOOL "" FORCE)
set(DPP_NO_VCPKG ON CACHE BOOL "" FORCE)
set(BUILD_VOICE_SUPPORT OFF CACHE BOOL "" FORCE)
FetchContent_Declare(dpp
    GIT_REPOSITORY https://github.com/brainboxdotcc/DPP.git
    GIT_TAG v10.1.7
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(cpr json sqlite3 dpp)
add_library(sqlite3_lib STATIC ${sqlite3_SOURCE_DIR}/sqlite3.c)
target_include_directories(sqlite3_lib PUBLIC ${sqlite3_SOURCE_DIR})
set_target_properties(sqlite3_lib PROPERTIES LINKER_LANGUAGE C)
target_compile_definitions(sqlite3_lib PRIVATE SQLITE_THREADSAFE=1)
find_package(Threads REQUIRED)
target_link_libraries(sqlite3_lib PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
target_link_libraries(wow_discord_bot PRIVATE cpr::cpr nlohmann_json::nlohmann_json sqlite3_lib dpp)
target_compile_options(wow_discord_bot PRIVATE
    -Wall
    -Wextra
    -g
)
