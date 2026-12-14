# AScript 全局提示词与元信息统一契约 (Hint Contract v1)

本文档定义 AScript 中所有代码补全、参数签名提示、悬停文档、语法高亮词表与侧边栏手册共享的元信息 JSON 规范与解析路由约定。

## 1. 设计原则

1. **单一数据源（Single Source of Truth）**：所有内置语言词表（`keywords.json`）、宿主 `$ext` 扩展（`res/core/*.json`）、外部动态库插件（`links/*/*.json`）以及编译产物 `.axp` 内嵌 `hint` 均遵循同一套 JSON Schema，由 `DocModel` 统一解析。
2. **按需激活（Capability-by-Presence）**：IDE 不针对具体插件或模块硬编码任何特殊分支；只要元信息声明了静态子域、动态原型、参数枚举、括号形态或工厂生成规则，对应提示能力即自动启用。
3. **编译期校验**：`tools/gen_res.py` 在生成 `src/core/res.cpp` 时对所有资源 JSON 做 Schema 校验，不合规范直接报错失败。

---

## 2. 顶层 JSON Schema

所有元信息文件均为一个 JSON Object，顶层字段全部可选，按需组合：

```json
{
  "keywords":   { "<name>": [ KeywordForm, ... ] },
  "literals":   { "<name>": LiteralDef },
  "builtins":   { "<name>": [ Overload, ... ] },

  "functions":  { "<name>": [ Overload, ... ] },
  "defines":    { "<name>": DefineDef },
  "variables":  { "<name>": VariableDef },

  "areas": {
    "<static_area>": AreaDef,
    "*":             AreaDef
  },
  "prototypes": {
    "<proto_name>":  AreaDef
  },

  "search_paths": [ "..." ]
}
```

> 保留字段：`search_paths` 由 `.axp` 打包器自动注入，供运行时解析依赖路径，`DocModel` 忽略该字段。

### 2.1 `Overload`（`builtins` 与 `functions` 共用）

```json
{
  "desc": "一句话功能说明",
  "brackets": "()",
  "param": [
    {
      "key": "mode",
      "type": "string",
      "optional": true,
      "default": "color",
      "ref": false,
      "desc": "参数说明",
      "enum": ["a", "b"]
    }
  ],
  "ret": { "type": "bool", "desc": "返回值说明" },
  "spawn": { "proto": "xform", "arg": 0 }
}
```

- `desc` (`string`, 可选)：该重载的功能说明。
- `brackets` (`string`, 可选，默认 `"()"`): 仅允许 `"()"`、`"[]"`、`"{}"`，决定回车补全时的括号形式（例如 `vec`/`lst` 为 `"[]"`，`map` 为 `"{}"`）。
- `param` (`array<Param>`, 可选)：参数列表。
  - `key` (`string`, 必填)：参数名；以 `...` 结尾表示变参；以 `&` 开头等价于 `"ref": true`。
  - `type` (`string`, 可选)：类型字符串（如 `"int"`、`"string|int"`）。
  - `optional` (`bool`, 可选，默认 `false`)：是否可选参数。
  - `default` (任意 JSON 标量/数组/对象, 可选)：默认值。
  - `ref` (`bool`, 可选，默认 `false`)：是否引用传参。
  - `desc` (`string`, 可选)：参数说明。
  - `enum` (`array<string | {"value": string, "desc"?: string}>`, 可选)：字符串实参枚举候选项。
- `ret` (`{"type": string, "desc"?: string}`, 可选)：返回值声明。
- `spawn` (`{"proto": string, "arg": int}`, 可选)：声明该函数为动态实例工厂——调用时以第 `arg` 个实参（0-based）为实例名，在当前插件命名空间下创建一个类型为 `prototypes.<proto>` 的动态子域。

### 2.2 `KeywordForm` / `LiteralDef` / `DefineDef` / `VariableDef`

- `KeywordForm`：`{ "sig": string, "desc"?: string }` —— 语法结构模板，`call = false`（回车仅插入关键字本身）。
- `LiteralDef`：`{ "type"?: string, "desc"?: string }` —— 字面量常量，`call = false`。
- `DefineDef`：`{ "type"?: string, "value"?: any, "desc"?: string }` —— 常量定义，`call = false`。
- `VariableDef`：`{ "type"?: string, "desc"?: string }` —— 导出变量，`call = false`。

### 2.3 `AreaDef`（静态 `areas.<name>`、动态 `prototypes.<proto>`、兼容 `areas["*"]` 共用）

```json
{
  "desc": "子域或动态原型的一句话描述",
  "functions": { ... },
  "defines":   { ... },
  "variables": { ... }
}
```

- **静态具名子域**（`areas.<name>`，`<name> != "*"`）：插件加载即存在的固定命名空间（如 `cv.draw`、`cv.shape`）。
- **动态原型**（`prototypes.<proto>`）：运行期经由带 `spawn` 声明的工厂函数动态创建的实例类型（如 `cv.xform("r1", img)` 创建 `xform` 原型的实例 `cv.r1`）。
- **兼容通配符**（`areas["*"]`）：兼容未声明 `prototypes`/`spawn` 的旧版插件。

---

## 3. 三层词法隔离约定（L1 / L2 / L3）

编辑器补全由独立轻量化词法扫描器 `HintLexer` 驱动，按触发形态严格隔离：

| 层级 | 触发词法形态 | 元数据来源 | 隔离规则 |
| :--- | :--- | :--- | :--- |
| **L1** | 顶层裸标识符（无 `.` 且不以 `$` 开头） | `keywords`、`literals`、`builtins` + 当前文档局部符号（`def`/`var`/参数/`link`/`import` 别名） | 绝不混入 `$ext`（L2）或插件内部函数（L3） |
| **L2** | `$` 引导的标识符前缀 | `core::document()` 中的 `defines` + `functions` | 绝不混入 L1 关键字或 L3 插件符号 |
| **L3** | `<ns>.` 或 `<ns>.<seg>.` 链式访问 | `HintProvider` 加载的 `link` `.json` / `import` `.axp` / `.axc` | 严格限定在 `<ns>` 对应文档内 |

---

## 4. L3 链式补全与路由规则

执行 L3 查询时，基于光标位置之前的 Token 流扫描两项状态：
- **`bound_areas`**：记录经字符串字面量调用工厂函数创建、且尚未被 `remove <ns>.<name>` 销毁的 `实例名 → proto` 映射。
- **`has_dynamic_spawn`**：记录光标前是否存在任意 `spawn` 工厂调用，其第 `arg` 个实参区间**不是单一字符串字面量**（如变量或拼接表达式）。

### 4.1 一级补全（`<ns>.`）

1. 顶层 `functions` / `defines` / `variables`；
2. 静态具名子域 `areas.<name>`（`call = false`，`sig = "area"`，`desc = shortDesc(area.desc)`）；
3. **严格排除** `prototypes` 名称与 `areas["*"]`；
4. 可选列出 `bound_areas` 中当前活跃的字面量实例名（`call = false`，`sig = proto`）。

### 4.2 二级补全与符号解析（`<ns>.<seg>.`）

按优先级顺序匹配（命中即返回，补全 / 签名高亮 / 枚举补全 / Hover 共用同一路由）：

| 优先级 | 条件 | 返回目标 |
| :---: | :--- | :--- |
| **P1** | `seg` 命中静态 `areas.<seg>` | `areas.<seg>` 成员 |
| **P2** | `bound_areas` 中存在 `seg → proto` 且 `prototypes.<proto>` 存在 | `prototypes.<proto>` 成员 |
| **P3** | `has_dynamic_spawn == true` | 该文档所有 `prototypes` 成员并集（含兼容 `areas["*"]`） |
| **P4** | `has_dynamic_spawn == false` 且存在兼容 `areas["*"]` | `areas["*"]` 成员 |
| **P5** | 以上均未命中 | 空列表 `[]` |

---

## 5. 各消费方一致行为

- **`ScriptEditor` 补全**：L1/L2 直接消费 `DocModel` 解析后的 `m_baseDoc`，不再单独解析 `keywords.json`；回车补全根据 `Overload.brackets` 插入 `()` / `[]` / `{}`。
- **`ScriptEditor` 签名高亮与枚举补全**：统一支持 `builtins`（L1）、`$ext`（L2）、`link`/`import`（L3）。
- **`AsHighlighter` 语法高亮**：直接从 `core::document()` 的 `keywords` / `literals` / `builtins` 键集生成高亮规则，消除代码内词表硬编码。
- **`LangRefDock` 文档树**：静态子域显示为 `area: <name>`，动态原型显示为 `dynamic: <proto>`（单独分组，便于查阅实例化对象方法），兼容通配符显示为 `area: *`。
