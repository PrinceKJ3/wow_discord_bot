# wow_discord_bot

A C++ bot that pulls World of Warcraft character data from the Blizzard Battle.net API and stores it in a local SQLite database (`wow.db`).

## Requirements

- A C++17 compiler
- CMake 3.16 or newer
- [just](https://github.com/casey/just) (optional, for the recipes in `justfile`)
- A Blizzard API client, which you can create at https://develop.battle.net/access/clients

CMake downloads the other dependencies (cpr, nlohmann/json and SQLite) when it configures the build.

## Configuration

The bot authenticates with the Battle.net OAuth API through the client credentials flow. You **must** set these environment variables before you run it:

| Variable                | Description                         |
| ----------------------- | ----------------------------------- |
| `WOW_API_CLIENT_ID`     | Your Battle.net API client ID       |
| `WOW_API_CLIENT_SECRET` | Your Battle.net API client secret   |

If either variable is missing or empty, the bot prints
`WOW_API_CLIENT_ID and WOW_API_CLIENT_SECRET must be set` and can't get an access token.

### Option 1: export them in your shell

```sh
export WOW_API_CLIENT_ID="your-client-id"
export WOW_API_CLIENT_SECRET="your-client-secret"
```

### Option 2: use a `.env` file (with `just`)

The `justfile` has `set dotenv-load` turned on, so `just run` loads variables from a `.env` file in the project root:

```sh
WOW_API_CLIENT_ID=your-client-id
WOW_API_CLIENT_SECRET=your-client-secret
```

`.env` is listed in `.gitignore`. **Never commit your client secret.**

## Building and running

With `just`:

```sh
just build      # configure (if needed) and build
just run        # build and run
just debug      # Debug build
just clean      # remove build output
```

Without `just`:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/wow_discord_bot
```
