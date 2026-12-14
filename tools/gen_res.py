#!/usr/bin/env python3
"""Generate res.cpp from JSON resource files.

Usage:
    python3 gen_res.py <res_dir> <namespace> <output_path>

Example:
    python3 gen_res.py res/ core src/core/res.cpp

Key convention:
    - Files directly in res/<namespace>/ -> key is just filename (e.g. "io.json")
    - Files in subdirectories like res/<namespace>/xxx/a.json -> key is "xxx/a.json"
    - A .md file is converted to the block model by md2js.py and embedded under the
      same stem with a .json key (lang.md -> "lang.json"), compact on the wire
"""
import sys
import os
import json
import glob

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import md2js


def validate_hint_doc(obj, source):
    """Validate hint JSON against doc/hint-contract.md (skips non-hint files like cli/*.json)."""
    if not isinstance(obj, dict):
        return
    hint_keys = {'keywords', 'literals', 'builtins', 'functions', 'defines',
                 'variables', 'areas', 'prototypes', 'search_paths'}
    if not (set(obj.keys()) & hint_keys):
        return

    def fail(msg):
        raise ValueError(f'{source}: {msg}')

    def check_overloads(section, mapping):
        if not isinstance(mapping, dict):
            fail(f'{section} must be an object')
        for fn, ovs in mapping.items():
            if not isinstance(ovs, list):
                fail(f'{section}.{fn} must be an array')
            for i, ov in enumerate(ovs):
                if not isinstance(ov, dict):
                    fail(f'{section}.{fn}[{i}] must be an object')
                if 'brackets' in ov and ov['brackets'] not in ('()', '[]', '{}'):
                    fail(f'{section}.{fn}[{i}].brackets must be (), [] or {{}}')
                if 'param' in ov:
                    if not isinstance(ov['param'], list):
                        fail(f'{section}.{fn}[{i}].param must be an array')
                    for j, p in enumerate(ov['param']):
                        if not isinstance(p, dict) or not isinstance(p.get('key'), str) or not p['key']:
                            fail(f'{section}.{fn}[{i}].param[{j}].key must be a non-empty string')
                if 'spawn' in ov:
                    sp = ov['spawn']
                    if (not isinstance(sp, dict) or not isinstance(sp.get('proto'), str)
                            or not sp['proto'] or not isinstance(sp.get('arg'), int) or sp['arg'] < 0):
                        fail(f'{section}.{fn}[{i}].spawn must be {{"proto": str, "arg": int>=0}}')

    def check_area_map(section, mapping):
        if not isinstance(mapping, dict):
            fail(f'{section} must be an object')
        for name, area in mapping.items():
            if not isinstance(area, dict):
                fail(f'{section}.{name} must be an object')
            if 'desc' in area and not isinstance(area['desc'], str):
                fail(f'{section}.{name}.desc must be a string')
            if 'functions' in area:
                check_overloads(f'{section}.{name}.functions', area['functions'])

    if 'keywords' in obj:
        if not isinstance(obj['keywords'], dict):
            fail('keywords must be an object')
        for kw, forms in obj['keywords'].items():
            if not isinstance(forms, list):
                fail(f'keywords.{kw} must be an array')
            for i, f in enumerate(forms):
                if not isinstance(f, dict) or not isinstance(f.get('sig'), str):
                    fail(f'keywords.{kw}[{i}].sig must be a string')
    if 'literals' in obj:
        if not isinstance(obj['literals'], dict):
            fail('literals must be an object')
        for lit, val in obj['literals'].items():
            if not isinstance(val, dict):
                fail(f'literals.{lit} must be an object')
    if 'builtins' in obj:
        check_overloads('builtins', obj['builtins'])
    if 'functions' in obj:
        check_overloads('functions', obj['functions'])
    if 'areas' in obj:
        check_area_map('areas', obj['areas'])
    if 'prototypes' in obj:
        check_area_map('prototypes', obj['prototypes'])


def compact_json(content, source='<json>'):
    """Validate and remove whitespace from JSON, preserving string content."""
    obj = json.loads(content)
    validate_hint_doc(obj, source)
    return json.dumps(obj, separators=(',', ':'), ensure_ascii=False)


def sanitize_var_name(name):
    """Convert filename to valid C++ variable name."""
    return name.replace('/', '__').replace('.', '_').replace('-', '_')


def main():
    if len(sys.argv) != 4:
        print(f"Usage: {sys.argv[0]} <res_dir> <namespace> <output_path>", file=sys.stderr)
        sys.exit(1)

    res_dir = sys.argv[1]
    namespace = sys.argv[2]
    output_path = sys.argv[3]

    os.makedirs(os.path.dirname(output_path) or '.', exist_ok=True)

    files = sorted(glob.glob(os.path.join(res_dir, '**', '*.json'), recursive=True) +
                   glob.glob(os.path.join(res_dir, '**', '*.md'), recursive=True))

    if not files:
        print(f"Warning: No resource files found in {res_dir}", file=sys.stderr)

    lines = []
    lines.append(f'// Auto-generated by gen_res.py')
    lines.append(f'#include "res.h"')
    lines.append(f'#include <unordered_map>')
    lines.append(f'')

    entries = []
    seen = set()

    for path in files:
        rel_path = os.path.relpath(path, res_dir)
        parts = rel_path.replace(os.sep, '/').split('/')
        if len(parts) >= 2:
            key = '/'.join(parts[1:])
        else:
            key = parts[0]

        with open(path, 'r', encoding='utf-8') as f:
            content = f.read()
        if path.endswith('.md'):
            key = os.path.splitext(key)[0] + '.json'
            try:
                compacted = md2js.to_json(content, compact=True, source=path)
            except md2js.LangError as e:
                print(e, file=sys.stderr)
                sys.exit(1)
        else:
            try:
                compacted = compact_json(content, source=path)
            except (json.JSONDecodeError, ValueError) as e:
                print(e, file=sys.stderr)
                sys.exit(1)

        if key in seen:
            print(f"Duplicate resource key: {key}", file=sys.stderr)
            sys.exit(1)
        seen.add(key)

        var_name = f'{namespace}__{sanitize_var_name(key)}'
        entries.append((var_name, key, compacted))

    for var_name, key, compacted in entries:
        lines.append(f'static const char* {var_name} = R"RES({compacted})RES";')

    lines.append(f'')

    map_name = f'{namespace}_res_map'
    lines.append(f'static const std::unordered_map<std::string, const char*> {map_name} = {{')

    for var_name, key, _ in entries:
        lines.append(f'    {{"{key}", {var_name}}},')

    lines.append(f'}};')
    lines.append(f'')

    lines.append(f'namespace {namespace} {{')
    lines.append(f'    const char* get_res(const std::string& name) {{')
    lines.append(f'        auto it = {map_name}.find(name);')
    lines.append(f'        return it != {map_name}.end() ? it->second : nullptr;')
    lines.append(f'    }}')
    lines.append(f'}}')
    lines.append(f'')

    with open(output_path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))

    print(f'Generated {output_path} with {len(entries)} resources')


if __name__ == '__main__':
    main()
