# Alexis Script Language Reference

The built-in scripting language of AScript (underlying engine AlxLib 2.2.0). This document describes the language itself and the extension functions provided by AScript (`$io_xxx` / `$sys_xxx` / `$math_xxx`); the engine C++ interface and host API are outside the scope of this document.
<div style="page-break-after: always;"></div>

---

# 1. Getting started

```js
var name = $io_input();
$io_print("Hello, %1!\n", name);
```

Run:

```bash
AScript file.axc             # execute a file
AScript -c file.axc          # compile to .axp
AScript -x file.axp          # execute the compiled product
AScript -j file.axc          # print AST
```

**Comments**: `//` line comment, `/* */` block comment (not nestable).

```js
// line comment
var x;  // trailing comment
/*
   block comment
   multiple lines
*/
```

<div style="page-break-after: always;"></div>

---

# 2. Keywords + operator precedence

## 2.1 Full keyword table

19 base keywords + 5 constants + 14 builtin function names (reserved, not usable as identifiers):

```
var    def    if     else   while  for
break  continue  return  import  link  as
try    catch  throw  switch  case   default
remove
true   false  null   nan    inf
```

Builtin function names (reserved words; forbidden as variable / function / parameter / `as` alias):

```
int   float  string  bool   bytes  vec    map
lst   type   env    here   eval   trap   yield
```

`$xxx` extension functions (registered by AScript): `$io_print` `$io_input` `$io_fread` `$io_fwrite` `$io_tojs` `$io_fmjs` `$sys_exec` `$sys_datetime`, and the `$math_xxx` family — the `$`-prefixed namespace never collides with user functions; an unregistered `$xxx` is a compile-time error in the normal compile path (code compiled at run time by `eval` / `@` parses with no host tables, so there an unregistered `$xxx` is a run-time `NameError`). See §9.1/§9.2 for the full list.

`map` is a keyword that doubles as the conversion function name, and is not usable as an identifier. `{ }` is always a code block; dictionaries use `map{}`. `[...]` can be used bare (defaults to vec) or spelled explicitly as `vec[...]` / `lst[...]`.

## 2.2 Operator precedence

| Level | Operators | Associativity |
|:----:|--------|:-----:|
| 1 | `,` | left |
| 2 | `= += -= *= /= %= <<= >>= &= \|= ^=` | right |
| 3 | `?:` | right |
| 4 | `\|\|` | left |
| 5 | `&&` | left |
| 6 | `\|` | left |
| 7 | `^` | left |
| 8 | `&` | left |
| 9 | `==` `!=` | left |
| 10 | `<` `>` `<=` `>=` | left |
| 11 | `<<` `>>` | left |
| 12 | `+` `-` | left |
| 13 | `*` `/` `%` | left |
| 14 | `++` `--` `!` `~` `+` `-` (unary) | right |
| 15 | `@` `remove` (prefix) | `remove` right (operand = full suffix chain, containers & link areas only); `@` = primary + dot chain (`[]` / `++` / `--` apply after the read, §10.1; no bare `@@`) |
| 16 | `++` `--` `.` `..` `[]` `()` (postfix) | left |

`^` at level 7 is bitwise XOR between two operands; in operand position — at the head of a chain, where no left operand exists — the same token is the **activation anchor** (§13.3): `^x`, `^^x`. The position decides; there is no other `^` form.

<div style="page-break-after: always;"></div>

---

# 3. Basic types

| Type | Description |
|------|-------------|
| `int` | 64-bit signed integer |
| `float` | double-precision floating point |
| `bool` | boolean `true` / `false` |
| `string` | UTF-8 string |
| `bytes` | byte array (byte values readable and writable, §3.7) |
| `null` | null value |

## 3.1 int

64-bit signed integer, equivalent to C `long long`, range `[-9223372036854775808, 9223372036854775807]`.

```js
var x = 42, y = -1;
// hexadecimal / octal / binary
var hex = 0xFF, oct = 0o77, bin = 0b1010;
```

> `-9223372036854775808` (INT64_MIN) cannot be written directly (same as C/C++), the absolute-value part overflows. Use `-9223372036854775807 - 1` instead.

## 3.2 float

64-bit IEEE 754 double-precision floating point, equivalent to C `double`.

```js
var pi = 3.14;
var sci = 1e5;
var small = 1.5e-3;
```

## 3.3 bool

```js
var flag = true;
var off = false;
```

> bool is a distinct type: it cannot be compared with int (`true == 1` → TypeError) and cannot take part in bitwise operations (`true & true` → TypeError). Emphatically "bool is not int".

## 3.4 string / char literal

```js
var s = "hello";           // double quotes — a byte string; " inside must be escaped as \"
var esc = "line1\nline2";  // escape sequences
var c = 'A';               // single quotes — exactly one Unicode code point, evaluates to int (65)
var nl = '\n';             // escapes decode to a code point (10)
var raw = `raw \n "a" 'b'`;  // raw string — no escapes, may span lines
```

**string** (`"..."`): a byte string. Escape sequences: `\t` `\r` `\n` `\\` `\'` `\"` `\0` `\xNN`, where `\xNN` is the single byte 0xNN. A string containing a `'` needs no escape.

**char literal** (`'...'`): exactly one Unicode code point, evaluating to its `int` value — `'A'` = 65, `'é'` = 233, `'你'` = 20320, `'𝄞'` = 119070. The code point may be written directly as a UTF-8 character (validated) or as an escape; in a char literal `\xNN` means code point U+00NN (`'\xE9'` = 233, unlike the byte 0xE9 in a string). Empty (`''`), more than one code point, and invalid UTF-8 are compile errors. An unknown escape drops the backslash and keeps the byte that follows, the same byte-wise rule as in `"..."` (`'\q'` = 113); a backslash before a multi-byte character is not an escape but two characters, and a char literal is exactly one, so it is rejected.

**raw string** (`` `...` ``): characters inside the backticks are kept verbatim, no escape processing, may span multiple lines. Suited to regexes, embedded JSON, and text with many backslashes.

## 3.5 null

```js
var x;
$io_print(x);  // → null
```

## 3.6 nan / inf

```js
var x = nan;
var y = inf;
$io_print(string(nan == nan));  // false — NaN is not equal to itself
$io_print(string(inf == inf));  // true
$io_print(type(nan));  // → "float"
$io_print(type(inf));  // → "float"
```

- `nan`: IEEE NaN, not equal to itself (`nan != nan` is true), contaminates by propagation (`nan + 1` = `nan`)
- `inf`: IEEE positive infinity, `inf + 1` = `inf`, `inf > any finite number` is true
- `float("inf")` / `float("+inf")` / `float("-inf")` / `float("nan")`: explicit string conversion allowed
- inf/nan produced by overflow, such as `float("1e999")` → ConvError
- `string(inf)` → `"inf"`, `string(nan)` → `"nan"`, `float`↔`string` closes the loop

## 3.7 bytes

Passive type: no literal syntax, produced only by conversion functions.

```js
bytes("hello")              // raw copy
bytes("hello", "utf8")      // encode with encoding
bytes("48656C6C6F", "hex")  // decode hex
bytes("SGVsbG8=", "base64") // decode base64
```

Supported encodings: `utf8` / `utf8bom` / `gbk` / `utf16` / `utf16le` / `utf16lebom` / `utf16be` / `utf16bebom` / `hex` / `base64`. Case and separator words in an encoding name are arbitrary — the name is first folded to "alphanumerics only + lowercase" and then matched, so `UTF-8` / `utf8` / `utf_8` / `utf 8` are equivalent; bare `utf16` = `utf16le` (no BOM). Unknown name → `ConvError`; the error reports the 3 nearest candidates plus every legal name. Decoding (`hex`/`base64`/`utf16` etc.) is permissive: malformed sequences yield empty/truncated/replacement output rather than throwing.

Operator restrictions: only `==` / `!=` byte-wise comparison is supported; every other operator → `TypeError`. `[]` indexing/assignment is supported, with elements as byte values (int 0-255), following the same rules as string (§6.3).

```js
var b = bytes("abc");
b == bytes("abc")    // true
b == bytes("xyz")    // false
b + 1                // TypeError
b[0]                 // 97 — byte value
b[0] = 122;          // write int byte
type(b)              // "bytes"
bool(bytes())        // false (empty)
```

## 3.8 Truthiness rules

**Control flow** (`if`/`while`/`for`/`&&`/`||`/`!`/`?:`) accepts the following types:

| Type | truthy | falsy |
|------|--------|-------|
| `bool` | `true` | `false` |
| `int` | non-zero | `0` |
| `float` | non-zero | `0.0` |

`string`, `bytes`, `vec`, `map`, `lst`, `null` **cannot be used directly in control flow**; they need an explicit `bool()` conversion. The truthiness rules of `bool()`:

- non-empty string → true, empty string → false
- non-empty bytes → true, empty bytes → false
- non-empty vec / map / lst → true, empty container → false
- `null` → false

> Design intent: numeric `0`=falsy is a cross-language consensus, so it is supported directly. string/bytes truthiness is a simple, unambiguous non-emptiness test. `bool→string→bool` closes the loop: `string(true)` → `"true"`, `bool("true")` → `true`. string/bytes → bool never throws.

## 3.9 Literal syntax

| Type | Examples |
|------|----------|
| integer | `123` `0xFF` `0o77` `0b1010` |
| float | `3.14` `1e5` `1.5e-3` |
| string | `"hello"` `"esc\n"` `` `raw str` `` |
| char literal | `'A'` `'\n'` `'你'` (evaluates to int) |
| boolean | `true` `false` |
| null value | `null` |
| special float | `nan` `inf` |

Identifier: `[a-zA-Z_][a-zA-Z0-9_]*`, may not collide with a keyword.

<div style="page-break-after: always;"></div>

---

# 4. Container types

## 4.1 vec

Dynamic array, `[...]` or `vec[...]` literal, contiguous memory.

```js
var v = [1, 2, 3];
v = vec[1, 2, 3];            // explicit vec
v[0] = 99;
$io_print(string(v[-1]));    // → 3 (back element, negative index)
```

## 4.2 lst

Linked list, `lst[...]` literal, O(n) traversal and read/write at any position (avoid random indexing on large lst), for-each traversal.

```js
var l = lst[1, 2, 3];
l = lst([1, 2, 3]);          // vec → lst
$io_print(string(l[0]));     // → 1
for (var x : l) { $io_print(string(x)); }
```

## 4.3 map

Key-value pairs, `map{}` literal. `{ }` is always a code block. A key must be a string; a non-string throws TypeError.

```js
var d = map{"key": "value", "n": 1};
d["new"] = 42;
$io_print(string(d.key));     // dot access
$io_print(string(d["key"]));  // index access
```

## 4.4 fill syntax

`vec[...]`, `lst[...]` and bare `[...]` all support fill syntax:

```js
[0:5]        // five 0s
vec[:5]      // five nulls
lst[1:3]     // [1, 1, 1]
[1,2,3:3]    // [1, 2, 3, 3, 3] — fill suffix
```

- `[val:N]` — N copies of val
- `[:N]` — N copies of null
- `[..., last:N]` — take the last element as val, pad out to N copies
- The run-time count is bounded by the engine's resource limit (default 0 = unlimited); exceeding it throws `ResourceError`. In AScript, enable and adjust it with `--max-vecfill N`

<div style="page-break-after: always;"></div>

---

# 5. Type conversion matrix

## 5.1 Conversion functions

> **null default value**: every conversion function returns the type's default value for a null input (`int→0`, `float→0.0`, `string→""`, `bool→false`, `bytes→empty`, `vec/lst→[]`, `map→{}`). The same holds for argument-less calls (`int()`, `float()`, etc.).

```js
int(v)
float(v)
string(v)
bool(v)     // never throws
bytes(v)
bytes(v, enc)
vec(v)
map(v)
lst(v)
```

- **Argument count**: `int`/`float`/`bool`/`vec`/`lst`/`type`/`env` take at most one argument; `bytes` at most two; `map` takes one argument or key/value pairs (`map(k, v, ...)`, a dangling key is an `ArgError`); `string`'s base/precision/encoding forms take exactly two, and only its format form `string(fmt, args...)` is variadic. An extra argument is an `ArgError` and is **not evaluated**. A builtin call admits no spread — `type(v[])` is a `TypeError` (`spread [] is not a value`); `[]` belongs to a script def's arguments.

| Function | Description |
|----------|-------------|
| `int(v)` | → int, string accepts `0x`/`0o`/`0b` prefixes; null→0 |
| `float(v)` | → float, string accepts `"inf"`/`"nan"` etc., overflow throws ConvError; null→0.0 |
| `string(v)` | → string, double goes through `%.6f`, trailing zeros trimmed with one digit kept (3.14→`"3.14"`, 2.0→`"2.0"`), `\|v\| < 5e-7` uses `%g` (1e-7→`"1e-07"`); null→"" |
| `bool(v)` | → bool; never throws for the listed types (anything else, link/import instances included, → `ConvError`) |
| `bytes(v)` | → bytes, raw copy (string → byte copy); null→empty bytes |
| `bytes(v, enc)` | → bytes, convert by encoding (utf8/gbk/hex/base64 etc., name folding rule in §3.7) |
| `vec(v)` / `map(v)` / `lst(v)` | → corresponding container, failure ConvError; null→empty container |

**string overloads** (formatting, not basic conversions):

```js
string(int, base)       // base conversion, base: 2/8/10/16
string(double, prec)    // precision control, prec=0→integer
string(fmt, args...)    // format string %1 %2 ..., %% emits a literal %
string(bytes, enc)      // bytes to string by encoding (utf8/gbk decode; hex/base64 encode as text)
```

## 5.2 Conversion matrix

| Source \ Target | `int` | `float` | `bool` | `string` | `bytes` | `vec` | `map` | `lst` |
|-----------|-------|---------|--------|----------|---------|-------|-------|-------|
| **int** | itself | promote | ≠0 | to_string | TypeErr | [int] | ConvErr | [int] |
| **float** | truncate | itself | ≠0.0 | `%.6f` trim zeros, keep 1 digit | TypeErr | [float] | ConvErr | [float] |
| **bool** | 1/0 | 1.0/0.0 | itself | "true"/"false" | TypeErr | [bool] | ConvErr | [bool] |
| **string** | strict int | strict float | !empty() | itself | raw/enc | per-char | ConvErr | per-char |
| **bytes** | ConvErr | ConvErr | !empty() | raw/enc | TypeErr | ConvErr | ConvErr | ConvErr |
| **vec** | s1_recur | s1_recur | !empty() | int→UTF-8 / str→join | TypeErr | itself | ConvErr | copy |
| **map** | ConvErr | ConvErr | !empty() | ConvErr | TypeErr | ConvErr | itself | ConvErr |
| **lst** | s1_recur | s1_recur | !empty() | int→UTF-8 / str→join | TypeErr | copy | ConvErr | itself |
| **null** | 0 | 0.0 | false | "" | empty bytes | [] | {} | [] |

- **UTF-8 encode/decode**: string→vec/lst decodes the UTF-8 bytes into Unicode code point integers (`vec("你好")` → `[20320, 22909]`). vec/lst→string: all-int encodes each int as a code point into UTF-8 bytes (`string([20320, 22909])` → `"你好"`); all-string concatenates. An invalid UTF-8 sequence or an illegal code point → `ConvError`
- **s1_recur**: when size==1, recursively convert the single element
- string→bool / bytes→bool: non-empty = true, empty = false. Never throws
- **null default value**: `int(null)→0`, `float(null)→0.0`, `string(null)→""`, `bool(null)→false`, `bytes(null)→empty bytes`, `vec(null)→[]`, `map(null)→{}`, `lst(null)→[]`. Every argument-less conversion (`int()`, `float()` etc.) likewise returns the type's default value

## 5.3 type()

```js
type(42);        // "int"
type(3.14);      // "float"
type("hello");   // "string"
type(true);      // "bool"
type(bytes());   // "bytes"
type(null);      // "null"
type([1,2]);     // "vec"
type(lst[]);     // "lst"
type(map{});     // "map"
```

A value can also be a **handle** (produced only by the engine and the host) — a script holds one when it reads an `import`/`link` alias (§11.3) or an object handed over by a host extension. `type()` names the engine's own handle kinds:

| Value | `type()` |
|-------|----------|
| import / link entity handle (ordinary value, see §11.3) | `"import"` / `"link"` |
| AScript host handles: `$fs_open` streams / `$thd_create` thread | `"ostream"` / `"istream"` / `"thread"` |
| other host handles (such as objects wrapped by link modules) | `"handle"` |
| empty handle (holds no object) | `"null"` |

At most one argument: `type(a, b)` is an `ArgError` (and `b` is not evaluated); `type()` with no argument answers `"null"` (consistent with other argument-less calls). Any expression that **is a value** is a fine argument — `type(f())`, `type(a[0].b)` (a callable is still refused, see below).

**Functions are not values** — reading one (including as an argument to `type()`) is refused directly (`TypeError: function cannot be read as a value`), so no name answers for it; call it instead (directly, through `@`, or by the name in its table).

Everything the script layer has no name of its own for — objects handed over by the host, or variant types not modeled by the script layer (only the host can pass them in: 32-bit float, unsigned integers, `std::vector<T>`) — consults the host's type-naming callback first (`engine::set_type_ex`, installed by AScript, yielding the names in the table above); an empty answer or no callback installed gives `"unknown"`. A `null` value and an empty handle both answer `"null"`, i.e., **empty reads as null, not as "unknown"**.

> `type`, `int`, `float`, `string`, `bool`, `bytes`, `vec`, `map`, `lst`, `env`, `here`, `eval`, `trap`, `yield` are all reserved words and cannot be used as variable names, function names, parameter names, or `as` aliases; `$xxx` extension function names are registered by the host and are not reserved words.

## 5.4 JSON encode/decode

AScript provides `$io_tojs` / `$io_fmjs` (see §9.1):

```js
$io_tojs(v)          // → pretty JSON
$io_tojs(v, true)    // → compact JSON
$io_fmjs(s)          // JSON → value (returns null on failure)
```

<div style="page-break-after: always;"></div>

---

# 6. Variables and access

## 6.1 var declaration (optional initialiser supported)

```js
var x;               // declare x, initialised to null
var y = 42;          // declare and initialise
var a = 1, b, c = 3; // mixed: a=1, b=null, c=3
```

- `var` **forces a new variable in the current scope**; if the name already exists (variable/function/namespace) → `NameError`
- The initialiser expression is optional: no `=` → defaults to `null`; with `=` → the right-hand expression is evaluated and assigned
- In one `var` declaration each name independently decides whether it is initialised
- `for (var i = 0; ...)` and `for (var x : expr)` support the optional initialiser the same way

```js
var x;      // declaration (forced new, conflict checked), x = null
var y = 1;  // declare and initialise, equivalent to var y; y = 1; (done in one operation)
```

### 6.1a typed var sugar (declaring with a type keyword)

The 8 type keywords can be used directly as declarations:

```js
int a;              // declare and initialise to the type default: 0
int a = 42;         // declare and initialise to the given value (type conversion)
float b = 3.14;     // float
string c = "hello"; // string
bool d = true;      // bool
bytes e;            // empty bytes
vec f;              // empty vec
map g;              // empty map
lst h;              // empty lst
```

**Type default values**:

| Type | Default |
|------|---------|
| `int` | `0` |
| `float` | `0.0` |
| `string` | `""` |
| `bool` | `false` |
| `bytes` | empty bytes |
| `vec` | `[]` (empty vec) |
| `map` | `{}` (empty map) |
| `lst` | `[]` (empty lst) |

**typed var in a for loop**:

```js
for (int i = 0; i < 10; ++i) {}    // C-style for loop
for (int i; i < 10; ++i) {}        // no initialiser (default 0)
for (int x : arr) {}               // for-each (default 0)
for (int i = 0, j = 1; ...) {}     // multiple declarations (same type)
```

- The initialised form desugars to `var` + a conversion call (`int a = 42;` → `var a = int(42)`); the bare form stores the type's default directly (`int a;` has the same value as `var a = int()`)
- A `var` declaration and a typed var declaration cannot be mixed: `var a, int b;` → syntax error
- Name-conflict rules are exactly those of `var`

- `x = 1` without `var`: assignment takes priority — walk the definition chain (§11.3), found→assign; not found→`NameError`
- **Name conflict rules** (checked uniformly for `var`/`def`/`link`/`import`):

| Occupied first ↓ \ declared later → | `var x` | `def x` | `link "..." as x` | `x = 1` (assignment) |
|---------------------|---------|---------|-------------------|----------------|
| `var x` | NameError | NameError | NameError | OK (re-assignment) |
| `def x` | NameError | NameError | NameError | NameError (`Cannot assign to function`) |
| `link`/`import` `as x` | NameError | NameError | NameError | **OK — discards the instance, value takes its place** |

> When a name does not exist, `x = 1` → `NameError` (assignment does not create new variables; use `var` to create).

## 6.2 Assignment and compound assignment

`=` is an expression-level operator (precedence 2, right-associative); every assignment operator chains:

```js
x = 1;
a = b = 42;  // chained assignment: a = (b = 42)
a += b += 2; // compound assignment chains too: a += (b += 2)
x += 2;      // x = x + 2
x -= 3;      // x = x - 3
x *= 4;      // x = x * 4
x /= 2;      // x = x / 2
x %= 3;      // x = x % 3
x <<= 1;     // x = x << 1
x >>= 1;     // x = x >> 1
x &= 7;      // x = x & 7
x |= 8;      // x = x | 8
x ^= 3;      // x = x ^ 3
x += "!";    // x = x + "!"  (string concat)
v1 += v2;    // v1 = v1 + v2  (vec/lst concat)
m1 += m2;    // m1 = m1 + m2  (map merge, right overwrites)
```

**Assignment target**: a variable, a member access, an index expression, or an `@()` dynamic path. Target validity is a **run-time** check (the lvalue check in the resolver, shared by `=` and compound assignments): a literal or arbitrary expression → `TypeError`; a missing name → `NameError` (`Undefined: <name>`); a function binding is not assignable (`g = 5` → `NameError: Cannot assign to function`); an import/link alias is an ordinary value, and assigning over it discards the instance and puts the value in its place.

**Compound assignment semantics:**

- **The RHS evaluates first, and the target is resolved once**: in `x += f()`, `f()` runs **before** `x` is read, so whatever `f()` does to `x` is what the subsequent read sees (C++17 `E1 op= E2` sequencing, same as `=`); `a[f()] += v` calls `f()` only once.
- **Compound assignment / `++` / `--` on `[null]` (the append index) is a run-time `TypeError`**: its read is the size and its write is a push — not the same place. Write it explicitly: `v[null] = 0; v[-1] += x;`.
- **Byte elements and slices take `=` only**: `s[0] += 1`, `++s[0]`, `v[1, 3] += [1, 2]` are all run-time `TypeError`s — a byte is not a variant slot and a slice is not a single place. Write the explicit read-modify-write: `s[0] = s[0] + 1;`.

## 6.3 [] indexing

| Index | Semantics | Applicable types |
|-------|-----------|------------------|
| `0` | front element, read+write | vec / lst / string / bytes |
| `-1` | back element, read+write | vec / lst / string / bytes |
| `null` | read→`size()` / write→push_back (one byte on string/bytes) | read: vec / lst / string / bytes / map; write: vec / lst / string / bytes |
| `"key"` | dictionary key, read+write | map |

**Read / write / compound-assignment behaviour:**

| Type | Operation | `0` | `-1` | `null` | Any `[i]` |
|------|-----------|-----|------|--------|-----------|
| vec | read / write | ✅ | ✅ | read size / write push | ✅ |
| vec | compound assignment | ✅ | ✅ | ❌ run-time TypeError | ✅ |
| lst | read / write | ✅ front | ✅ back | read size / write push | ✅ O(n) |
| lst | compound assignment | ✅ | ✅ | ❌ run-time TypeError | ✅ O(n) |
| string / bytes | read | ✅ byte value | ✅ last byte | ✅ size (byte count) | ✅ |
| string / bytes | write | ✅ byte value | ✅ last byte | ✅ append one byte | ✅ |
| string / bytes | compound assignment | ❌ run-time TypeError | ❌ | ❌ | ❌ |
| map | read | — | — | ✅ size (key count) | ✅ string key only |
| map | write | — | — | ❌ run-time TypeError | ✅ string key only |

> **The `[null]` rule**: size semantics apply only at **the terminal of a chain + in a read position**, uniformly across vec/lst/string/bytes/map; a scalar parent value (`n[null]` on an int etc.) → `TypeError`. In a write position vec/lst/string/bytes append (one byte on a byte container), map → `TypeError`. Non-terminal `a[null].b` → `IndexError`; `remove a[null]` → `ConvError`.
>
> **A string / bytes element is its byte value (int 0-255), read and write alike**: reading gives an int, writing accepts an int — going through ordinary integer conversion, then the 0-255 write-back policy (wrap `& 0xFF` by default, `OverflowError` under `overflow_check`). **Position is checked before value**: `s[5] = 300` reports `IndexError` under `overflow_check` (a `[null]` append has no position, so its value converts first). `+=` / `++` on a byte element is a run-time `TypeError` (a byte is not a variant slot); write the explicit `s[0] = s[0] + 1`. `remove` refuses a byte element too.
>
> A map key must be a string; a non-string (including `null` and numbers) → `TypeError` — it is no longer silently turned into `""`.

## 6.4 Slicing `[from, to]` / `[from, to, step]`

A comma-separated index is a slice operation, `[from, to)` half-open, returning a new container of the same type.

```js
var v = [0, 1, 2, 3, 4, 5];
v[1, 4];         // [1, 2, 3]     — indices 1,2,3
v[0, 6, 2];      // [0, 2, 4]     — step 2
v[5, 1, -2];     // [5, 3]        — reverse, step -2
v[-3, -1];       // [3, 4]        — negative indices
v[2, null];      // [2, 3, 4, 5]  — null = size
v[3, 3];         // []            — empty range

var l = lst[10, 20, 30, 40];
l[1, 3];         // [20, 30]      — an lst slice returns an lst

"hello world"[0, 5];  // "hello"   — string slice
"hello"[3, 0, -1];    // "lle"     — string reversed

var o = map{"v": [1, 2, 3, 4]};
o.v[1, 3];       // [2, 3]        — slice on a chain, equivalent to `o["v"][1, 3]`

// slice assignment (same type, matching count)
v[1, 4] = [10, 20, 30];   // positions 1,2,3 become 10,20,30
v[0, 6, 2] = [9:3];       // constructed operand: positions 0,2,4 become 9
v[5, 1, -2] = [50, 30];   // reverse step scatters in the read order
s = "hello"; s[1, 3] = "EL";  // → "hELlo"
```

| Semantics | Description |
|-----------|-------------|
| `from` / `to` | integer expressions, may be negative, may be `null` (=size) |
| `step` | integer expression or `null` (defaults to 1); non-int throws `TypeError`, negative traverses in reverse |
| out of bounds | IndexError (no clamp) |
| step=0 | ArgError |
| return type | a new container of the same type (vec/lst/string/bytes), an rvalue |

**Slice assignment** (`=` only):

| Rule | Description |
|------|-------------|
| target | an existing linear container (vec/lst/string/bytes); an rvalue base → TypeError |
| operand | **same container type**, scattered in the read order (negative step included); element count must equal position count. Any other form (including scalars) is a TypeError; write out fills explicitly: `v[1, 3] = [9:2]`, `l[1, 3] = lst([9:2])` |
| count | must match exactly, else ArgError |
| length | unchanged: a slice write overwrites in place |
| operators | `=` only: `v[1, 3] += [1, 2]` and `remove v[1, 3]` are run-time TypeErrors |

**Indexing notes:**

```js
var a = [10, 20, 30];
$io_print(string(a[0]));     // 10
$io_print(string(a[-1]));    // 30
$io_print(string(a[null]));  // 3 — size

a[null] = 99;      // push_back → [10, 20, 30, 99]

"hello"[null];     // 5 — string length (byte count)
"hello"[0];        // 104 — byte value; string element is int 0-255
"hello"[-1];       // 111 — last byte ([-2] is out of bounds, only -1 is back)
map{"k": 1}[null]; // 1 — map key count
```

> **Rule**: the `null` size/append split is in §6.3; it is size only at the terminal of a read. `a[null].b` (non-terminal) → `IndexError`. `remove a[null]` → `ConvError` (a null index may not be removed); use `remove a[-1]` to drop the last element.
>
> `[]` inside a dot chain accepts literals only (integer/string/null): `o.s[0]` / `o.s[-1]` are legal, `o.s[i]` is illegal — when the index must be computed dynamically, build the path string first and access it through `@(path)` reflection. A standalone index `a[i]` (not in a dot chain) is not subject to this restriction; the comma form is the exception — `o.v[1, 3]` is a slice whose base is the chain, and its bounds may be any expression.

<div style="page-break-after: always;"></div>

---

# 7. Operators

## 7.1 Arithmetic

```js
a + b    // int/float addition / string concat / container concat (map merge)
a - b    // subtraction
a * b    // multiplication
a / b    // division (divide by zero → DivZeroError, INT64_MIN/-1 → DivOverflowError)
a % b    // modulo (int only, divide by zero → DivZeroError, INT64_MIN/-1 → DivOverflowError)
```

## 7.2 Comparison

```js
a == b   a != b
a < b    a > b    a <= b   a >= b
```

- int↔float are converted to `double` before comparing
- `nan` follows IEEE-754: `nan == nan` is `false`, `nan != nan` is `true`, ordered comparisons are all `false`
- the same type compares directly with `==`/`!=` (vec/lst/map element-wise, bytes byte-wise); ordered comparison (`<` `>` `<=` `>=`) covers int/float/string only, other types → `TypeError`
- `null`: only `==`/`!=` are supported (`null == null` → true, against anything else `==`/`!=` → false/true, no exception is thrown); no conversion happens in a comparison (`null == 0` → false; it is the conversion functions that map null to each type's default value, §5.2); ordered comparison is not supported (`<` `>` `<=` `>=` throw `TypeError`)
- across types (including string↔number) comparison is impossible → `TypeError`

## 7.3 Logical

```js
a && b   // short-circuit: a falsy means b is not evaluated; result type is bool
a || b   // short-circuit: a truthy means b is not evaluated; result type is bool
!a       // logical not; result type is bool
```

## 7.4 Bitwise

```js
a & b    // bitwise and
a | b    // bitwise or
a ^ b    // bitwise xor
~a       // bitwise not
a << b   // left shift
a >> b   // right shift
```

`int` only. Non-int → `TypeError`. Shift out of range, or a negative value left-shifted → `ShiftError` (when overflow checking is enabled).

## 7.5 Concatenation and merge + +=

```js
// string concat
"hello " + "world"  // "hello world"
x += "!"            // x = x + "!"  (string concat)

// array / list concat
var a = [1, 2];
var b = [3, 4];
var c = a + b;      // [1, 2, 3, 4] (new vec)
a += b;             // a = [1, 2, 3, 4] (in-place)

var l1 = lst[1, 2];
var l2 = lst[3, 4];
l1 += l2;           // l1 = lst[1, 2, 3, 4]

// map merge
var m1 = map{"a": 1};
var m2 = map{"b": 2};
var m3 = m1 + m2;   // map{"a": 1, "b": 2} (new map)
m1 += m2;           // m1 = map{"a": 1, "b": 2}
// duplicate key: the right side overwrites
m1 += map{"a": 99}; // m1 = map{"a": 99, "b": 2}
```

`+` / `+=` are allowed only between containers of the same type, otherwise `TypeError`. In a map merge the value of a duplicate key is overwritten by the right-hand side (rhs).

## 7.6 Ternary condition ?:

```js
var max = a > b ? a : b;
```

Short-circuit: a truthy condition evaluates only conseq, otherwise only altern.

## 7.7 Increment / decrement

```js
++x    // prefix, returns the new value
--x    // prefix, returns the new value
x++    // postfix, returns the old value
x--    // postfix, returns the old value
```

int only. Non-int → `TypeError`. Overflow → `OverflowError` (when overflow checking is enabled).

**Evaluation order**: binary operators always evaluate left→right, and `++`/`--` write back to the variable immediately, so the behaviour is determined.

```js
var a;
a = 0; a++ + ++a;  // → 2
a = 0; ++a + a++;  // → 2
a = 0; a++ + a++;  // → 1
a = 0; ++a + ++a;  // → 3
```

> Unlike C/C++, applying `++`/`--` to the same variable several times inside one expression is **not** undefined behaviour.

## 7.8 Type checking rules

| Category | Operators | Operand requirements | Error |
|----------|-----------|----------------------|-------|
| arithmetic | `+` `-` `*` | int/float (int preferred, falls back to float) | `TypeError` |
| arithmetic | `/` | as above + divide-by-zero check | `TypeError` `DivZeroError` `DivOverflowError` |
| arithmetic | `%` | int only + divide-by-zero check | `TypeError` `DivZeroError` `DivOverflowError` |
| comparison | all | null special case / same type / int↔float; ordered comparison int/float/string only | `TypeError` |
| logical | `&&` `\|\|` `!` `?:` | bool / int / float (0 / 0.0 = falsy) | `TypeError` |
| bitwise | `&` `\|` `^` `~` | int only | `TypeError` |
| shift | `<<` `>>` | int only | `TypeError` |
| concatenation | `+` | string+string / vec+vec / lst+lst / map+map | `TypeError` |
| increment/decrement | `++` `--` | int only | `TypeError` |
| arithmetic compound | `+=` `-=` `*=` `/=` | as arithmetic (int/float); `+=` additionally supports vec/lst concat and map merge | as arithmetic |
| modulo compound | `%=` | int only + divide-by-zero check | `TypeError` `DivZeroError` `DivOverflowError` |
| shift compound | `<<=` `>>=` | int only | `TypeError` |
| bitwise compound | `&=` `\|=` `^=` | int only | `TypeError` |
| bytes comparison | `==` `!=` | bytes byte-wise comparison of the same type (no ordered comparison) | `TypeError` |
| bytes otherwise | every other operator | — | `TypeError` |

<div style="page-break-after: always;"></div>

---

# 8. Statements

## 8.1 if / else

```js
if (x > 0) {
    $io_print("positive\n");
} else if (x < 0) {
    $io_print("negative\n");
} else {
    $io_print("zero\n");
}
```

## 8.2 for

```js
var i;
for (i = 0; i < 10; ++i) {
    $io_print("%1\n", i);
}
for (var j = 0; j < 5; ++j) {  // j scoped to loop
    $io_print("%1\n", j);
}
for (;;) { break; }    // infinite loop (empty condition = true)
```

The loop body pushes a frame implicitly; a `var` declared inside the loop does not leak to the enclosing scope. After each iteration the body's temporary variables are cleared.

## 8.3 for-each

```js
var v;
for (v : arr) { $io_print("%1\n", v); }
for (var v : arr) { $io_print("%1\n", v); }
// map iteration element is {key, value}
for (var kv : m) {
    $io_print("%1: %2\n", kv.key, kv.value);
}
```

- Only vec / lst / map are iterable
- The loop variable must be **already declared** or declared with `var`, otherwise NameError (same rule as ordinary assignment)
- Map iteration elements are `{key, value}` maps

## 8.4 while

```js
while (n > 0) {
    n = n - 1;
}
```

## 8.5 switch

```js
switch (x) {
    case 1:
        $io_print("one\n");
        break;
    case 2:
        $io_print("two\n");
        break;
    default:
        $io_print("?\n");
}
```

There is no fall-through; every case carries its own break semantics. An explicit `break` inside a case is equivalent to the switch's return — it exits the switch only and does not propagate to an enclosing loop. When a switch is nested in a loop, a `break` inside a case does not exit the outer loop. The subject and `case` expressions may be of any type and are compared sequentially with `==` (first match wins, including duplicate labels); `default` may appear in any position and runs only if no `case` matches.

## 8.6 break / continue / return

```js
break;         // exit the innermost loop or switch
continue;      // jump to the next loop iteration
return;        // returns null
return 1;      // returns a value
```

> Inside a switch, `break` is equivalent to the switch's return; inside a loop it exits the innermost loop. When a switch is nested in a loop, neither penetrates the other.

## 8.7 try / catch / throw

```js
try {
    throw "error";
} catch (e) {
    $io_print("%1: %2\n", e.what, e.info);
}
```

- `throw expr` → `RuntimeError`, `e = map{"what": "RuntimeError", "info": cov_string(expr)}` (info is always a string: `throw 42` gives `"42"`). **The throw-container exception**: a map cannot be converted to a string → `ConvError` is actually thrown; a vec/lst converts by the UTF-8 rule (§5.2 — all-int encodes code points, all-string concatenates) and throws `RuntimeError` as usual, and only a mixed or invalid sequence → `ConvError`
- Exceptions penetrate `def` boundaries and travel up the call stack
- An uncaught exception terminates the script and prints the call stack automatically
- **Declaration-time name conflicts**: same-name `var`/`def`/`import as`/`link as` in the same scope throws `NameError` (variables/functions/aliases follow stack-scope lifetimes and cannot be removed with `remove`; use block scoping `{ ... }` to isolate lifetimes)

## 8.8 Exception type table

| Type | Source |
|------|--------|
| `RuntimeError` | `throw expr` |
| `TypeError` | `.` on a non-map, `[i]` on a non-container, comparison of mismatched types, etc. |
| `NameError` | undefined variable, var↔namespace conflict |
| `ConvError` | type conversion failed |
| `DivZeroError` | `/` `%` with a zero divisor |
| `DivOverflowError` | INT64_MIN / -1, INT64_MIN % -1 |
| `OverflowError` | integer arithmetic overflow (when overflow checking is enabled) |
| `ShiftError` | shift out of range or negative value left-shifted (when overflow checking is enabled) |
| `IndexError` | vec/lst/string/bytes index out of bounds |
| `KeyError` | `m["key"]` key absent, or a middle segment of a dot chain absent (the chain's last key reads null, §13.2) |
| `ArgError` | parameter with no default is missing, or a builtin was given too many arguments (`env(a, b)`, `type(a, b)`, `vec(1, 2)`, `string(1, 16, 3)`); extra arguments are never evaluated |
| `ImportError` | module not found / circular import / link library failed to load (`Cannot link: <path>`, with loader message appended on loader failure), etc. |
| `LinkError` | native call occurred outside any walk (inside load/unload entry points) |
| `StackError` | call frames exceeded `max_stack` |
| `ResourceError` | resource limit — currently the only source is the `max_vecfill` fill limit |
| `MemoryError` | allocation failure (`bad_alloc` / `length_error` thrown by `bytes`, translated by the engine into a script-catchable error) |
| `ParseError` | syntax/lexical error — at compile time, or thrown at run time by `eval` / an indirect call (catchable) |
| `NativeError` | wrapped native exception (resource errors are not in this class, see above) |
| `NavError` | reverse navigation past the module tree depth, or `^` past the activation depth (`^ exceeds activation depth`) |
| `VersionError` | `.axp` version tag does not match the engine |
| `InterruptedError` | host hook forced interruption (uncatchable; script `try/catch` cannot swallow it) |
| `YieldError` | yield service (§9.6): calling `yield()` during module init, or nesting past `yield_nest` (both thrown into the script and catchable; the latter reads `nested yield`); or a delivery refused/ended by the service (`no main fiber` / `yield full` / `expired` / `cleared` / `not executed` / uncaught `nested yield`) — those go to the delivery's own future, not into the script |

<div style="page-break-after: always;"></div>

---

# 9. Function definitions + extension functions

## 9.0 Static definitions $name (compile-time constants)

Static definitions registered by AScript: `$math_PI`, `$math_E` (math constants), plus `$etype` (host version stamp) and `$vtype` (product compatibility level) — the latter two are the stamps used by the `.axp` version gate. `$name` without parentheses reads the constant, folded straight into a literal at compile time with zero run-time lookup:

```js
$io_print(string($math_PI));      // → "3.141593"
var r = $math_E + 1;              // usable anywhere in an expression (same rules as a literal)
$math_PI * 2;                     // 6.283185307179586
```

Rules:

- Static definitions and extension functions share the `$` namespace and exclude each other — a `$name` has only one meaning
- `$name` without parentheses consults the definition table; a miss is a compile error (`undefined static definition`; if the name is an extension function it is likewise a compile error with `extension function cannot be read as value`) — this applies to the normal compile path; inside `eval` / `@` host tables are unknown at parse time, so a miss is a run-time `NameError`. With parentheses, `$name()` consults the extension function table only
- `$name` is a **value, not a name**: `$cfg_map.k` is invalid; assign first (`var m = $cfg_map; m.k`); indexing `$cfg_list[0]` / `$cfg_map["k"]` works
- `@("$name")` reads a definition indirectly (fast path): unregistered → `NameError`; registered as an extension function → `TypeError` (callable, not readable)
- Deleting a definition does not affect an already compiled `.axp` (the value is folded into the product)

## 9.1 Extension functions $io_xxx (built into AScript)

Output to stdout / read from stdin / file read & write / JSON encode & decode. The full manual is provided by the program: `AScript --doc` (all) or `AScript --doc <regex>` (filter by name, e.g., `--doc '^io_'`); to list only function names, use `--toc [regex]` (one per line, no descriptions, ~300 tokens for all). Key functions:

**$io_print** — output:

```js
$io_print("hello");
$io_print("%1 + %2 = %3", 1, 2, 3);  // formatted
$io_print($io_tojs([1, 2]));          // container→JSON→print
```

**$io_print formatting rules (differs from single-argument direct output):**

- **Single argument**: outputs the value directly (int/float/bool/string) with **no format processing** — `%%` is preserved verbatim
- **Multiple arguments**: the first argument is the format string, `%1` `%2` ... correspond to the following arguments (1-based), and `%%` emits a literal `%`

```js
$io_print("%1%%\n", 3);       // → 3%
$io_print("100%% done\n");    // → 100%% done (single argument does not process format)
```

- Containers (vec/map/lst) printed directly output their contents recursively (e.g. `[1, 2, 3]`, `{a: 1}`) — use `$io_tojs` for JSON format
- To format and return a string (instead of printing), use `string(fmt, args...)`

**$io_input()** — read a line from stdin (EOF → `""`); **$io_fread(path)** — read a file and return bytes; **$io_fwrite(path, content)** — write a file (accepts bytes or string); **$io_tojs(v, compact?)** — convert a value to a JSON string (pretty by default, single line when compact=true); **$io_fmjs(s)** — parse a JSON string into a value (returns null on failure).

Combine with `$io_tojs` to visualise container contents:

```js
var v = [1, 2, [3, 4]];
$io_print("v: %1\n", $io_tojs(v));
/*
v: [
	1,
	2,
	[
		3,
		4
	]
]
*/

// compact single line
$io_print("compact: %1\n", $io_tojs(v, true));

var d = map{"a": 1, "b": map{"c": 2}};
$io_print("d: %1\n", $io_tojs(d));
/*
d: {
	"a": 1,
	"b": {
		"c": 2
	}
}
*/
```

## 9.2 Extension functions $sys_xxx / $math_xxx

See `AScript --doc` for the full manual. Key functions:

**$sys_exec(cmd, timeout?)** — execute an external command, returning `{output, excode, success}`:

```js
var r = $sys_exec("ls -l");
$io_print("exit=%1\n", string(r.excode));

var r2 = $sys_exec("sleep 2", 100);  // timeout ms
```

**$sys_datetime()** — current local time as a numeric map (single snapshot):

```js
var t = $sys_datetime();
$io_print("%1-%2-%3 %4:%5:%6",
    string(t.year), string(t.month), string(t.day),
    string(t.h), string(t.m), string(t.s));
```

| Field | Type | Meaning |
|-------|------|---------|
| `year` | int | year (e.g. 2026) |
| `month` | int | month 1-12 |
| `day` | int | day 1-31 |
| `h` | int | hour 0-23 |
| `m` | int | minute 0-59 |
| `s` | int | second 0-59 |
| `ms` | int | millisecond 0-999 |
| `us` | int | microsecond 0-999999 (same snapshot as `ms`) |

**$math_xxx family** — numeric operations with uniform **double semantics** (int arguments convert to float automatically, results are always float — displayed as `5.0` rather than `5`), strict argument counts (1/2/3 args, non-variadic); non-numeric arguments throw TypeError, wrong argument count throws ArgError:

```js
$math_abs(-5);          // 5.0
$math_pow(2, 10);       // 1024.0
$math_min(3, 1);        // 1.0 (strictly 2 args)
$math_clamp(5, 0, 3);   // 3.0
$math_sign(-9);         // -1.0
$math_rad(180);         // pi
```

> Note that `$math_abs` returns float; use `int($math_abs(-5))` when an int is needed. Function list: `abs sqrt cbrt exp ln log2 log10 sin cos tan asin acos atan floor ceil round trunc sign rad deg` (1 arg), `min max pow atan2 hypot fmod` (2 args), `clamp` (3 args), plus constants `$math_PI` and `$math_E`.

**$sys_sleep(ms)** — blocking sleep:

```js
$sys_sleep(10);     // sleep 10ms
```

`$sys_sleep(ms)` blocks the engine thread and deliveries will not be serviced during it; to sleep while continuing to service deliveries (§9.6), use `yield(ms)`.

## 9.2b Container operations $vec_xxx / $lst_xxx / $map_xxx

Built-in containers provide only literals, indexing, slicing, and `remove`; lookup, sorting, merging, and similar operations are supplied by three container modules. **Convention: containers are passed by reference** (direct variable passing, fwrap writable view, zero copy); mutating operations take effect in place and do not return the container. Argument evaluation follows the value-read semantics at the end of §9.3.

| Module | Function | Semantics |
|--------|----------|-----------|
| `$vec_` | `size(v)` | element count → int |
| | `find(v, val)` | index of first match → int, not found → -1 (same-type comparison for int/float/string/bool) |
| | `has(v, val)` | whether contained → bool |
| | `insert(v, pos, val)` | insert (pos clamped to [0, size]) |
| | `remove(v, pos)` | remove (out of bounds is a no-op) |
| | `sort(v, desc?)` | in-place sort (int/float/string; desc defaults to false) |
| | `reverse(v)` | in-place reverse |
| | `merge(v, other)` | append another vec/lst; self-merge duplicates elements |
| `$lst_` | `size / find / has / insert / remove / merge` | same as $vec_ (no sort/reverse) |
| `$map_` | `keys(d)` | list of keys → vec |
| | `values(d)` | list of values → vec |
| | `has(d, key)` | whether key exists → bool (**the only safe check** — reading a missing key via `d["key"]` throws KeyError; reading a missing key via terminal dot returns null, §13.2) |
| | `get(d, key, default?)` | read value; returns default (or null if omitted) when key is absent, never throws |
| | `size(d)` | key count → int |
| | `insert(d, key, val)` | set key-value (equivalent to `d[key]=val`) |
| | `remove(d, key)` | remove key (no-op if absent) |
| | `merge(d, other)` | merge another map, right-side keys overwrite; self-merge is a no-op |

Error semantics: missing container argument (out of range) → `IndexError`; wrong container type → `TypeError`; only functions with explicit argument checks (such as `$vec_find(v)` missing value, `$vec_insert` missing position) throw `ArgError`. Failed queries (no match in `find`, missing key in `get`) return -1 / default / null.

```js
var v = [3, 1, 2];
$vec_sort(v);          // v → [1, 2, 3]
$vec_sort(v, true);    // v → [3, 2, 1]
$vec_insert(v, 1, 99); // v → [3, 99, 2, 1]
$vec_has(v, 99);       // true
$vec_merge(v, v);      // self-merge: elements doubled
var d = map{"a": 1};
$map_get(d, "a");      // 1
$map_get(d, "x", -1);  // -1 (missing key does not throw)
$map_keys(d);          // ["a"]
```

## 9.2c Event delivery $evt_xxx

`$evt_after(ms, name, args...)` queues a call to a root-scope `def` onto the engine's yield queue, which the script services at the next `yield()` point (§9.6). `ms = 0` enqueues immediately; when `ms > 0`, the delivery becomes eligible no earlier than that delay, released by the engine heartbeat (~50ms period), so actual start delay is at most about one period. Priority is fixed at 0.

```js
def on_tick(n) {
    $io_print("tick %1\n", string(n));
}

$evt_after(0, "on_tick", 1);      // enqueue immediately
$evt_after(500, "on_tick", 2);    // eligible after 500ms

while (true) { yield(1000); }     // the only service point
```

- Returns `bool`: `true` = enqueued, `false` = rejected because queue is full (`yield full`)
- `name` is resolved at service time: a `def` defined later is valid; if absent → `NameError` goes to the delivery's own future and is invisible to the script
- Handler return values and errors go to the delivery's future and are not visible to the script; uncaught errors are still received by the host via `on_cerr`; handler errors do not affect the main script
- `args` are passed by value; if handles are included, the delivery holds them until servicing completes
- Periodic timers use a self-requeue pattern: call `$evt_after(ms, ...)` again at the end of the handler to form a fixed-delay loop
- When the queue is full, no clear API is needed: calling `yield()` a bit more drains the queue

## 9.3 def

```js
def add(a, b = 1) {
    return a + b;
}
add(3);     // 4
add(3, 2);  // 5

// closure
def outer() {
    var x = 10;
    def inner() { return x; }
    return inner();
}
```

- A parameter with no default that is not supplied → `ArgError`
- **Reference parameters (`&x`)**: prefixing a parameter name with `&` (e.g. `def swap(&a, &b)`) binds it as a direct alias to the caller's variable (no call-site `&`; zero copy; mutations are immediately visible to the caller, including writes that happened before an exception unwinds).
  - Reference parameters cannot have default values (`def f(&x = 1)` is a compile error), and local reference variables (`var &r = x`) are not supported.
  - Only a **bare variable name** (local `var`, parameter including forwarded `&` parameter, closure upvalue, or current-module top-level variable) may be passed. Literals, expressions, function return values, container elements (`v[i]`, `m.k`), cross-module paths (`mod.x`), spread arguments (`arr[]`, `map[]`), and host pure-value calls all throw `ArgError`; passing a function or link area throws `TypeError`.
  - Mutating a container through a `&` parameter (`def f(&v) { v[0] = 1; remove v[1]; }`) mutates the caller's container directly.
  - Functions with any `&` parameter do not use TCO (a tail-position self-call runs as a normal call so caller frame slots stay live).
- **Call order**: argument expressions are evaluated left to right (determined side-effect order), then the callee's path expressions run, and the callee's address is taken last — no script code runs between address resolution and invocation, so cases like `m.f(m = null)` where an argument discards the callee's owner fail cleanly; variable arguments are read **after all argument expressions have finished evaluating** (later side effects are visible to earlier variable arguments): `f(x, x = 5)` passes `5`
- **Functions are not values**: any copy is refused by the type itself (`TypeError: function cannot be read as a value`) — bindings, containers, expressions passed to calls, def parameters, and `type()` arguments alike; call it instead (directly, through `@`, or by the name in its table). The one open channel is **by reference, not by copy**: `$`/link natives receive bare-name arguments as slot pointers
- A call target that is a **value expression** evaluating to a non-callable → `NameError: not a function: <type>`; a call that finds no function → `NameError: Undefined function: <name>`. In a dot-chain call, when the name exists as **data**, it reports `not a function: <type>` instead; a bare-name call looks up functions only and keeps `Undefined function`
- Tail call optimisation (TCO): when `return f(args)` has `f` as the current function's name, the current frame is reused with no depth limit (does not apply when the name is locally shadowed, see §9.3.1)
- Function definitions follow stack-scope lifetimes and cannot be removed with `remove` (`remove funcName` → `TypeError`)

### 9.3.1 Tail recursion

TCO is supported. When `return <function name>(args)` has the current function's name, the current frame is reused — no new frame, no growth of the call stack.

```
def countdown(n) {
    if (n <= 0) { return 0; }
    return countdown(n - 1);   // tail call — no new frame
}
countdown(50000);  // OK, no stack overflow

// tail-recursive fib
def fib_tail(n, a, b) {
    if (n <= 1) { return b; }
    return fib_tail(n - 1, b, a + b);  // tail call
}
```

Constraints:
- Mutual-recursion TCO is not supported
- Functions with reference parameters (`&x`) do not use TCO (tail-position self-calls run as normal calls)
- When the function name is locally shadowed (`var f` / parameter `f`) it is **not a self tail call**: `return f(args)` resolves through the current binding — if bound to a callable it calls it, otherwise `NameError` (same as statement-form `f(args)`)

### 9.3.2 Argument expansion `expr[]`

In a function call, `expr[]` spreads a container into arguments. **Allowed only in the last argument position**.

- **vec / lst**: spread in order, filling position by position
- **map**: matched to parameter names by key name

```js
def add3(a, b, c) { return a + b + c; }

var v = [1, 2, 3];
add3(v[]);              // → add3(1, 2, 3)
add3([10, 20, 30][]);   // → add3(10, 20, 30) (spread must be the last argument)

var lst_v = lst[4, 5, 6];
add3(lst_v[]);        // → add3(4, 5, 6)

// map[]: matches parameters by key name
def display(name, age) {
    $io_print("%1 is %2\n", name, age);
}
// map[]: matches parameters by key name
display(map{"age": 30, "name": "Alice"}[]);

// map[] with defaults: override only the parameters you need
def greet(who, times) {
    return who + "x" + string(times);
}
greet("?", map{"times": 3}[]);   // who="?" (positional), times=3 (from map)
```

Constraints:
- `[]` must immediately follow an argument expression and must be the last argument (otherwise parse error)
- More spread elements than parameters → extra elements are silently ignored
- Zero matching spread elements → `ArgError`
- Spreading a non-vec/lst/map type → `TypeError`

## 9.4 here — source position constant

`here()` returns a **compile-time constant**: the source position of the call site itself, fixed at compile time with zero run-time overhead.

```js
var p = here();
p["row"]    // 1-based line number
p["col"]    // 1-based column number
p["ofst"]   // 0-based byte offset
p["file"]   // absolute path (empty string when there is no file context)
```

- Function form `here()` only; bare `here` is a syntax error (reserved word)
- The position is that of `here()` itself: written in a function body → the body's line; written at a call site → the call site's line
- `file` is a compile-time absolute path, and imported modules carry their own file paths; with directory context only (executed directly with `home_dir`), the directory path is returned
- `row`/`col` count characters (a tab indent counts as 1 character, not a visual column)
- Typical uses: script-level asserts / logging / custom exceptions carrying their own call-site position

```js
def assert(cond, mesg, pos) {
    if (!(cond))
        throw "AssertError: " + mesg + " @ " + pos.file + ":" + string(pos.row) + ":" + string(pos.col);
}
assert(x > 10, "x too small: " + string(x), here());
```

## 9.5 trap — explicit breakpoint instrumentation

`trap()` is debug breakpoint instrumentation: calling it wakes the execution hook, carrying the call-site position and optional argument data. **With no hook attached it is a no-op** (one atomic null check, the script runs normally) — zero impact in production code. With no hook it **evaluates no expressions** (zero side effects).

```js
trap();              // info = {here: position map}
trap(args_expr);     // single argument: evaluated and passed as args, fires unconditionally
trap(cond_expr, args_expr);  // two arguments: falsy cond_expr skips (args_expr not evaluated); truthy fires
```

- Function form only (`trap()` / `trap(args_expr)` / `trap(cond_expr, args_expr)`); bare `trap` is a syntax error (reserved word)
- At most 2 arguments (>2 is a compile-time error); the `here` key is always present, `args` only when supplied
- With two arguments, the first is the condition (`to_bool_strict`); falsy skips and does not evaluate the second expression
- Every firing invokes the hook event; if the hook returns false → execution is interrupted (`InterruptedError`, uncatchable)
- AScript attaches a trap printer by default (`--no-hook` disables it), printing location + argument + call stack + local variables of each frame:

```js
def f(a) { var y = a + 1; trap(y > 1); return y; }
f(1);
```

```text
[trap] /tmp/t.axc:1:27  arg=true
    at ::f  {a=1, y=2}
```

## 9.6 yield — the service point

`yield()` **is yield** — the same concept as in coroutine languages, except what it yields to is the **C++ layer (the host)**, not a scheduler. At the yield point the script pauses, the host gets a bounded window to run its queued calls (`engine::yield` / `fwrap::currying` handle), and control returns to the next statement. Previously, host code could only enter after an entire `exec()`/`call()` finished; with a yield point, the script voluntarily lends out execution for a while. It is also the **only** place deliveries can run: between two `yield()` calls the script is ordinary sequential code and nothing can be inserted into it.

What runs in that window is **script, not arbitrary C++**: every delivery is a call to a root-scope `def`, executed just like a normal call. The mechanism serves interaction in the reverse direction — native threads in the C++ layer hand calls to the script's timeline: requests enter the queue and run only when the script itself yields.

Because the time window keeps servicing arrivals, `yield(n)` doubles as the script's **sleep** — sleep `n` ms: the script spends the window waiting, and the host's queued calls are serviced during the wait instead of being blocked. The window elapses in full whether or not any delivery arrives — with an empty queue it is a plain sleep.

```js
yield();           // drain pending deliveries and return immediately
yield(ms);         // resident window: drain, then wait for arrivals until ms elapses
yield(ms, maxcnt); // also return early once maxcnt deliveries have been serviced
```

- Returns the number of deliveries serviced in this call (a serviced call that fails still counts — its error goes to its own future)
- `(0, 0)` is a non-blocking single pass, `(0, n)` stops at n; with `ms > 0`, arrivals during the window are serviced as normal, an empty queue sleeps until the deadline, and `n` can short-circuit early; **past the deadline no new delivery is accepted, and the in-flight one runs to completion**
- A serviced call runs as a root call: it sees root variables and modules, **not** the caller's locals or execution position; `max_stack` is its own root budget, and hook events and interrupts keep firing during it
- Calling `yield()` **during module init** (inside an `import`/`link` body) throws a script-level `YieldError` — init runs before the engine's service point exists
- Calling `yield()` **inside a serviced call** is allowed (the Qt `processEvents` pattern): the caller's stack stays and other handlers run above it; nesting depth is capped by `yield_nest` (the outermost yield counts as 1, default 64, 0 = unlimited), and exceeding the cap throws a script-level `YieldError` (`nested yield`) — the call may catch it, and if uncaught that call ends with `YieldError` in its delivery's future, leaving the main script unaffected
- Interrupts behave the same as elsewhere: wake the wait, produce no value, and the run returns with `InterruptedError`; queued deliveries likewise settle as `InterruptedError` (if a hook provided a reject reason, that reason is the value)

<div style="page-break-after: always;"></div>

---

# 10. Reflection

Indirect operations on variables/functions that **already exist**: read, write, remove, call. The `name`/`expr` of `@name` / `@(expr)` must evaluate to a `string`, used to determine the target name at run time.

In declaration positions (`var`/`def`/`import as`/`link as`), `@` is **forbidden**; the name must be fixed at compile time.

- **`@var`**: `var` must be an already defined variable whose value is a `string`. Its value is used as the target name.
- **`@(expr)`**: `expr` must evaluate to a `string`. Any run-time expression is supported.
- The string must be a **legal identifier** (simple name) or a **path string** (containing `.` / `[N]`, such as `"a.b[0]"`).
- Non-string → `TypeError`, target does not exist → `NameError`, improper read/write on a namespace → `TypeError`.

## 10.1 Reference reflection `@`

Indirect operations on variables/functions that **already exist**: read, write, remove, call. `@` is the language's **pointer substitute**: the string is parsed into an **object alias** — a reference to an existing object. In declaration positions (`var`/`def`/`import as`/`link as`), `@` is forbidden; the name must be fixed at compile time.

```
var x = "y";
var y = 42;

// read / write / compound / inc-dec / container remove
$io_print(string(@x));  // 42 (reads y)
@x = 5;          // writes y
@x += 1;         // y += 1
++@x;            // increment
remove @("m.k"); // remove container element (removing a variable slot → TypeError)

// call — string may contain . for namespace navigation (target module must be imported/linked under that name)
var fn = "f";
@fn();           // calls f()
var fn2 = "math.abs";
@fn2(-5);        // call with a path; if math is not imported/linked → NameError: Undefined: math

// @(expr) supports any expression
@("arr[0]") = 99;           // path string containing an index
@(fn)();                    // indirect call through an expression
```

A function name is just a string — to refer to a function indirectly, store its name as a string value and call through `@`:

```js
def add(a, b) { return a + b; }
def mul(a, b) { return a * b; }

var ops = map{"+": "add", "*": "mul"};   // a function name is just a string
var op = ops["+"];
$io_print(string(@op(3, 4)));  // → 7  (calls add)

op = ops["*"];
$io_print(string(@op(3, 4)));  // → 12 (calls mul)
```

**Extension functions**: a name string starting with `$` is a reference to an extension function, and `@` consults the extend table directly (fast path, no source re-parsing):

```js
@("$io_print")("hello");     // calls $io_print
var n = "$io_print";
@(n)("computed name");       // expression string works the same
```

Constraints match those of extension functions: callable only, not readable (`@("$io_print")` without parentheses → TypeError); the name string is not checked at compile time, and an unregistered one → NameError at run time.

**Constraints on the name string**: must be a **legal identifier** (bare name) or a **path string** (containing `.` / `[N]`, such as `"a.b[0]"`; may begin with an activation anchor — `"^x"`, `"^^x"`, `"^m.a"`, §13.3) — both denote an existing object. **Other forms do not denote an object**: parseable expressions/calls that are not chains → `NameError: reflection is not a legal name or chain: <string>`; strings that fail to parse (slices `"a[0:1]"`, spaces, etc.) → `ParseError: Cannot parse path`; illegal path at the call port → `NameError: Indirect call: invalid path '<string>'`. Evaluating source code is `eval`'s job, not `@`'s. Non-string → `TypeError` (`NameError` at the call port); missing target → `NameError`.

**Constraints**:

- `@a.b` evaluates the dot chain and uses **its value** as the target name (equivalent to `@(a.b)`); a compile error occurs only when calling through a literal dot chain (`@a.b(...)`)
- `@` takes the dot chain as its name expression, while `[]` / `++` / `--` apply to the resolved object: `@name[0]` ≡ `(@name)[0]` (writes into the variable denoted by the name), `@n++` increments that variable — not `@(name[0])` / `@(n++)`
- Indirect calls do not trigger TCO (self-recursion cannot be determined at compile time)
- `for-each`, `catch`, and function parameters do not accept `@` (fixed syntaxes that introduce new names)
- **Avoid modifying the target name string through `@` inside a loop**: if a `for` body modifies the variable that `@i` depends on, the loop-variable binding becomes uncontrollable, much like `goto` (not forbidden by syntax, but strongly discouraged).

## 10.2 Code reflection eval

`eval(str)` executes a string as code — code-level reflection, complementing `@` (name-level): `@` operates on existing names, while `eval` creates new code. Together they compose recursive reflection: code can be stored in a map, rewritten by a script, executed, and during execution dispatched again through `@`.

```js
eval("1+1;");                    // 2 — value of the last statement
eval("return 42;");              // 42 — return short-circuits
eval("var t = 10; t * 2;");      // 20 — multiple statements, returns last value
eval("");                        // null
```

- **Function form**, `eval` is a reserved word: `eval(str)` or `eval(str, map)`
- `str` is any expression; its run-time value must be a string
- Optional second argument `map`: **named parameters**, whose key names become usable names inside the code
- A third argument → `ArgError`; `import`/`link` inside the string → `ParseError` — they are top-level statements, whereas the eval body is a code block

```js
eval("a + b;", map{"a": 1, "b": 2});    // 3
var a = 100;
eval("a;", map{"a": 1});                // 1 — parameter shadows outer same-named variable
```

- **Scope**: the code reads the activation where it was called and that callable's definition chain (same rule as ordinary names), and can write through to outer variables of the same name; it does not see the caller's caller. `var`/`def` declarations are valid only within this code block and disappear when it finishes

```js
var x = 10;
eval("x + 1;");                 // 11 — reads outer variable
eval("x = 99; x;");             // 99 — writes through to outer variable, x becomes 99
eval("def g(a) { return a; } g(1);");  // 1 — def is valid only for this execution
```

- **Multi-layer eval**: code can assemble new strings and execute them in turn (recursive reflection)

```js
var s = "1+1;";
eval("return eval(s) * 2;");    // 4
var gen = "var t = \"3*3;\"; return eval(t) + 1;";
eval(gen);                      // 10 — generated code generates code
```

- **Errors**: syntax errors in the string → `ParseError`, catchable by `try/catch`; run-time errors inside the code follow the normal exception path
- **Combined with `@`**: `@` can be used inside an eval string for dynamic dispatch (`eval("return @(fn)(21);")`)
- **TCO**: self-recursion of a named function defined inside eval code is tail-recursive as usual; eval itself does not participate in tail recursion
- **`here()`**: inside an eval string it returns the position within the string (`file` is empty); pass the call-site position explicitly as a named parameter: `eval(str, map{"pos": here()})` (do not use `here` as the key name — inside eval code it is a reserved word, readable only via `@("here")`)

<div style="page-break-after: always;"></div>

---

# 11. import + scope + env

## 11.1 import

```js
import "math.axc" as math;    // source
import "math.axp" as math;    // compiled product
```

- `as NAME` is mandatory; omitting it is a syntax error
- Alias conflict (a var/def/link/import of the same name already in the current block) → `NameError`
- Importing the same module multiple times (under different aliases) is legal: defs are shared, data is isolated
- The body runs on the first execution; subsequent imports skip execution and copy the initial state directly
- Optional compile-time embed (`-c --embed`, see §11.5): imports are recursively resolved and embedded at compile time; in embed mode `link`/`env()` are compile errors, unresolvable imports are compile errors, circular imports are compile errors, and imported `.axp` files must have an empty unresolved-dependency list. The product is self-contained
- Non-top-level `import` is allowed inside blocks, functions, and `eval`, and is deterministically released when exiting scope; aliases cannot be removed with `remove` (to release early, overwrite via assignment `alias = null`)
- Cross-module variables may only be read and written, not created or deleted
- **Aliases are ordinary values**: `var x = p1` copies the instance (copies data only; fly and resources are shared); `p1 = value` discards the instance and puts the value in its place; a copy of an import instance rebinds its areas to the copy, so methods never touch the original instance's host objects

**import as a class pattern**: `as` is instantiation, the module is the class. The module body runs once as a template, and each `as` gets an independent module instance. You can write an `init()` method and various member methods:

```js
// point.axc
var px = 0;            // module body variable = instance member (stored in the module's persistent data)
var py = 0;

def init(x, y) {       // "constructor" — assignments use the module variables declared with var
    px = x;
    py = y;
}
def len() {
    return px * px + py * py;
}
```

```js
// usage
import "point.axc" as p1;
import "point.axc" as p2;
p1.init(3, 4);         // px=3, py=4 in module p1
p2.init(5, 6);         // px=5, py=6 in module p2
$io_print(string(p1.len()));  // 25
$io_print(string(p2.len()));  // 61 — data is isolated
```

**Instances can be stored in containers**: containers hold **copied instances** the same way bindings do — every hand-off copies (call arguments, return values, container literals/elements, `@("alias")`), so a container of instances is an **array of objects**. To use an element, **read it out** into a binding (container elements do not take dot chains in place):

```js
var ps = [p1, p2];     // two independent instances
var q = ps[0];         // read out — q is a full object: members and methods are intact
q.init(1, 1);          // methods operate on the copy's own storage
```

## 11.2 Namespace access

```js
import "math.axc" as math;
math.add(1, 2);       // calls math's add

b.ex.size(v);
```

## 11.3 Scope rules

- **Variable lookup**: the current activation's frames → the declaration frames of enclosing callables (a function-call frame is a boundary: lookup continues at the frame where that callable was declared, never returning to the caller's frames) → the entity's persistent `m_map`. Block/loop/catch/eval frames are transparent; the fallback is the running callable's own module. The activation anchor `^` (§13.3) moves the lookup start to the declaring activation — the non-destructive route to a shadowed outer name (nothing is deleted, the local shadow stays)
- **Module isolation**: different `import`/`link` aliases create independent modules whose variables do not share state
- **Frames**: block / function call / for / while / for-each create new frames and roll back on exit. Module top level has no frame
- **dot chains across modules**: a positional dot (`.` / `..` / `::`) makes only the chain's **terminal key** resolve in the target entity — intermediate segments still walk the running activation's definition chain first (so `.m.k` finds `m` in the frame, preserving module value-semantics isolation) — and the same holds for calls: `.g()` / `::g()` reach that entity's function even if the frame declares a same-named `def` or variable; only an unqualified `g()` sees the frame's same-named declaration

## 11.4 env

```js
env([".", "/usr/lib/alexis"]);   // set the current module's search paths
var paths = ["./mods"];
env(paths);                       // variables are supported
env(lst[".", "/usr/lib/alexis"]); // a lst of strings is also accepted
var saved = env();                // no argument: read back the list (vec) — env(saved) restores it later
```

Takes at most one argument (more → `ArgError`), which must be a `vec` or a `lst` whose elements are all strings; anything else (non-container, non-string element) → `TypeError`, leaving the module's list unchanged (the replacement list is built aside and committed whole). An **empty string** entry → `ConvError`. Non-existent entries are kept as written (not canonicalized), and the POSIX root `/` is kept as written too (it canonicalizes to an empty string). `env()` reads back only the module's **own** layer: the host's `set_search_paths` list and the CWD fallback are not included, so a round trip restores exactly what the script set. **Which layer a write lands in**: a call at module top level writes to the template, so every instance created afterwards starts with that list; a call inside a function/method writes only to that instance's list.

Path resolution (run time): absolute paths looked up directly → current module's env list in order (**defaults to `["."]` when `env()` has not been called: root module = main script's directory, sub-module = the module file's own directory**; `env(vec)`/`env(lst)` replaces the list, `env([])` clears it, `env()` with no argument returns the list as a `vec` without modifying it) → global paths added via AScript `-p` → unconditional fallback to process CWD. No other fallback exists. Existing paths are canonicalized (realpath: symlinks resolved, `..`/`.` normalized) — different spellings of the same file share a single module instance; paths that do not yet exist are kept as written. Hosts requiring sandbox isolation should restrict search paths.

## 11.5 embed

`AScript -c --embed file.axc` compiles a **pure `.axc` project** (the main script + its tree of relative imports) into a **single self-contained `.axp`**: all reachable modules are recursively resolved and embedded at compile time. The product can be copied to any machine and run directly with `-x`, with zero file dependencies and zero path resolution at run time.

Usage constraints (violations in embed mode are compile errors):

- **import paths**: absolute, or relative to **the directory of the module file** (the `"."` rule). Neither `env`, nor search paths, nor CWD fallback is consulted — unresolvable paths are compile errors
- **`link` is forbidden** (dlopen shared libraries cannot be packed)
- **`env()` is forbidden** (embedding is unrelated to `env`; `env` is a run-time mechanism)
- **Circular imports are forbidden** (A→B→A is a compile error; multiple paths referencing the same module in a DAG are legal and embedded once)
- **Importing a compiled `.axp`**: its dependency list must be empty (otherwise error) — only self-contained `.axp` files built with embed can be embedded
- **Legacy `.axc`** files that call `env()`/`link` at module top level cannot be embed-compiled without refactoring

```bash
AScript -c --embed main.axc     # → main.axp (self-contained)
AScript -x main.axp             # copy to any machine and run, no source tree needed
```

<div style="page-break-after: always;"></div>

---

# 12. link

## 12.1 link syntax

```js
link "mylib.so" as mylib;
```

- `as NAME` is mandatory, top level only
- Alias conflict (a var/def/link/import of the same name already exists in the same module) → `NameError`
- Non-top-level `link` is allowed inside blocks, functions, and `eval`, and is deterministically released on scope exit (fly released, **image stays loaded**); aliases cannot be removed with `remove` (to release early, overwrite via assignment `alias = null`)
- Linking the same `.so` multiple times (under different aliases) creates independent instances; multiple engines linking the same library in parallel share the image while keeping instances independent per engine. The image is loaded once per engine generation in the process, and is only re-dlopened (hot reload) after the last engine in the process is destroyed
- All four link ABI entry points are optional: `alexis_script_load` (once per engine's link, builds the template; dlopen itself is shared process-wide), `alexis_script_create` (once per instance), `alexis_script_release` (on instance destruction), `alexis_script_unload` (once per engine's link, when its last instance is released; the image itself is unloaded only when the process's last engine is destroyed)
- Load failure → script-side `ImportError: Cannot link: <path>`, with the loader's original message (`<detail>`) appended when the failure comes from the loader; no detail when path resolution fails
- Aliases are **ordinary values**: `var b2 = b` copies the instance — cloning the instance's store and **re-running `create` on the copy**, so `create` must accept an already-populated store and data must be copyable (or held via `make_ref`); the copy's areas rebind to the copy so methods never touch the original instance's host objects
- The script layer can only access functions registered by the link, never its internal data (see §13.4 for shielding rules and exceptions)

<div style="page-break-after: always;"></div>

---

# 13. dot chains

A dot chain is the unified access model. An ordinary dot (`a.b.c`) is the subset whose nav segment is empty. A positional dot (`..a.b.(c.d)`) is split into two parts by the `.(...)` bridge: the nav segment walks the module tree, and inside the bridge data access happens.

Chapter 6 introduced `var` declarations, assignment, and `[]` indexing. Chapters 11–12 introduced `import` and `link` — `import` creates a sub-**module**, and `link` mounts a native library under a module. The root script is itself a module. Modules form a tree:

## 13.1 The module tree

```
[root script]
 ├── import "math.axc" as math    // sub-module
 │    └── import "util.axc" as util   // grandchild module
 ├── link "base.so" as base
 └── import "geom.axc" as geom    // another sub-module
```

Each **module** (created by `import`) owns an independent scope (variables, functions, sub-modules, link references). A link is mounted under a module and provides native functions and area namespaces, but it is not a module — it cannot contain sub-modules or a variable scope. The root module is the jump target of `::`, and the parent module is the jump target of `..`.

## 13.2 dot chains

`a.b.c` is flattened into a chain at the expression level. The lookup order for each key segment is:

1. **Variable**: walk the definition chain of §11.3 — current activation's frames → enclosing callables' declaration frames → current module's `m_store`
2. **Sub-module**: direct `import` / `link` child of the current module
3. **link namespace**: cannot be read as a variable → `TypeError`

### Data access

If a key resolves to a variable and that variable is a container (map/vec/lst), subsequent keys perform data access:

```js
var d = map{"a": map{"b": 42}};
d.a.b              // 42 — "d" is a variable (map), subsequent keys access data
d.a.b = 99;        // write
d.a.newKey = 88;   // terminal key absent → created
```

- Read: terminal key absent → returns `null`
- Write: only the **terminal** key may be absent → created automatically; any missing intermediate segment → `KeyError`
- **Named-element constraint**: intermediate elements in a chain must be **named** — a variable or a navigation token (`.`/`..`/`::`). Computed values (temporaries such as function call results) do not support `.` cascading; use `[]` indexing:

```js
def f() { return map{"a": 42}; }
f().a              // not supported
f()["a"]           // 42 — use [] on computed values
var x = f();
x.a                // 42 — store in a variable first, then the variable chain works
```

### Module navigation

If a key finds no same-named variable along the definition chain (§11.3), sub-modules are checked:

```js
import "math.axc" as math;
math.add(1, 2);    // → sub-module math's add
```

- **Variable shadowing**: if the current frame has `var math`, the variable takes priority and sub-module `math` is unreachable
- A dot chain can only **drill down** into direct sub-modules; it cannot go up or jump to the root — use positional dot (§13.3) for those

### Function calls

`a.b(args)` looks for function `a` in the current module → if not found, checks link modules → `NameError`. `a.b.f(args)` first locates `a.b` (a module or variable), then looks up function `f` in the target module.

- In a dot-chain call, when a name exists but is **not callable** (including container elements) → `not a function: <type>`; when a name **does not exist** → `Undefined function: <name>` — qualified calls also report whether the name is a frame local of the caller or lives in its module store. **Bare-name** calls look up functions only, so data names also report `Undefined function`; non-callable entries in link/area stores likewise keep `Undefined function` (their native lookup uses the action branch, not the shared table)
- Chains cannot cross a callable: if a segment reads a callable and more segments follow before the terminal key, both reads and calls report `TypeError: cannot navigate beyond a callable`, rather than calling it and discarding the remainder

### Mixed dot+index

`.` and `[]` nest arbitrarily:

```js
var obj = map{"arr": [10, 20]};
obj.arr[0]          // dot → index → 10

var m = map{"a": map{"b": [1, 2, 3]}};
m.a.b[1]            // map → map → vec[1] → 2
m.a.b[null] = 99;   // dot + null write → push_back
```

## 13.3 Positional dot

A dot chain prefixed with `..` / `::` / `.` specifies its starting point explicitly. The chain resolves through the module tree and reaches ordinary members at its end: variables, functions, and container elements can all be read, written, or called without a bridge (`.math.mv` → 7, `.bm.a`, `.bv[0]`, `.math.add(1, 2)`, `..f(5)`); link functions are likewise directly callable, while link data remains invisible (§13.4). `.(...)` is an explicit **chain-terminal** re-entry: inside the bridge, resolution starts anew from the value located before the bridge (`.bm.(a)` reads map key `a`).

| Prefix | Meaning | Example |
|--------|---------|---------|
| `.`  | lock onto current module | `.a.b` (current → sub-module a → variable b) |
| `..` | parent module (stackable, usable mid-chain) | `..x`, `a..b`, `....x` |
| `::` | root module (chain start only) | `::x`, `::a.b.(c)` |

```
.x               → current module → x
.a.b             → current → sub-module a → sub-module b or variable b
.a.(b)           → current → a → bridge: look up b from there (chain-terminal, no further segments allowed)

..x              → parent module → x
..f(args)        → parent module function call (no bridge)
....x            → two levels up → x

::x              → root module → x
::a.b.(c)        → root → sub a → sub b → bridge: look up c from there
```

Root module base = the script's directory (when executing a file, `home_dir` is the script's directory; `::`/`..` root navigation is independent of CWD).

### `..` mid-chain

```
a..b             → enter sub-module a → back to parent level → find sibling module b
a....b           → enter a → two levels up → find b
```

### The activation anchor `^`

`^` heads a chain and moves the start of **name lookup** from the running activation to the activation where the current callable was declared. It is not entity navigation: names after `^` resolve outward from there by the ordinary definition-chain rule (enclosing blocks at declaration site → parent activation → … → module store).

```js
def outer() {
    var x = 1;
    def inner() {
        var x = 2;
        ^x;          // 1 — declaring activation's x; local shadow is skipped
        ^x = 9;      // writes parent slot; inner's own x stays 2
        ^x += 1;     // compound write, same target rule
        ^^x;         // grandparent activation
        ^m.a;        // parent activation's m, then value chain .a
        ^g();        // call a function declared in the parent activation
    }
    return inner();
}
```

- **The unit is the activation, not the frame**: block / loop / catch / eval frames do not count as a level; `^^` is the parent's parent. Each `^` is one activation
- **Chain head only, followed by a name**: `^..x`, `^.x`, `^(...)` are compile errors; `^` cannot appear mid-chain (between two operands it is XOR, §2.2)
- **The parent activation must exist**: at module top level, or inside a function declared at module top level, `^` → `NavError: ^ exceeds activation depth` — it does not silently fall back to the module store. When the parent activation exists but the name is not on that chain, ordinary lookup continues outward and ends in the module store
- **Ownership is unchanged**: `remove ^x` throws `TypeError` (variable slots cannot be removed); `remove ^m.a` removes the element — content, not a slot
- **`@` shares the grammar**: `@("^x")`, `@("^" + name)` — path strings are parsed by the same parser, with no second door
- **Not a nav prefix**: `^` does not open a `.(...)` bridge (a bridge requires `.` / `..` / `::`) — `^x.(a)` is a compile error, not only `.(` immediately following `^`

### The `.(...)` bridge

Before the bridge is the nav segment (navigation tokens and names); the bridge re-enters resolution from the value located by that segment — so the value's own keys and elements are reachable (`.bm.(a)`, `.bv.([0])`), and bridge targets also support assignment and `remove` (`.bm.(a) = 99`, `remove .bd.(x)`).

**A bridge must carry a nav prefix and be chain-terminal**: the chain before `.(` must start with `.` / `..` / `::` — `..a.(b)`, `::x.(b)` are legal; `a.(b)` (bridging directly off an ordinary name) is a compile error (use `a.b` for ordinary member access), and a bare `.(b)` is not a bridge at all — it parses as a call form and reports `NameError: empty function name` at run time. Nothing may follow the bridge (including calls): `.a.(f)(args)` is a parse error — call directly on the chain (`.a.f(args)`), and chained bridges (`.a.(b).(c)`) are likewise rejected.

> A bridge is not required by the grammar — unbridged chains read, call, and write just as well; a bridge explicitly states "re-enter from the located value".

```
..a.b.c.(d.e)
// nav segment: parent→a→b→c
// bridge: dot chain d.e starting from c

..a.b.c.(x[0])
// same nav segment → bridge: find var x starting from c, then [0]
```

- `.(...)` accepts literals only (string key / int_64 index / null); expressions are not supported
- `.(...)` appears only at the end of a chain; empty `()` is a no-op (passes through the chain's value)
- The pre-bridge segment may land on a value; bridging into a non-container → `TypeError`; if a container is located there, reads, writes, and `remove` work inside the bridge

### Constraints

- `..` and `.` may not be adjacent (`...` is illegal)
- `::` is forbidden mid-chain
- `..` may be repeated (`....` = two levels up)
- `[]` on a positional chain works the same as on an ordinary chain (`::math.mvv[0]`)
- **`[]` inside a dot chain accepts literals only** (integer, string, null, including `-N` constant folding) — a variable index in a chain (`d.a[i]`) is a compile error; when dynamic computation is needed, construct the path string by concatenation and access it via `@(path)` reflection. Bare `v[i]` is an ordinary index expression (not in a chain) and accepts any subscript
- Cross-module **variables**: existing variables may be read and written, not created or deleted (import module rule)
- Cross-module **container values**: container keys are accessible after bridging
- `..` beyond tree depth → `NavError`
- **link data shielding**: a link module's internal data is completely invisible to scripts — reads/writes/removes all throw `TypeError`. See §13.4

> `@` is valid only at the chain head (see §10). For cross-module reflection, combine them: `var fn = ..cb; @(".." + fn)(args);`.

## 13.4 remove

`remove` is a right-associative unary prefix expression (at the same precedence level as `@`, consumed by the same suffix-parsing layer, so it binds **tighter** than `!` / `~` / `+` / `-` — `remove -x` is a syntax error) returning `bool`.
It can be used in expression contexts: `var r = remove m.k; r;` — `r` is `true` (actually removed) or `false` (key/index absent, silent no-op). The operand must be a container element access, a link area instance/namespace, or an `@()` dynamic path pointing to either; any other form — variables, functions, `import`/`link` aliases, `^x`, literals, call results, slices — reports `TypeError` at **run time**.

### Stack-scope lifetimes

Variables, `def` functions, and `import`/`link` aliases follow stack-scope lifetimes and **cannot be removed with `remove`**:

```js
remove x;             // ❌ TypeError (variable slots cannot be removed)
remove func_name;     // ❌ TypeError (function definitions cannot be removed)
remove alias;         // ❌ TypeError (import / link aliases cannot be removed)
```

- To restrict local lifetimes, use block scoping (`{ ... }`); to release a value or handle held by a variable early, overwrite it via assignment (e.g. `x = null;`)

### Container element removal

`remove var[key]` / `remove m.key` — supports the full index range; absent keys or out-of-bounds indices silently return `false`.

| Type | Index | Behaviour | Cost |
|------|-------|-----------|------|
| map | key present | erase → `true` | O(log n) |
| map | key absent | no-op → `false` | O(log n) |
| vec | `0 ~ size-1` / `-1` | remove element, shift remaining → `true` | O(n) |
| vec | out of bounds / empty vec | no-op → `false` | O(1) |
| lst | `0 ~ size-1` / `-1` | remove node → `true` | O(n) |
| lst | out of bounds / empty lst | no-op → `false` | O(1) |
| non-container | any | TypeError | — |

> A `null` index is illegal (`remove a[null]` → `ConvError`); use `remove a[-1]` to drop the last element.

### link/area remove rules

An import/link `as` alias is an **ordinary value** — a bare read (`var x = alias`) copies the instance, overwriting discards the instance, and every hand-off (call arguments, return values, container literals/elements, `@("alias")`) copies the same way. A copy belongs to wherever it lands: bound to a variable or parameter, `..` from the copy resolves to the module holding that binding; a temporary copy that never lands has no parent. The copy is independent of the original (its own store and sub-module instances), so later overwriting the original does not affect it. link additionally shields dot writes (`alias.x = v` → `TypeError`); dot writes on an import are allowed (writing into the import entity's `m_store`), and a write landing on a nested alias slot discards that handle and puts the value in its place.

A link module's internal data is **completely shielded** from scripts. Area instances/namespaces (mounted under a link, holding a host object's anyptr) **may be removed** — removing destroys the host object (anyptr destructor → host object deleted); **functions (callables) and data variables may not be removed**. After an instance/namespace is removed, further script access to that path throws an error.

| Target | Syntax | Behaviour |
|--------|--------|-----------|
| area instance | `remove b.inst` / `remove @("b.inst")` | ✅ removal allowed (host object destroyed) |
| area namespace | `remove b.fs` | ✅ removal allowed (same as instance) |
| link/area function | `remove ts.set` / `remove b.fs.open` | ❌ TypeError (callable is not an object, removal forbidden) |
| link data variable | `remove ts.data_x` | ❌ TypeError (link data shielded) |
| area data variable | `remove b.at_f` | ❌ TypeError (neither object nor callable) |
| positional dot | `remove .ts.data_x` | ❌ TypeError (same as ordinary dot) |
| @ reflection | `remove @("ts.data_x")` | ❌ TypeError (@ matches direct syntax) |

> **`@` and direct syntax have identical semantics**: `remove @("b.x")` ≡ `remove b.x`. `@` is only indirect addressing and does not change the semantics of the operation.
>
> **Native interop**: none of the script-layer restrictions above apply to native code — C++ functions of different link modules can reach each other's data via `iload`/`remove`; data shielding applies only to the script layer.

<div style="page-break-after: always;"></div>

---

# 14. Multithreading

AScript supports multithreading through the `$thd_xxx` extension functions. Each thread owns an independent engine instance; threads are completely isolated and share data only through the `$kv` module.

## 14.1 API

| Function | Description |
|----------|-------------|
| `$thd_create(source, params?, path?)` | create a thread, returns handle (anyptr) |
| `$thd_join(handle)` | block until the thread finishes, returns the child engine's exec result |
| `$thd_running(handle)` | query whether the thread is still running |
| `handle = null;` | release the handle, force interrupt + reclaim (triggers destructor) |

- **source** (required): source code string; simple statements end with `;` (compound statements end with `}`)
- **params** (optional map): key-value pairs written into the child engine's root scope, directly accessible by variable name in the child script
- **path** (optional string): `home_dir`, used for `import` resolution; empty string if omitted
- The child engine **inherits all** parent engine settings (runtime + paths + hook + pipe)

## 14.2 Inter-thread communication

The only shared state across threads is the `$kv` global key-value pool. Typical handshake pattern:

```js
// parent thread
var h = $thd_create("$kv_store(\"child.ready\", true);", map{});
while (!$kv_has("child.ready")) { $sys_sleep(10); }
$kv_store("parent.greet", "hello");
while (!$kv_has("child.ack")) { $sys_sleep(10); }
$thd_join(h);
h = null;
```

## 14.3 Notes

- **Value-passing semantics**: the `params` map is written into the child engine's root scope; `$thd_create` itself does not validate literals and passes anyptr through as well (for cross-thread shared state use `$kv` — `$kv_store`/`$kv_cas` reject anyptr → TypeError)
- **String concatenation**: AScript uses `+` to concatenate strings (shared with numeric addition)
- **Semicolons**: simple statements (assignment/call/declaration, etc.) must end with `;`, otherwise ParseError; compound statements (`if`/`while`/`for`/`def`/blocks) end with `}` and do not require a trailing semicolon
- **Lifecycle**: `h = null;` (or leaving block scope) triggers the destructor: interrupt running engine → join thread → destroy engine; even without manual overwrite, reclamation is complete — the handle is released when the engine is destroyed (interrupt → join → destroy), just deferred until then
- **hook/pipe inheritance**: the child engine inherits the parent engine's hook and pipe configuration; if the parent engine's pipe callbacks are bound to a GUI thread, ensure thread safety when called from child threads

---

# Appendix A: AScript CLI usage

```bash
AScript file.axc               # execute a file
AScript -e 'code...'           # execute inline code
AScript -c file.axc            # compile to .axp
AScript -c -e 'code...'        # compile inline code
AScript -c -o out.axp f.axc    # specify compile output
AScript -c -z --target both f.axc # compress and emit both bytecode and AST
AScript -c --embed f.axc       # self-contained compile
AScript -x file.axp            # execute compiled product
AScript -j file.axc            # print AST
AScript -b file.axc            # print bytecode disassembly (use --no-opt for unoptimised instructions)
AScript -i                     # interactive REPL
AScript -p /path -p /lib       # add search path
AScript --overflow-check       # enable overflow checking
AScript --max-stack N          # frame depth limit (default 1024)
AScript --max-vecfill N        # vec fill limit (default 0 = unlimited)
AScript --hook                 # trap printing (on by default)
AScript --no-hook              # trap printing (off)
AScript --doc [re]             # extension function manual
AScript --toc [re]             # extension function name list (compact form of --doc, no descriptions)
AScript -v                     # version
AScript -h                     # help
```

Rules:

- `-c` / `-x` / `-j` / `-b` / `-f` are mutually exclusive; combining them reports an error
- `-o`, `-z/--compress`, `--target`, and `--embed` take effect only with `-c` (error in other modes)
- Unknown option / missing argument / invalid number → error on stderr + exit code 2
- Script execution failure → exit code = engine error code (e.g. ParseError=11, RuntimeError=16; §8.8 lists types only, not numbers)
- Compilation failure → exit code 16 (fixed CLI return code for compile failure, regardless of error type)
- Suffix convention: `.axc` for source, `.axp` for compiled products. Top-level execution sniffs content without enforcing suffixes; during `import`, explicit `.axc` parses as source only (loading a compiled product → ImportError), while `.axp` and suffix-less paths fall back by content
