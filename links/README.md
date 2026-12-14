# AScript Link Modules

Native dynamic libraries (`.so` / `.dll`) loaded by scripts via `link "<name>" as <alias>;`.

When `-DBUILD_LINKS=ON` is enabled, the root `CMakeLists.txt` automatically discovers every `links/<name>/CMakeLists.txt` and outputs binaries to `bin/links/`.

Built-in links: `cip`, `cv`, `net`, `ollama`.

---

## Minimal Dependencies

A link library only needs **AlxBase + `ascript.h`** at minimum (`alx::script::fwrap` is pure virtual, so linking `alxscpt` is not required):

- **Include paths**:
  - `lib/alxlib/include/alxbase`
  - `lib/alxlib/include/alxscpt` (`ascript.h`)
  - Optional: `alxcore`, `alxcomm` if the module uses HTTP/TCP/JSON utilities
- **Link library**:
  - `libalxbase.so` (Linux) / `AlxBase.lib` (Windows)
- **Exported C entry points** (see `lib/alxlib/include/alxscpt/ascript.h`):
  - `alexis_script_load`
  - `alexis_script_create`
  - `alexis_script_release`
  - `alexis_script_unload`

---

## Embedding Completion Metadata (JSON)

Link completion docs are embedded directly into the `.so` / `.dll` via `tools/pack_meta.py` (SHA-256 verified binary bundle, extracted offline by `axc-gui` without loading the library).

### 1. In-tree CMake (1 line)

```cmake
axc_embed_meta(${LINK_NAME} ${CMAKE_CURRENT_SOURCE_DIR}/<name>.json)
```

### 2. In-tree MSVC

Generate the self-contained source in `PreBuildEvent` and include it in `<ClCompile>`:

```xml
<PreBuildEvent>
  <Command>$(PythonExe) "$(SolutionDir)..\tools\pack_meta.py" --cpp "$(IntDir)$(ProjectName)_meta.cpp" --hint "$(ProjectDir)..\..\links\<name>\<name>.json"</Command>
</PreBuildEvent>
```

### 3. External / Third-party Link Libraries

- **Single-file delivery (recommended)**: run `pack_meta.py` to generate a zero-dependency C++ file and compile it into your `.so` / `.dll`:
  ```bash
  python3 tools/pack_meta.py --cpp foo_meta.cpp --hint foo.json
  ```
- **Sidecar fallback**: if no metadata is embedded, place a same-stem `foo.json` next to `foo.so` / `foo.dll`. Resolution order is **embedded first, sidecar `.json` fallback**.

---

## Documentation & Protocols

- **Hint JSON schema & validation rules**: [doc/hint-contract.md](../doc/hint-contract.md)
- **Library search paths**: [doc/library-paths.md](../doc/library-paths.md)
- **Debugger custom handle views**: [doc/view-protocol.md](../doc/view-protocol.md)
