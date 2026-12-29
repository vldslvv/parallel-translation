# parallel-translation
A CLI tool that pairs each sentence with its translation. By default, it
translates Latin to English and adds macrons to the Latin text. The CLI determines
input and output formats from the required file paths (`.txt` or `.pdf`).

## Configuration

Config file location:

```sh
$XDG_CONFIG_HOME/parallel-translation/config.toml
```

If `XDG_CONFIG_HOME` is unset or empty:

```sh
$HOME/.config/parallel-translation/config.toml
```

Example config:

```toml
[reader]
path = "input.txt"

[postprocessing]
provider = "morpheus"
breves = false

[backend]
provider = "chat-api"
# The chat prompt accepts language names or codes.
source_lang = "la"
target_lang = "en"
parallelism = 4

[backend.chat_api]
provider = "ollama"

[backend.chat_api.ollama]
host = "http://localhost:11434"
model = "gemma3:27b"
api_key = ""

[backend.chat_api.openrouter]
host = "https://openrouter.ai"
model = "google/gemma-4-31b-it"
api_key = ""

[backend.chat_api.opencode]
host = "https://opencode.ai"
model = "kimi-k2.6"
api_key = ""

[writer]
path = "output.pdf"

[log]
level = "warn"
```

Environment variables override the config file:

- `PT_READER_PATH`
- `PT_WRITER_PATH`
- `PT_BACKEND_PROVIDER`
- `PT_BACKEND_CHAT_PROVIDER`
- `PT_BACKEND_CHAT_HOST`
- `PT_BACKEND_CHAT_MODEL`
- `PT_BACKEND_CHAT_API_KEY`
- `PT_BACKEND_SOURCE_LANG`
- `PT_BACKEND_TARGET_LANG`
- `PT_BACKEND_PARALLELISM`
- `PT_POSTPROCESSOR_PROVIDER`
- `PT_POSTPROCESSOR_BREVES`
- `PT_LOG_LEVEL`

`PT_BACKEND_CHAT_HOST`, `PT_BACKEND_CHAT_MODEL`, and `PT_BACKEND_CHAT_API_KEY`
apply to the provider selected by `PT_BACKEND_CHAT_PROVIDER` or the config
file before the CLI processes `--backend-chat-provider`.
The app derives the API style and endpoint path from the provider and model.

Command-line options for provider, model, host, API key, log level, and
parallelism override config-derived values for one run.
`--backend-chat-provider` selects the active provider first, then
`--backend-chat-host`, `--backend-chat-model`, and `--backend-chat-api-key`
apply to that provider.

OpenRouter can be selected without changing `config.toml`:

```sh
PT_BACKEND_CHAT_PROVIDER=openrouter PT_BACKEND_CHAT_API_KEY=... \
  parallel-translation \
  --reader-path input.txt \
  --writer-path output.pdf \
  --backend-chat-model google/gemma-4-31b-it
```

The default OpenRouter host is `https://openrouter.ai`. Override it with
`--backend-chat-host` or `PT_BACKEND_CHAT_HOST` only when using a compatible
proxy.

When the active OpenRouter model starts with `anthropic/`, the app uses
OpenRouter's Anthropic Messages endpoint automatically:

```sh
PT_BACKEND_CHAT_PROVIDER=openrouter PT_BACKEND_CHAT_API_KEY=... \
  parallel-translation \
  --reader-path input.txt \
  --writer-path output.pdf \
  --backend-chat-model anthropic/claude-sonnet-4
```

OpenCode Go can also be selected without changing `config.toml`:

```sh
PT_BACKEND_CHAT_PROVIDER=opencode PT_BACKEND_CHAT_API_KEY=... \
  parallel-translation \
  --reader-path input.txt \
  --writer-path output.pdf \
  --backend-chat-model kimi-k2.6
```

The default OpenCode host is `https://opencode.ai`, using the
`/zen/go/v1/chat/completions` OpenAI-compatible endpoint. Use direct API model
IDs such as `kimi-k2.6`; the `opencode-go/<model-id>` form is for OpenCode's
own app config, not this API request.

Morpheus adds Latin macrons by default. For other languages, use
`--postprocessor-provider none`.

## Dependencies

Use Make, Git, Python 3, Conan 2, CMake 3.30+, and a C++26 toolchain such as
GCC 16 with libstdc++. PDF output requires Liberation Sans Regular.

`make build`, `make test`, and `make release` use a project-local Conan cache
under `build/conan-home`. Make exports the bundled Morpheus recipe at the
version in `conanfile.py` and builds missing packages automatically.

`make install` installs the CLI in `~/.local/bin` and private Morpheus files
under `~/.local/{libexec,share}/parallel-translation`. The CLI runs without
Conan. Use the same `PREFIX` for `make install` and `make uninstall`. For older
installs without a manifest under the prefix, run `make install` once first.

`make clean` keeps CMake settings and Conan packages. `make distclean` removes
the entire build tree, including the Conan cache and profiling results.
Neither removes installed files.

### Raspberry Pi on 64-bit Debian Trixie

GCC 14 lacks `std::variant::visit`. With GCC 16 installed, run
`CC=gcc-16 CXX=g++-16 make install`. If CMake already cached another compiler,
move `build/Release` aside first. An assembler error on `.aeabi_subsection`
indicates GCC needs a matching AArch64 assembler from binutils 2.46 or newer.

## Pre-commit hooks

Run the following command once per clone from the repository root.
[uv](https://docs.astral.sh/uv/) creates `.venv`, installs the locked
dependencies, and runs pre-commit to install the Git hook.

```sh
uv run --locked pre-commit install
```

The hooks use `clang-format`, `clang-tidy`, and `run-clang-tidy` from your
`PATH`. Run `make build` before checking C++ files to generate
`build/Debug/compile_commands.json`. To check all tracked files, run
`uv run --locked pre-commit run --all-files`.

## Examples

The OpenRouter and OpenCode commands below assume an API key in the
corresponding provider table in `config.toml`.

```sh
parallel-translation --reader-path input.txt --writer-path output.pdf
parallel-translation --reader-path input.pdf --writer-path output.pdf
parallel-translation --reader-path input.txt --writer-path output.pdf --backend-chat-provider openrouter --backend-chat-model google/gemma-4-31b-it
parallel-translation --reader-path input.txt --writer-path output.pdf --backend-chat-provider openrouter --backend-chat-model anthropic/claude-sonnet-4
parallel-translation --reader-path input.txt --writer-path output.pdf --backend-chat-provider opencode --backend-chat-model kimi-k2.6
parallel-translation --reader-path input.txt --writer-path output.pdf --backend-source-lang French --backend-target-lang Spanish --postprocessor-provider none
```
