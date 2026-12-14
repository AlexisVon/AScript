<p align="center">
  <img src="doc/images/logo.png" alt="AScript Logo" width="144" />
</p>

# AScript — Extensible Script Runtime & Qt6 IDE on AlxLib

[English](README.md) | [简体中文](README.zh.md)

AScript is the **extended runtime wrapper** and **Qt6 graphical IDE / debugger** built on top of [AlxLib](https://github.com/AlexisVon/AlxLib)'s `alxscpt` script engine. While the underlying engine is a bare microkernel (zero IO, zero extensions at startup), AScript layers a batteries-included core library (`axc-core`), a pluggable native `link` ecosystem, a CLI (`axc-cli`), an out-of-process debugger (`axc-runner`), and a Qt6 IDE (`axc-gui`) on top of it.

The core model is **high-performance native libraries in C++, orchestration and parameter tuning in scripts**. The language is Turing-complete — dynamic types, containers, reference parameters `&x`, tail-call optimisation, isolated modules, `@` / `eval` reflection — executing on a bytecode VM bounded by `engine_config` stack depth (1024 frames by default), fill count, and memory limits. CLI flags and diagnostics are English; the GUI and built-in language reference support English and Simplified Chinese (auto-detected from system locale, configurable in Settings).

## Capability layers

AScript organises its capabilities in layers that can be enabled or extended on demand:

| Layer | Modules | What it provides |
| :--- | :--- | :--- |
| **Engine microkernel** | `alxscpt` (AlxLib) | Bytecode VM, syntax & type system, `&x` reference params, `@`/`eval` reflection, `.axp` bytecode compilation, native `fwrap` / `anyptr` bindings |
| **Core extensions** | `axc-core` (15 built-ins) | `global` `io` `sys` `math` `vec` `lst` `map` `str` `regx` `bytes` `hash` `kv` `thd` `fs` `evt`, registered as `$`-prefixed functions |
| **Primary expansion · Industrial & Vision** | `links/cv`, `links/cip` | **`cv`**: statically embeds OpenCV 4.14.0 (147 operators, 11 static sub-areas, `xform`/`Trace` coordinate tracing, live image/matrix previews in debugger)<br>**`cip`**: EtherNet/IP (CIP) industrial PLC communication |
| **Networking & AI plugins** | `links/net`, `links/ollama` | **`net`**: raw TCP / UDP sockets wired into engine yield points<br>**`ollama`**: local / remote Ollama HTTP API client |
| **IDE & debugging** | `axc-gui` + `axc-runner` | Qt6 IDE (lexer highlighting, theme presets, embedded link hint completion, image viewer, lightweight terminal); separate runner process (line/log/conditional breakpoints, step, snapshots, multi-thread debugging, handle views) |

![AScript IDE: paused debugger, variable tree and frame/edge image views](doc/images/ide-debug.png)

![AScript IDE: root-scope variable tree with image, matrix and trace views](doc/images/ide-debug-root.png)

## Architecture

```mermaid
graph TB
    CLI["axc-cli"]
    GUI["axc-gui (Qt6)"]
    RUNNER["axc-runner"]
    CORE["axc-core (15 built-ins)"]
    ENGINE["AlxLib alxscpt"]
    LINKS["links/*.so (cv / cip / net / ollama)"]
    CLI --> CORE --> ENGINE
    GUI -->|varmap protocol| RUNNER --> CORE
    ENGINE -. runtime link load .-> LINKS
```

- **`axc-core`**: shared facade that creates an `alxscpt` engine and registers the 15 built-in `$` extension modules.
- **`axc-cli`**: runs in-process for execution, `.axp` compilation, formatting, AST dumps, interactive REPL, and embedded doc queries.
- **`axc-gui` / `axc-runner`**: the GUI never holds an engine directly; it spawns a Qt-free `axc-runner` per session and drives execution, breakpoints, and variable/handle views over the `src/proto` varmap protocol.
- **`links/`**: optional runtime native plugins carrying SHA-256 verified hint metadata, loaded via `link "..." as ns;`. Placed in `bin/links/` on Linux and flat in `bin\` on Windows.

## Features

- **Dynamic types & containers** — `int` (64-bit), `float` (double), `bool`, `string`, `bytes`, `null`, plus `vec`, `lst`, `map`
- **C/JS-style syntax** — `var` / `def` / `if` / `else` / `for` / `while` / `switch` / `try` / `catch` / `throw`
- **Functions** — default arguments, reference parameters `&x`, tail-call optimisation (TCO), argument spreading `expr[]`
- **Modules & native linking** — `import "file.axc" as alias` (isolated per instance); `link "lib.so" as alias` (runtime native libraries)
- **Reflection** — `@` for name-level indirection, `eval()` for code-level reflection
- **Two extension channels** — compile-time `engine::set_extend()` for `$` functions; runtime `link` plugins over the same stable `fwrap` ABI
- **Threads** — `$thd_create` launches an isolated engine instance; `$kv` provides shared cross-thread key-value storage
- **Compilation & projects** — compile to `.axp` bytecode (with `--embed` self-contained inlining); `.ax` JSON multi-file projects
- **IDE & debugger** — lexer highlighting, theme presets, prototype-aware completion, built-in terminal & image viewer; out-of-process debugger with handle views

## Embedding and extensions

The host holds a single `engine` object: `exec()` runs source or `.axp`, `compile()` emits version-gated bytecode distributable without source, and `reset()` reclaims state from a previous run.

```cpp
#include "ascript.h"

using namespace alx::script;

engine* eng = engine::create();                  // no IO, no extension functions at startup
eng->set_extend("$double", [](fwrap& _f) {       // native_func = void (*)(fwrap&)
    _f.freturn(_f[0].to<double>() * 2.0);
});

engine::result rst = eng->exec("demo.axc");      // demo.axc may now call $double(21)
if (rst.error != error_type::NoError) {
    fprintf(stderr, "run failed: %s\n", error_type_name(rst.error));
}
delete eng;                                      // not a singleton: the caller deletes it
```

`fwrap` is bidirectional:

| Direction | Interface |
| :--- | :--- |
| script → C++ | `f.size()` / `f[i]` for arguments; a bare variable name arrives as an alias of the script variable, so writes are visible to the script |
| C++ → script | `freturn(v)` sets the return value; `iload("a.b")` obtains a writable slot address; `call(fn, args)` invokes a script function; `raise(info)` throws a script exception |
| C++ objects | `bind(rid, name, desc, view)` exposes a C++ object as an opaque `anyptr` handle rendered by the debugger via `desc` / `view` |

`anyptr` supports two ownership modes: `anyptr_ex<T>::make()` for **value entities** (cloned on script copy, naturally isolated) and `make_ref()` for **shared references** (reference-counted, destroyed by the last holder). Any C++ type attaches via a single template registration — no IDL or code generator required.

Runtime plugins (`link`) use the exact same call interface; only the load time differs:

```js
link "net" as net;                               // engine dlopen(): alexis_script_load/create/release/unload
var s = net.open("tcp_client", "127.0.0.1:39731");
```

An engine instance is single-threaded and non-reentrant; `$thd_create` spawns a separate engine instance per thread.

## Repository layout

```
AScript/
├── src/
│   ├── core/           # axc-core shared library: engine facade + 15 built-ins + link metadata reader
│   │   └── impl/       # global io sys math vec lst map str regx bytes hash kv thd fs evt
│   ├── cli/            # axc-cli: run / compile / format / AST / REPL
│   ├── runner/         # axc-runner: one process per session, no Qt
│   ├── proto/          # varmap protocol between GUI and runner
│   └── gui/            # axc-gui: Qt6 Widgets IDE
├── links/              # optional runtime plugins: cv / cip / net / ollama
├── lib/alxlib/         # vendored AlxLib headers and docs (binaries come from a release)
├── lib/opencv/         # build notes for optional static OpenCV 4.14.0
├── res/core/           # JSON / Markdown docs embedded at build time
├── res/gui/            # Qt resources: theme, icons, font
├── test/               # CLI / runner / GUI / link test suites
├── tools/              # gen_res.py, md2js.py, pack_meta.py
├── doc/                # developer docs and IDE screenshots
├── msvc/               # Windows Visual Studio projects
└── CMakeLists.txt
```

## Quickstart

### Download prebuilt packages (Linux x64)

Download from [Releases](https://github.com/AlexisVon/AScript/releases) and verify with the accompanying `.sha256`:

- **Dynamic full bundle** (`ascript-1.2.0-linux-x64.tar.gz`): includes `axc-gui`, `axc-cli`, `axc-runner`, `libaxc-core.so.2`, `alxlib/`, and all 4 `links/` (`cv`/`cip`/`net`/`ollama`). Requires `glibc >= 2.38`; running `axc-gui` requires system Qt 6 (`>= 6.4`, Core / Widgets / Svg).
- **Static standalone CLI** (`ascript-1.2.0-cli-static-linux-x64.tar.gz`): single-binary `axc-cli` with no AlxLib or Qt dependencies (`glibc >= 2.38`).

```bash
tar -xzf ascript-1.2.0-linux-x64.tar.gz && cd ascript-1.2.0-linux-x64
./axc-cli -e '$io_print("Hello, %1!\n", "world");'
./axc-gui
```

### Build from source

Dependencies:

| Dependency | Version |
| :--- | :--- |
| C++ compiler | GCC / Clang (C++17) |
| CMake | ≥ 3.19 |
| Qt 6 | ≥ 6.4 (Core, Widgets, Svg; GUI only; verified on Windows with Qt 6.8.3 MSVC 2022) |
| Python 3 | resource and link metadata compilation |
| OpenCV | 4.14.0 (optional, `links/cv` only) |

AScript links against AlxLib shared libraries. Download the Linux package of [AlxLib v2.2.0](https://github.com/AlexisVon/AlxLib/releases/tag/v2.2.0), verify it, and unpack it into `lib/alxlib/`:

```bash
# From the repository root; place the AlxLib archive and .sha256 here
sha256sum -c AlxLib-2.2.0-linux-x64-gfa9c1f4.tar.gz.sha256
tar -xzf AlxLib-2.2.0-linux-x64-gfa9c1f4.tar.gz -C lib/alxlib --strip-components=1
mkdir -p bin/alxlib && cp -a lib/alxlib/bin/. bin/alxlib/

cmake -B build -DASCRIPT_OPT_LEVEL=2
cmake --build build -j7

# Smoke test: prints ok
./bin/axc-cli -e '$io_print("ok\n");'
```

Outputs land in `bin/`: `axc-cli`, `axc-gui`, `axc-runner`, `libaxc-core.so`, `bin/alxlib/*.so`; add `-DBUILD_LINKS=ON` to build `bin/links/*.so`. Without Qt, pass `-DBUILD_GUI=OFF` to build only CLI and runner.

### Windows / MSVC

Use `msvc/AScript.slnx` (Visual Studio 2022, x64):

- Install Qt VS Tools and Qt 6.8.3 MSVC 2022 64-bit (`AxcGui` needs `core;gui;widgets;svg`).
- Unpack the AlxLib Windows release into `lib/alxlib/` (`lib/*.lib` for linking, `bin/*.dll` copied into `bin\` at runtime).
- `msvc/` includes `AxcCli`, `AxcCore`, `AxcGui`, `AxcRunner`, and the four link projects `Cip`, `Cv`, `Net`, `Ollama`; `Cv` links the static OpenCV tree at `lib/opencv/win-x64/` (see [`lib/opencv/README.md`](lib/opencv/README.md)).
- Windows uses a flat layout: every DLL and link module (`Cip.dll` / `Cv.dll` / `Net.dll` / `Ollama.dll`) outputs to `bin\`.

### CMake options

| Option | Default | Meaning |
| :--- | :--- | :--- |
| `BUILD_CLI` | `ON` | build `axc-cli` |
| `BUILD_GUI` | `ON` | build the Qt6 GUI |
| `BUILD_RUNNER` | `ON` | build `axc-runner` |
| `BUILD_LINKS` | `OFF` | build `links/*.so` (`cv` requires static OpenCV 4.14.0) |
| `BUILD_REPLAY` | `OFF` | build `axc-replay` protocol test driver |
| `BUILD_GUI_TESTS` | `OFF` | build Qt session and hint tests |
| `CLI_STATIC` | `OFF` | link CLI statically against core and AlxLib (standalone CLI release) |
| `ASCRIPT_OPT_LEVEL` | `2` | optimisation level (0/1/2/3) |
| `ASCRIPT_SPLIT_DEBUG` | `OFF` | split debug info into `.debug` files |

### Running & CLI options

Artifacts embed a clean `$ORIGIN` / `$ORIGIN/alxlib` `RUNPATH`, so running directly requires no `LD_LIBRARY_PATH`.

| Option | Meaning |
| :--- | :--- |
| `<file.axc>` / `<proj.ax>` | run a script or project (default mode) |
| `-c` | compile to `.axp` (default `<file>.axp` or `.ax` `out` dir) |
| `-o <path>` | compile output path (with `-c`) |
| `--embed` | self-contained compile: inline all imports (with `-c`) |
| `-x` | execute source or `.axp` |
| `-j` | print the AST |
| `-f` / `--fmt` | format source |
| `-e <code>` | execute inline code (also with `-c` / `-j`) |
| `-i` | interactive REPL |
| `-p <dir>` | append a search path (repeatable) |
| `--ret` | print the script's return value |
| `-v` | print engine compatibility version (`axc-1.0.0`) |
| `--doc [regex]` | print the extension manual (regex filter) |
| `--toc [regex]` | list extension function names only |
| `--lang [regex]` | print the embedded language reference (regex chapter filter) |
| `--overflow-check` | enable integer overflow checks |
| `--max-stack N` | maximum stack depth (0 = unlimited) |
| `--max-vecfill N` | fill limit per statement |
| `--debug` / `--no-debug` | record / omit source positions (affects trace line numbers) |
| `--hook` / `--no-hook` | enable / disable trap breakpoint printing |

```bash
./bin/axc-cli script.axc                       # run
./bin/axc-cli -c script.axc                    # compile to .axp
./bin/axc-cli -x script.axp                    # execute bytecode
./bin/axc-cli -j script.axc                    # print AST
./bin/axc-cli -e 'return 1 + 2;' --ret         # print return value
./bin/axc-cli -i                               # REPL
./bin/axc-cli --doc str_                       # extension manual
./bin/axc-cli --lang                           # language reference
./bin/axc-gui [script.axc | myproject.ax]      # launch Qt6 IDE
```

Project file `myproject.ax` (relative paths resolve against the `.ax` directory):

```json
{ "name": "myproject", "main": "main.axc", "path": ["lib"] }
```

| Key | Meaning |
| :--- | :--- |
| `main` | required entry script |
| `name` | display name (defaults to `.ax` filename) |
| `out` | compile output dir (empty = prompt each time) |
| `path` | `import` / `link` search paths |
| `docpath` | hint-only dirs for IDE completion |
| `hint` | hint JSON file |
| `engine` | engine settings object (overridden by CLI flags) |
| `hook` / `hook_freq` | debug hook toggle and frequency |

![AScript IDE: editor, debug panels, output and performance](doc/images/ide.png)

### Language tour

```js
def greet(name = "World") {
    return "Hello, " + name + "!";
}

// Reference parameter: mutates the caller's variable in place
def inc(&x) { x = x + 1; }
var n = 41;
inc(n);
$io_print("%1, n = %2\n", greet("AScript"), n);

// Containers & iteration
var fruits = vec["apple", "banana", "cherry"];
for (var f : fruits) {
    $io_print("%1\n", f);
}

// Threads & exceptions
var tid = $thd_create("$io_print(\"Hello from thread!\\n\");");
$thd_join(tid);

try {
    var x = int("not_a_number");   // throws on non-numeric input
} catch (e) {
    $io_print("Error: %1\n", e);
}
```

Less common constructs:

```js
// $ prefix: host-registered extensions, isolated from script identifiers
$io_print("sqrt(144) = %1\n", $math_sqrt(144));

// expr[]: spread a container into arguments (last argument position only)
def add3(a, b, c) { return a + b + c; }
$io_print("%1\n", add3([1, 2, 3][]));                     // vec spreads positionally
$io_print("%1\n", add3(map{"c": 3, "a": 1, "b": 2}[]));   // map matches by parameter name

// @ reflection: invoke a function by its string name
def add(a, b) { return a + b; }
def mul(a, b) { return a * b; }
var op = map{"+": "add", "*": "mul"}["*"];
$io_print("%1\n", @op(3, 4));                             // 12
```

### Tests

```bash
bash test/cli/test.sh          # CLI / language / containers / threads
bash test/runner/run.sh        # requires -DBUILD_REPLAY=ON
bash test/gui/run.sh           # requires -DBUILD_GUI_TESTS=ON
bash test/cli/libpaths/run.sh  # {script} and axp search_paths
bash test/cli/cip/run.sh       # EtherNet/IP, no hardware needed
bash test/cli/net/run.sh       # raw TCP/UDP, no hardware needed
bash test/cli/cv/run.sh        # requires -DBUILD_LINKS=ON and OpenCV
```

### Documentation

- Language reference: [`res/core/lang.md`](res/core/lang.md) (Chinese, embedded at build time; `./bin/axc-cli --lang [regex]`)
- Extension manual: `./bin/axc-cli --doc [regex]` (`--toc` lists names only)
- Library paths and `.axp` search paths: [`doc/library-paths.md`](doc/library-paths.md)
- Debugger handle-view protocol: [`doc/view-protocol.md`](doc/view-protocol.md)
- Completion hint contract: [`doc/hint-contract.md`](doc/hint-contract.md)

### Security boundary

AScript is a development and orchestration tool, **not a sandbox**. Scripts can reach the host, filesystem, and network via `$sys_exec`, `$fs_*`, and `link` plugins. To run untrusted scripts inside a confined sandbox, use [AlxRun](https://github.com/AlexisVon/AlxRun).

## The stack

Four repositories, one engine:

| Repository | Role |
| :--- | :--- |
| **[AlxLib](https://github.com/AlexisVon/AlxLib)** | Foundation library — base types, crypto, compression, networking, SQLite, and the upstream `alxscpt` engine |
| **[AlxScpt](https://github.com/AlexisVon/AlxScpt)** | Standalone zero-external-dependency C++11+ engine extracted from AlxLib: single `ascript.h`, embedded LZ4, `.axp` + AES-256-GCM |
| **[AlxRun](https://github.com/AlexisVon/AlxRun)** | Compile-time closed MCP sandbox built on AlxScpt — no shell, no network, no subprocesses |
| **[AScript](https://github.com/AlexisVon/AScript)** | Extended runtime wrapper and Qt6 IDE / debugger for AlxLib `alxscpt` — 15 built-in extensions, industrial vision & PLC (`cv`/`cip`) as primary expansion, plus networking & AI (`net`/`ollama`) plugins |

## License

MIT License. Copyright (c) 2026 AlexisVon.

Third-party components and full licence texts are in [THIRD-PARTY.md](THIRD-PARTY.md) and [`licenses/`](licenses/); AlxLib maintains its own list in `lib/alxlib/THIRD-PARTY.md`.
Read [CONTRIBUTING.md](CONTRIBUTING.md) and sign the DCO before contributing.
