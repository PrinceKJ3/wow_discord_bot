set dotenv-load

build_dir := "build"
bin := "wow_discord_bot"

# List available recipes
default:
    @just --list

# Configure CMake (type: Release or Debug)
configure type="Release":
    cmake -S . -B {{build_dir}} -DCMAKE_BUILD_TYPE={{type}}

# Build the bot (configures first if needed) and symlink it into the project root
build:
    @[ -f {{build_dir}}/CMakeCache.txt ] || just configure
    cmake --build {{build_dir}} -j
    ln -sf {{build_dir}}/{{bin}} {{bin}}

# Build and run the bot, passing any extra arguments through
run *args: build
    ./{{build_dir}}/{{bin}} {{args}}

# Configure a Debug build and compile it
debug:
    just configure Debug
    just build

# Remove build output
clean:
    rm -rf {{build_dir}} ./{{bin}}

# Wipe and rebuild from scratch
rebuild: clean build
