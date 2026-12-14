<p align="center">
  <img src="doc/images/logo.png" alt="AScript Logo" width="144" />
</p>

# AScript — 基于 AlxLib 的可扩展脚本运行时与 Qt6 IDE

[English](README.md) | [简体中文](README.zh.md)

AScript 是 [AlxLib](https://github.com/AlexisVon/AlxLib) `alxscpt` 脚本引擎的**扩展运行时封装**与 **Qt6 图形 IDE / 调试器**。底层引擎采用微内核设计（启动时零 IO、零扩展），AScript 在此之上提供开箱即用的核心标准库（`axc-core`）、可插拔原生 `link` 扩展生态、命令行工具（`axc-cli`）、独立调试进程（`axc-runner`）与图形 IDE（`axc-gui`）。

核心模式为 **C++ 提供高性能原生能力，脚本在上层编排与调参**。语言本身图灵完备——动态类型、容器、引用参数 `&x`、尾调用优化、模块隔离、`@` / `eval` 反射——运行在字节码 VM 上，并受 `engine_config` 的栈深（默认 1024 帧）、填充量与内存上界约束。CLI 参数与诊断为英文，GUI 与内置语言参考支持中英双语（默认跟随系统语言，非中文回退英文，可在设置中手动指定）。

## 能力版图

AScript 将能力按层次组织，按需裁剪或扩展：

| 层级 | 模块 | 能力说明 |
| :--- | :--- | :--- |
| **引擎内核** | `alxscpt`（AlxLib） | 字节码 VM、语法与类型系统、`&x` 引用参数、`@`/`eval` 反射、`.axp` 字节码编译、原生 `fwrap` / `anyptr` 绑定 |
| **基础扩展层** | `axc-core`（内置 15 模块） | `global` `io` `sys` `math` `vec` `lst` `map` `str` `regx` `bytes` `hash` `kv` `thd` `fs` `evt`，编译期注册为 `$` 前缀扩展 |
| **第一扩充区 · 工业与视觉** | `links/cv`、`links/cip` | **`cv`**：静态嵌入 OpenCV 4.14.0（147 算子、11 静态子域、`xform`/`Trace` 坐标溯源、调试器直览图像与矩阵）<br>**`cip`**：EtherNet/IP（CIP）工业 PLC 通信 |
| **通用连接与 AI 扩充** | `links/net`、`links/ollama` | **`net`**：原始 TCP / UDP 通信（接入引擎 yield 点）<br>**`ollama`**：本地 / 远程 Ollama HTTP API 客户端 |
| **IDE 与调试层** | `axc-gui` + `axc-runner` | Qt6 IDE（词法高亮、主题预设、内嵌 link 元数据补全、文件树看图、轻量终端）；独立 runner 进程（行/日志/条件断点、单步、快照、多线程调试、handle 视图） |

![AScript IDE：调试暂停、变量树与帧图像/边缘图双视图](doc/images/ide-debug.png)

![AScript IDE：顶层作用域的完整变量树、图像/矩阵与 trace 视图](doc/images/ide-debug-root.png)

## 架构

```mermaid
graph TB
    CLI["axc-cli"]
    GUI["axc-gui (Qt6)"]
    RUNNER["axc-runner"]
    CORE["axc-core (15 内置扩展)"]
    ENGINE["AlxLib alxscpt"]
    LINKS["links/*.so (cv / cip / net / ollama)"]
    CLI --> CORE --> ENGINE
    GUI -->|varmap 协议| RUNNER --> CORE
    ENGINE -. 运行时 link 加载 .-> LINKS
```

- **`axc-core`**：共享门面，负责创建 `alxscpt` 引擎并注册 15 组基础 `$` 扩展。
- **`axc-cli`**：进程内执行，支持运行、编译 `.axp`、格式化、AST 导出、交互式 REPL 与内嵌文档查询。
- **`axc-gui` / `axc-runner`**：GUI 不直接持有引擎，而是按会话拉起独立无 Qt 的 `axc-runner`，通过 `src/proto` varmap 协议完成执行、断点与变量/视图交互。
- **`links/`**：可选运行时原生插件（内置 SHA-256 校验的提示元数据），脚本用 `link "..." as ns;` 加载；Linux 位于 `bin/links/`，Windows 平铺于 `bin\`。

## 特性

- **动态类型与容器** — `int`（64 位）、`float`（double）、`bool`、`string`、`bytes`、`null`，以及 `vec`、`lst`、`map`
- **C/JS 风格语法** — `var` / `def` / `if` / `else` / `for` / `while` / `switch` / `try` / `catch` / `throw`
- **函数** — 默认参数、引用参数 `&x`、尾调用优化（TCO）、参数解包 `expr[]`
- **模块与原生链接** — `import "file.axc" as alias`（实例数据隔离）；`link "lib.so" as alias`（运行时加载原生库）
- **反射** — `@` 名称级间接引用，`eval()` 代码级反射
- **双通道扩展** — 编译期 `engine::set_extend()` 注册 `$` 扩展；运行时 `link` 插件复用同一套稳定 `fwrap` ABI
- **多线程** — `$thd_create` 启动隔离引擎实例，`$kv` 提供跨线程共享键值存储
- **字节码与项目** — 编译为 `.axp`（支持 `--embed` 自包含内联）；`.ax` JSON 管理多文件项目
- **图形 IDE 与调试** — 词法高亮、主题预设、原型感知补全、内置终端与看图器；独立进程调试器与 handle 视图

## 嵌入与扩展

宿主只持有 `engine` 一个对象：`exec()` 跑源码或 `.axp`，`compile()` 出产物（带版本校验，可脱离源码分发），`reset()` 回收一次运行的残留状态。

```cpp
#include "ascript.h"

using namespace alx::script;

engine* eng = engine::create();                  // 内核启动时没有任何 IO、没有任何扩展
eng->set_extend("$double", [](fwrap& _f) {       // native_func = void (*)(fwrap&)
    _f.freturn(_f[0].to<double>() * 2.0);
});

engine::result rst = eng->exec("demo.axc");      // demo.axc 里可以直接写 $double(21)
if (rst.error != error_type::NoError) {
    fprintf(stderr, "run failed: %s\n", error_type_name(rst.error));
}
delete eng;                                      // 非单例，调用方负责销毁
```

`fwrap` 是双向的：

| 方向 | 接口 |
| :--- | :--- |
| 脚本 → C++ | `f.size()` / `f[i]` 取参；裸变量名作实参时是脚本变量的别名，写回脚本可见 |
| C++ → 脚本 | `freturn(v)` 回值；`iload("a.b")` 取槽地址直接写；`call(fn, args)` 回调脚本函数；`raise(info)` 抛脚本异常 |
| C++ 对象 | `bind(rid, name, desc, view)` 以 `anyptr` 句柄交给脚本，布局对脚本不可见，调试器按 `desc` / `view` 渲染 |

`anyptr` 提供两种持有模式：`anyptr_ex<T>::make()` 为**实体**（脚本复制即克隆，天然隔离），`make_ref()` 为**引用**（共享计数，末位持有者析构）。任意 C++ 类型一次模板注册即可挂载，无需 IDL 或代码生成。

运行时插件（`link`）复用同一套接口，区别只在加载时机：

```js
link "net" as net;                               // 引擎 dlopen：alexis_script_load/create/release/unload
var s = net.open("tcp_client", "127.0.0.1:39731");
```

引擎单线程、不重入；一个实例一次跑在一个线程上，`$thd_create` 起的是独立引擎实例。

## 项目结构

```
AScript/
├── src/
│   ├── core/           # axc-core 共享库：引擎门面 + 15 个内置扩展 + link 元数据解析
│   │   └── impl/       # global io sys math vec lst map str regx bytes hash kv thd fs evt
│   ├── cli/            # axc-cli：运行 / 编译 / 格式化 / AST / REPL
│   ├── runner/         # axc-runner：一次会话一个进程，无 Qt
│   ├── proto/          # GUI ↔ runner 的 varmap 协议
│   └── gui/            # axc-gui：Qt6 Widgets IDE
├── links/              # 可选原生 link 插件：cv / cip / net / ollama
├── lib/alxlib/         # vendored AlxLib 头文件与文档（二进制从 release 取）
├── lib/opencv/         # 可选静态 OpenCV 4.14.0 构建说明
├── res/core/           # 编译期嵌入的 JSON / Markdown 文档
├── res/gui/            # Qt 资源：主题、图标、字体
├── test/               # CLI / runner / GUI / link 回归测试
├── tools/              # gen_res.py、md2js.py、pack_meta.py
├── doc/                # 开发者文档与 IDE 截图
├── msvc/               # Windows Visual Studio 工程
└── CMakeLists.txt
```

## 快速开始

### 下载预编译包（Linux x64）

从 [Releases](https://github.com/AlexisVon/AScript/releases) 下载对应包并用同目录 `.sha256` 校验：

- **动态完整包**（`ascript-1.2.0-linux-x64.tar.gz`）：含 `axc-gui`、`axc-cli`、`axc-runner`、`libaxc-core.so.2`、`alxlib/` 与全部 4 个 `links/`（`cv`/`cip`/`net`/`ollama`）。要求 `glibc >= 2.38`；运行 `axc-gui` 需系统已安装 Qt 6（`>= 6.4`，Core / Widgets / Svg）。
- **静态单文件 CLI**（`ascript-1.2.0-cli-static-linux-x64.tar.gz`）：独立 `axc-cli`，无 AlxLib / Qt 依赖（`glibc >= 2.38`）。

```bash
tar -xzf ascript-1.2.0-linux-x64.tar.gz && cd ascript-1.2.0-linux-x64
./axc-cli -e '$io_print("Hello, %1!\n", "world");'
./axc-gui
```

### 从源码构建

依赖：

| 依赖 | 版本 |
| :--- | :--- |
| C++ 编译器 | GCC / Clang（C++17） |
| CMake | ≥ 3.19 |
| Qt 6 | ≥ 6.4（Core, Widgets, Svg；仅 GUI；Windows 用 6.8.3 MSVC 2022 包验证） |
| Python 3 | 资源与 link 元数据编译 |
| OpenCV | 4.14.0（可选，仅 `links/cv`） |

AScript 链接 AlxLib 共享库。从 [AlxLib v2.2.0](https://github.com/AlexisVon/AlxLib/releases/tag/v2.2.0) 下载 Linux 包，校验后解包到 `lib/alxlib/`：

```bash
# 在仓库根目录，将 AlxLib 包与 .sha256 放到当前目录
sha256sum -c AlxLib-2.2.0-linux-x64-gfa9c1f4.tar.gz.sha256
tar -xzf AlxLib-2.2.0-linux-x64-gfa9c1f4.tar.gz -C lib/alxlib --strip-components=1
mkdir -p bin/alxlib && cp -a lib/alxlib/bin/. bin/alxlib/

cmake -B build -DASCRIPT_OPT_LEVEL=2
cmake --build build -j7

# 冒烟：应打印 ok
./bin/axc-cli -e '$io_print("ok\n");'
```

产物输出到 `bin/`：`axc-cli`、`axc-gui`、`axc-runner`、`libaxc-core.so`、`bin/alxlib/*.so`；加 `-DBUILD_LINKS=ON` 会同时生成 `bin/links/*.so`。没有 Qt 时可加 `-DBUILD_GUI=OFF` 只编 CLI 与 runner。

### Windows / MSVC

使用 `msvc/AScript.slnx`（Visual Studio 2022，x64）：

- 安装 Qt VS Tools 与 Qt 6.8.3 MSVC 2022 64-bit（`AxcGui` 需 `core;gui;widgets;svg`）。
- 将 AlxLib Windows 发行包解压至 `lib/alxlib/`（`lib/*.lib` 供链接，`bin/*.dll` 放至 `bin\` 运行）。
- `msvc/` 含 `AxcCli`、`AxcCore`、`AxcGui`、`AxcRunner` 及 `Cip`、`Cv`、`Net`、`Ollama` 四个 link 工程；`Cv` 使用静态 OpenCV 树 `lib/opencv/win-x64/`（见 [`lib/opencv/README.md`](lib/opencv/README.md)）。
- Windows 沿用平铺布局，所有 DLL 与 link 模块（`Cip.dll` / `Cv.dll` / `Net.dll` / `Ollama.dll`）统一输出到 `bin\`。

### CMake 选项

| 选项 | 默认 | 说明 |
| :--- | :--- | :--- |
| `BUILD_CLI` | `ON` | 构建 `axc-cli` |
| `BUILD_GUI` | `ON` | 构建 Qt6 GUI |
| `BUILD_RUNNER` | `ON` | 构建 `axc-runner` |
| `BUILD_LINKS` | `OFF` | 构建 `links/*.so`（`cv` 需要静态 OpenCV 4.14.0） |
| `BUILD_REPLAY` | `OFF` | 构建 `axc-replay` 协议测试驱动 |
| `BUILD_GUI_TESTS` | `OFF` | 构建 Qt session 与 hint 测试 |
| `CLI_STATIC` | `OFF` | CLI 静态链接核心与 AlxLib（发布单文件 CLI 用） |
| `ASCRIPT_OPT_LEVEL` | `2` | 优化级别（0/1/2/3） |
| `ASCRIPT_SPLIT_DEBUG` | `OFF` | 分离 `.debug` 符号 |

### 运行与 CLI 选项

产物自带干净的 `$ORIGIN` / `$ORIGIN/alxlib` `RUNPATH`，直接运行无需设置 `LD_LIBRARY_PATH`。

| 选项 | 说明 |
| :--- | :--- |
| `<file.axc>` / `<proj.ax>` | 运行脚本或项目（默认模式） |
| `-c` | 编译为 `.axp`（默认 `<file>.axp` 或 `.ax` 的 `out` 目录） |
| `-o <path>` | 编译输出路径（配合 `-c`） |
| `--embed` | 自包含编译：内联全部 import（配合 `-c`） |
| `-x` | 执行源码或 `.axp` |
| `-j` | 打印 AST |
| `-f` / `--fmt` | 格式化源码 |
| `-e <code>` | 执行内联代码（可配合 `-c` / `-j`） |
| `-i` | 交互式 REPL |
| `-p <dir>` | 追加搜索路径（可重复） |
| `--ret` | 打印脚本返回值 |
| `-v` | 打印引擎兼容版本（`axc-1.0.0`） |
| `--doc [regex]` | 打印扩展函数手册（正则过滤） |
| `--toc [regex]` | 仅列出扩展函数名 |
| `--lang [regex]` | 打印内嵌语言参考（正则过滤章节） |
| `--overflow-check` | 开启整数溢出检测 |
| `--max-stack N` | 最大栈深（0 = 不限） |
| `--max-vecfill N` | 单条语句的填充上限 |
| `--debug` / `--no-debug` | 记录 / 忽略位置信息（影响 trace 行号） |
| `--hook` / `--no-hook` | 开启 / 关闭 trap 断点打印 |

```bash
./bin/axc-cli script.axc                       # 运行
./bin/axc-cli -c script.axc                    # 编译为 .axp
./bin/axc-cli -x script.axp                    # 执行字节码
./bin/axc-cli -j script.axc                    # 打印 AST
./bin/axc-cli -e 'return 1 + 2;' --ret         # 打印返回值
./bin/axc-cli -i                               # REPL
./bin/axc-cli --doc str_                       # 扩展函数手册
./bin/axc-cli --lang                           # 语言参考
./bin/axc-gui [script.axc | myproject.ax]      # 启动 Qt6 IDE
```

项目文件 `myproject.ax`（相对路径按 `.ax` 所在目录解析）：

```json
{ "name": "myproject", "main": "main.axc", "path": ["lib"] }
```

| 键 | 说明 |
| :--- | :--- |
| `main` | 必需，入口脚本 |
| `name` | 显示名，缺省取 `.ax` 文件名 |
| `out` | 编译输出目录（空 = 每次选择） |
| `path` | `import` / `link` 搜索路径数组 |
| `docpath` | 仅 IDE 补全用的提示目录 |
| `hint` | hint JSON 文件 |
| `engine` | 引擎参数对象（CLI 参数可覆盖） |
| `hook` / `hook_freq` | 调试 hook 开关与频率 |

![AScript IDE：编辑器、调试面板、输出与性能](doc/images/ide.png)

### 语言速览

```js
def greet(name = "World") {
    return "Hello, " + name + "!";
}

// 引用参数：直接修改调用方变量
def inc(&x) { x = x + 1; }
var n = 41;
inc(n);
$io_print("%1, n = %2\n", greet("AScript"), n);

// 容器与遍历
var fruits = vec["apple", "banana", "cherry"];
for (var f : fruits) {
    $io_print("%1\n", f);
}

// 多线程与异常处理
var tid = $thd_create("$io_print(\"Hello from thread!\\n\");");
$thd_join(tid);

try {
    var x = int("not_a_number");   // 非数字抛异常
} catch (e) {
    $io_print("Error: %1\n", e);
}
```

几个特色语法：

```js
// $ 前缀：宿主注册的扩展函数，与脚本自身命名空间隔离
$io_print("sqrt(144) = %1\n", $math_sqrt(144));

// expr[]：将容器展开为实参（仅限末尾实参位）
def add3(a, b, c) { return a + b + c; }
$io_print("%1\n", add3([1, 2, 3][]));                     // vec 按序展开
$io_print("%1\n", add3(map{"c": 3, "a": 1, "b": 2}[]));   // map 按参数名匹配

// @ 反射：按字符串名称调用函数
def add(a, b) { return a + b; }
def mul(a, b) { return a * b; }
var op = map{"+": "add", "*": "mul"}["*"];
$io_print("%1\n", @op(3, 4));                             // 12
```

### 测试

```bash
bash test/cli/test.sh          # CLI / 语言 / 容器 / 线程
bash test/runner/run.sh        # 需 -DBUILD_REPLAY=ON
bash test/gui/run.sh           # 需 -DBUILD_GUI_TESTS=ON
bash test/cli/libpaths/run.sh  # {script} 与 axp search_paths
bash test/cli/cip/run.sh       # EtherNet/IP，无需硬件
bash test/cli/net/run.sh       # 原始 TCP/UDP，无需硬件
bash test/cli/cv/run.sh        # 需 -DBUILD_LINKS=ON 与 OpenCV
```

### 文档

- 语言参考：[`res/core/lang.md`](res/core/lang.md)（中文，编译期内嵌；`./bin/axc-cli --lang [regex]`）
- 扩展函数手册：`./bin/axc-cli --doc [regex]`（`--toc` 仅列名字）
- 库路径与 `.axp` 搜索路径：[`doc/library-paths.md`](doc/library-paths.md)
- 调试器 handle 视图协议：[`doc/view-protocol.md`](doc/view-protocol.md)
- 提示补全契约：[`doc/hint-contract.md`](doc/hint-contract.md)

### 安全边界

AScript 是开发与编排工具，**不是沙箱**。脚本可通过 `$sys_exec`、`$fs_*` 及 `link` 插件访问宿主机、文件系统与网络。需要在受限沙箱中执行不可信脚本时，请使用 [AlxRun](https://github.com/AlexisVon/AlxRun)。

## 相关项目

四个仓库，同一内核：

| 仓库 | 定位 |
| :--- | :--- |
| **[AlxLib](https://github.com/AlexisVon/AlxLib)** | 底层基础设施库：基础类型、加密、压缩、网络、SQLite 与 `alxscpt` 引擎源头 |
| **[AlxScpt](https://github.com/AlexisVon/AlxScpt)** | 从 AlxLib 抽离的零外部依赖 C++11+ 引擎：单头文件 `ascript.h`、内嵌 LZ4、`.axp` + AES-256-GCM |
| **[AlxRun](https://github.com/AlexisVon/AlxRun)** | 构建在 AlxScpt 上的编译期闭合 MCP 沙箱：无 shell、无网络、无子进程 |
| **[AScript](https://github.com/AlexisVon/AScript)** | AlxLib `alxscpt` 的扩展运行时封装与 Qt6 IDE / 调试器：内置 15 组基础扩展，首推工业视觉与 PLC（`cv`/`cip`）并含网络与 AI（`net`/`ollama`）插件 |

## 许可

MIT License. Copyright (c) 2026 AlexisVon.

第三方组件与许可全文见 [THIRD-PARTY.md](THIRD-PARTY.md) 与 [`licenses/`](licenses/)；AlxLib 自身清单位于 `lib/alxlib/THIRD-PARTY.md`。
贡献前请阅读 [CONTRIBUTING.md](CONTRIBUTING.md) 并签署 DCO。
