#!/usr/bin/env python3
"""Inventory the pinned installed MNN core SDK for the C89 bridge."""
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent.parent
DESTINATION = ROOT / 'docs/mnn-upstream-api.json'
RECORDS = {'CXXRecordDecl', 'RecordDecl'}
CALLABLES = {'FunctionDecl', 'CXXMethodDecl', 'CXXConstructorDecl',
             'CXXDestructorDecl', 'CXXConversionDecl'}
TEMPLATES = {'FunctionTemplateDecl', 'ClassTemplateDecl'}
DECLARATIONS = RECORDS | CALLABLES | TEMPLATES | {
    'EnumDecl', 'TypedefDecl', 'TypeAliasDecl', 'FieldDecl', 'VarDecl',
    'AccessSpecDecl', 'NamespaceDecl', 'FriendDecl',
}


def installed_headers(source):
    cmake = (source / 'CMakeLists.txt').read_text()
    paths = re.findall(
        r'list\(APPEND MNN_(?:EXPR_)?PUB_HDRS "\$\{CMAKE_CURRENT_SOURCE_DIR\}/(include/MNN/[^"]+)"\)',
        cmake)
    if not paths:
        raise ValueError('Cannot find upstream installed MNN core headers')
    return sorted(set(paths))


def flatten_locations(node, current=None):
    """Clang omits a repeated file in its serialized source locations."""
    loc = node.get('loc', {})
    actual = loc.get('expansionLoc', loc)
    current = actual.get('file', current)
    node['origin'] = current
    for child in node.get('inner', []):
        current = flatten_locations(child, current)
    return current


def ast_for(source, headers, clang, vulkan_include):
    work = ROOT / 'build/mnn-inventory'
    work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=work) as workspace:
        workspace = Path(workspace)
        unit = workspace / 'public.cpp'
        prefix = '#include <vulkan/vulkan_core.h>\n' if vulkan_include else ''
        unit.write_text(prefix + ''.join(f'#include "{name}"\n' for name in headers))
        args = [clang, '-std=c++17', '-fsyntax-only',
                '-Wno-deprecated-declarations',
                '-I' + str(source), '-I' + str(source / 'include'), str(unit)]
        if vulkan_include:
            args.extend(['-DMNN_VULKAN', '-I' + str(vulkan_include)])
        ast_path = workspace / 'ast.json'
        with ast_path.open('w') as output:
            subprocess.run(args + ['-Xclang', '-ast-dump=json'], stdout=output, check=True)
        tree = json.loads(ast_path.read_text())
        macros = subprocess.check_output(
            [arg for arg in args if arg != '-fsyntax-only'] + ['-E', '-dM'], text=True)
    return tree, macros


def declarations(tree, source, headers):
    flatten_locations(tree)
    paths = {str(source / header): header for header in headers}
    rows = {}
    anonymous = {}

    def locate_typedefs(node):
        if node.get('kind') == 'TypedefDecl' and node.get('origin') in paths:
            for tag_type in node.get('inner', []):
                tag = tag_type.get('ownedTagDecl')
                if tag and not tag.get('name'):
                    anonymous[tag['id']] = node['name']
        for child in node.get('inner', []):
            locate_typedefs(child)

    def type_of(node):
        value = node.get('type', {}).get('qualType', '')
        return value.replace(str(source) + '/', '').replace('std::__cxx11::', 'std::')

    def constant(node):
        if node['kind'] == 'ConstantExpr' and 'value' in node:
            return int(node['value'])
        for child in node.get('inner', []):
            value = constant(child)
            if value is not None:
                return value
        return None

    def walk(node, scope=(), access='public', friend=False, template=()):
        kind = node.get('kind')
        if kind in {'TranslationUnitDecl', 'LinkageSpecDecl'}:
            for child in node.get('inner', []):
                walk(child)
            return
        header = paths.get(node['origin'])
        if not header or node.get('isImplicit') or kind not in DECLARATIONS:
            return
        children = node.get('inner', [])
        specialization = any(c['kind'] == 'TemplateArgument' for c in children)
        if (kind in CALLABLES | TEMPLATES and node.get('previousDecl')
                and not specialization):
            return
        if access == 'private':
            return
        local = node.get('name') or anonymous.get(node.get('id'), '')
        if kind == 'NamespaceDecl' and not local:
            return  # Implementation helpers in anonymous namespaces.
        unnamed_enum = False
        if kind == 'EnumDecl' and not local and children:
            enumerator = next(c for c in children if c['kind'] == 'EnumConstantDecl')
            spelling = type_of(enumerator)
            if re.fullmatch(r'(\w+::)*\w+', spelling):
                local = spelling.split('::')[-1]
            else:
                local = 'enum_' + enumerator['name']
                unnamed_enum = True
        name = '::'.join(scope + ((local,) if local else ()))
        if kind in TEMPLATES:
            parameter_kinds = {'TemplateTypeParmDecl', 'NonTypeTemplateParmDecl',
                               'TemplateTemplateParmDecl'}
            parameters = [c.get('name', type_of(c)) for c in children
                          if c['kind'] in parameter_kinds]
            for child in children:
                if child['kind'] in CALLABLES | RECORDS:
                    walk(child, scope, access, friend, parameters)
            return
        if kind == 'FriendDecl':
            for child in children:
                if child['kind'] in CALLABLES:
                    walk(child, scope, access, True)
            return
        if kind in RECORDS and not node.get('completeDefinition'):
            if local and not node.get('previousDecl'):
                row = {'header': header, 'name': name, 'kind': 'opaque'}
                rows[(name, 'opaque', '')] = row
            return
        if kind == 'NamespaceDecl' or (kind in RECORDS and not local):
            members = 'private' if node.get('tagUsed') == 'class' else access
            for child in children:
                if child['kind'] == 'AccessSpecDecl':
                    members = child['access']
                else:
                    walk(child, scope + ((local,) if local else ()), members)
            return
        if not local:
            return
        row = {'header': header, 'name': name, 'kind': kind}
        if access != 'public':
            row['access'] = access
        if template:
            row['template'] = template
        signature = type_of(node)
        if signature:
            row['type'] = signature
        if kind in CALLABLES:
            row['parameters'] = [
                {'name': child.get('name', ''), 'type': type_of(child),
                 **({'default': True} if child.get('init') else {})}
                for child in children if child['kind'] == 'ParmVarDecl']
            arguments = [type_of(child) for child in children
                         if child['kind'] == 'TemplateArgument']
            if arguments:
                row['template_arguments'] = arguments
            for flag in ['virtual', 'pure', 'explicitlyDeleted', 'variadic']:
                if node.get(flag):
                    row[flag] = True
            if node.get('storageClass') == 'static':
                row['static'] = True
            if friend:
                row['friend'] = True
            signature += repr(arguments)
        if kind == 'EnumDecl':
            if unnamed_enum:
                row['anonymous'] = True
            current = -1
            values = []
            for entry in children:
                if entry['kind'] != 'EnumConstantDecl':
                    continue
                explicit = constant(entry)
                current = current + 1 if explicit is None else explicit
                values.append({'name': entry['name'], 'value': current})
            row['values'] = values
        if kind in RECORDS:
            row['tag'] = node['tagUsed']
            definition = node.get('definitionData', {})
            if definition.get('isAbstract'):
                row['abstract'] = True
            if (definition.get('defaultCtor', {}).get('exists')
                    and not definition.get('hasUserDeclaredConstructor')):
                row['implicit_default'] = True
            if not definition.get('dtor', {}).get('userDeclared'):
                row['implicit_destructor'] = True
            rows.pop((name, 'opaque', ''), None)
            members = 'private' if row['tag'] == 'class' else 'public'
            for child in children:
                if child['kind'] == 'AccessSpecDecl':
                    members = child['access']
                else:
                    walk(child, scope + (local,), members)
        key = (name, kind, signature)
        if key not in rows:
            rows[key] = row

    locate_typedefs(tree)
    walk(tree)
    return [rows[key] for key in sorted(rows)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', default=ROOT / '.cache/deps-build/x86_64-linux-gnu/mnn/source', type=Path)
    parser.add_argument('--clang', default='clang++')
    parser.add_argument('--vulkan-include', type=Path)
    parser.add_argument('--write', action='store_true')
    options = parser.parse_args()
    if options.write and not options.vulkan_include:
        parser.error('--write requires the pinned Vulkan headers for the full inventory')
    source = options.source.resolve()
    headers = installed_headers(source)
    tree, macros = ast_for(source, headers, options.clang, options.vulkan_include)
    public = declarations(tree, source, headers)
    pins = json.loads((ROOT / 'cmake/dependencies.json').read_text())
    public_macros = []
    for line in macros.splitlines():
        match = re.match(r'#define (MNN_\w+|HALIDE_\w+|AUTOTIME|FUNC_PRINT(?:_ALL)?)(\([^ ]*\))?\s*(.*)', line)
        if match and (match[1] != 'MNN_VULKAN'):
            public_macros.append({'name': match[1], 'parameters': match[2], 'value': match[3]})
    data = {'dependency': pins['mnn'], 'headers': headers, 'declarations': public,
            'macros': sorted(public_macros, key=lambda x: x['name'])}
    if options.write:
        DESTINATION.write_text(json.dumps(data, indent=2) + '\n')
    else:
        expected = json.loads(DESTINATION.read_text())
        if not options.vulkan_include:
            expected['declarations'] = [d for d in expected['declarations']
                                        if not d['name'].startswith('MNNVulkan')]
        if data != expected:
            raise SystemExit('Installed MNN core API inventory differs from the recorded pin')
    print(f"{len(headers)} installed headers and {len(public)} declarations")
    print(', '.join(f'{kind}={count}' for kind, count in sorted(Counter(x['kind'] for x in public).items())))


if __name__ == '__main__':
    main()
