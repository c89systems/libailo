#!/usr/bin/env python3
"""Generate typed C89 bindings from the installed MNN core SDK inventory."""
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
import argparse
from collections import Counter
from dataclasses import dataclass, replace
import json
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parent.parent
OPERATOR = {
    '=': 'assign', '==': 'equal', '!=': 'not_equal', '<': 'less',
    '<=': 'less_equal', '>': 'greater', '>=': 'greater_equal', '+': 'add',
    '-': 'subtract', '*': 'multiply', '/': 'divide', '[]': 'at',
    '->': 'pointer', '()': 'invoke',
}
SCALARS = {
    'void': 'void', 'bool': 'ailo_bool', 'char': 'char',
    'signed char': 'signed char', 'unsigned char': 'unsigned char',
    'short': 'short', 'unsigned short': 'unsigned short',
    'int': 'int', 'unsigned int': 'unsigned int', 'long': 'long',
    'unsigned long': 'unsigned long', 'size_t': 'size_t', 'float': 'float',
    'double': 'double', 'int8_t': 'signed char', 'uint8_t': 'unsigned char',
    'int16_t': 'short', 'uint16_t': 'unsigned short', 'int32_t': 'ailo_i32',
    'uint32_t': 'ailo_u32', 'int64_t': 'ailo_i64', 'uint64_t': 'ailo_u64',
    'VkDeviceSize': 'ailo_u64',
}
C_RESERVED = set('auto break case char const continue default do double else enum extern float for goto int long register return short signed sizeof static struct switch typedef union unsigned void volatile while'.split())
PREAMBLE = '/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */\n'
# Keep declarations without native definitions in the inventory. Recheck
# availability when changing the MNN pin.
UNIMPLEMENTED = {
    '3.6.2': {
        'MNN::CV::Matrix::I',
        'MNN::CV::Matrix::InvalidMatrix',
        'MNN::CV::Matrix::dump',
        'MNN::CV::Matrix::getMaxScale',
        'MNN::CV::Matrix::getMinScale',
        'MNN::CV::Matrix::getMinMaxScales',
    },
}


def words(name):
    name = re.sub(r'([A-Z]+)([A-Z][a-z])', r'\1_\2', name)
    name = re.sub(r'([a-z0-9])([A-Z])', r'\1_\2', name)
    return re.sub(r'[^a-zA-Z0-9]+', '_', name).strip('_').lower()


def cname(native):
    if native.startswith('MNNVulkan'):
        native = native.removeprefix('MNN')
    return 'ailo_mnn_' + words(native.removeprefix('MNN::'))


def split_types(text):
    parts = []
    start = depth = 0
    for index, char in enumerate(text):
        if char in '<([':
            depth += 1
        elif char in '>)]':
            depth -= 1
        elif char == ',' and not depth:
            parts.append(text[start:index].strip())
            start = index + 1
    return parts + [text[start:].strip()] if text else []


def result_type(text):
    depth = 0
    for index, char in enumerate(text):
        if char == '<':
            depth += 1
        elif char == '>':
            depth -= 1
        elif char == '(' and not depth:
            return text[:index].strip()
    raise ValueError('missing parameter list: ' + text)


@dataclass(frozen=True)
class Type:
    cpp: str
    abi: str
    kind: str
    constant: bool = False
    indirect: str = ''
    arguments: tuple = ()

    @property
    def qualified(self):
        return ('const ' if self.constant else '') + self.cpp

    @property
    def value(self):
        return not self.indirect and self.cpp != 'void'

    def ctype(self, incoming):
        borrowed = self.indirect or self.kind == 'opaque'
        constant = self.constant or incoming and self.kind == 'opaque' and self.value
        return ('const ' if borrowed and constant else '') + self.abi + (' *' if borrowed else '')

    def prepare(self, name):
        if self.kind == 'opaque':
            native = 'const ' + self.cpp if self.value else self.qualified
            ptr = f'reinterpret_cast<{native} *>({name})'
            if self.indirect == '*':
                return ptr
            return f'std::move(*{ptr})' if self.indirect == '&&' else f'*{ptr}'
        if self.indirect == '&' and self.kind == 'scalar' and self.cpp == self.abi:
            return '*' + name
        if self.indirect:
            if self.indirect != '*' or self.kind != 'scalar' or self.abi in {
                'ailo_bool', 'ailo_i64', 'ailo_u64',
            }:
                raise ValueError('indirect scalar conversion: ' + self.cpp)
            return f'reinterpret_cast<{self.qualified} *>({name})'
        if self.abi in {'ailo_i64', 'ailo_u64'}:
            return f'to_native({name})'
        return f'static_cast<{self.cpp}>({name})'

    def publish(self, expression):
        if self.kind == 'opaque':
            if self.indirect == '&':
                expression = '&(' + expression + ')'
            elif not self.indirect:
                expression = f'new {self.cpp}({expression})'
            return f'reinterpret_cast<{self.ctype(False)}>({expression})'
        if self.indirect:
            if self.indirect == '&':
                expression = '&(' + expression + ')'
            return f'reinterpret_cast<{self.ctype(False)}>({expression})'
        if self.abi in {'ailo_i64', 'ailo_u64'}:
            return ('from_signed' if self.abi == 'ailo_i64' else 'from_unsigned') + f'({expression})'
        return f'static_cast<{self.abi}>({expression})'


class Generator:
    def __init__(self, inventory):
        self.version = inventory['dependency']['version']
        self.entries = inventory['declarations']
        self.types = {e['name']: e for e in self.entries
                      if e['kind'] in {'CXXRecordDecl', 'EnumDecl', 'opaque'}}
        self.aliases = {e['name']: e['type'] for e in self.entries
                        if e['kind'] in {'TypedefDecl', 'TypeAliasDecl'}
                        and e['name'] not in self.types}
        self.containers = {}
        self.callbacks = {}
        self.handles = {}
        self.extra_types = []
        self.cpp_types = []
        self.prototypes = {}
        self.cpp = []
        self.enums = []
        self.coverage = []
        self.gaps = []
        self.available = True

    def resolve(self, type_, scope):
        type_ = type_.strip()
        if type_.endswith(' const'):
            type_ = 'const ' + type_[:-6]
        constant = type_.startswith('const ')
        if constant:
            type_ = type_[6:]
        type_ = re.sub(r'^(?:enum|struct|class) ', '', type_)
        indirect = re.search(r'\s*(&&|&|\*)$', type_)
        indirection = ''
        if indirect:
            indirection = indirect[1]
            type_ = type_[:indirect.start()]
        if type_ in SCALARS:
            return Type(type_, SCALARS[type_], 'scalar', constant, indirection)
        if type_ == 'T' and scope.startswith('MNN::Express::Scope'):
            # The public Scope template only requires pointer-like content.
            return Type('void', 'void', 'scalar', indirect='*')
        if type_ in {'VkInstance', 'VkPhysicalDevice', 'VkDevice', 'VkQueue', 'VkBuffer'} and not indirection:
            native = Type(type_ + '_T', cname(type_), 'opaque', indirect='*')
            self.handles[native.abi] = native.cpp
            return native
        if type_ == 'std::string':
            native = Type(type_, 'ailo_mnn_string', 'opaque', constant, indirection)
            self.handles[native.abi] = native.cpp
            return native
        callback = re.fullmatch(r'std::function<bool\s*\((.*)\)>', type_)
        if callback:
            args = tuple(self.resolve(a, scope) for a in split_types(callback[1]))
            names = {'std::string': 'op_name', 'MNN::OperatorInfo': 'op_info'}
            if len(args) == 2 and args[1].cpp in names:
                stem = 'tensor_callback_' + names[args[1].cpp]
            else:
                stem = 'expr_callback' + ('_index' if len(args) == 2 else '')
            abi = 'ailo_mnn_' + stem
            cpp = 'std::function<bool(' + ', '.join(
                a.qualified + (' ' + a.indirect if a.indirect else '') for a in args) + ')>'
            self.callbacks[abi] = Type(cpp, abi, 'opaque', arguments=args)
            self.handles[abi] = cpp
            return Type(cpp, abi, 'opaque', constant, indirection, args)
        template = re.fullmatch(r'std::(vector|map|pair|set|shared_ptr|weak_ptr)<(.*)>', type_)
        if template:
            args = tuple(self.resolve(a, scope) for a in split_types(template[2]))
            def token(arg):
                return words(arg.abi.removeprefix('ailo_mnn_') +
                             (' const_ptr' if arg.constant else ' ptr') if arg.indirect else
                             arg.abi.removeprefix('ailo_mnn_'))
            abi = 'ailo_mnn_' + template[1] + '_' + '_'.join(map(token, args))
            native = 'std::' + template[1] + '<' + ', '.join(
                a.qualified + (' ' + a.indirect if a.indirect else '') for a in args) + '>'
            self.containers[abi] = Type(native, abi, 'opaque', arguments=args)
            self.handles[abi] = native
            return Type(native, abi, 'opaque', constant, indirection, args)
        context = scope.split('::') if scope else []
        for level in range(len(context), -1, -1):
            native = '::'.join(context[:level] + [type_])
            if native in self.aliases:
                resolved = self.resolve(self.aliases[native], '::'.join(context[:level]))
                return Type(resolved.cpp, resolved.abi, resolved.kind, constant,
                            indirection, resolved.arguments)
            declaration = self.types.get(native)
            if declaration:
                abi = cname(native)
                if declaration['kind'] == 'EnumDecl':
                    return Type(native, abi, 'enum', constant, indirection)
                if native == 'MNN::Express::Scope' or native.startswith('MNN::Express::Scope::'):
                    cpp = native.replace('MNN::Express::Scope', 'MNN::Express::Scope<void *>')
                    self.handles[abi] = cpp
                    return Type(cpp, abi, 'opaque', constant, indirection)
                if declaration.get('template'):
                    raise ValueError('requires an explicit template instantiation')
                self.handles[abi] = native
                return Type(native, abi, 'opaque', constant, indirection)
        raise ValueError('unmapped type: ' + type_)

    def emit(self, name, params, result, body):
        args = [f'{type_} {parameter}' for type_, parameter in params]
        if result:
            args.append(result + ' *out')
        args.append('ailo_error *error')
        proto = f'ailo_status {name}(' + ', '.join(args) + ')'
        if name in self.prototypes:
            raise ValueError('duplicate public name: ' + name)
        self.prototypes[name] = proto + ';'
        pre = 'if (out) *out = {};\n' if result else ''
        check = 'require(out, "An output is required");\n' if result else ''
        if not self.available:
            ignore = ''.join(f'(void){parameter};\n' for _, parameter in params)
            body = ('#ifdef AILO_NATIVE_VULKAN\n' + body + '\n#else\n' + ignore +
                    'require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);\n#endif')
        self.cpp.append('AILO_MNN_PUBLIC ' + proto + ' {\n' + pre +
                        'return ailo::client::boundary(error, [&] {\n' +
                        check + body + '\n});\n}\n')

    def input(self, type_, name):
        required = type_.indirect in {'&', '&&'} or type_.kind == 'opaque' and type_.value
        check = f'require({name}, "{name} is required");\n' if required else ''
        return (type_.ctype(True), name), check, type_.prepare(name)

    def build(self, entry, name):
        native = entry['name']
        scope, _, member = native.rpartition('::')
        kind = entry['kind']
        params, checks, converted = [], [], []
        returns = None
        if entry.get('access'):
            raise ValueError('requires a dedicated adapter')
        template_views = {
            'MNN::Tensor::host': 'void *',
            'MNN::Express::Variable::readMap': 'const void *',
            'MNN::Express::Variable::writeMap': 'void *',
            'halide_type_of': 'halide_type_t',
        }
        if entry.get('template') and native not in template_views:
            raise ValueError('requires a dedicated adapter')
        if kind == 'CXXConstructorDecl':
            owner = self.types[scope]
            if owner.get('abstract'):
                raise ValueError('abstract constructors need a callback implementation')
            returns = self.resolve(scope, '')
        elif kind in {'CXXDestructorDecl', 'CXXMethodDecl'} and not entry.get('static'):
            const = entry['type'].endswith(' const')
            receiver = self.resolve(('const ' if const else '') + scope + ' &', '')
            spec, check, _ = self.input(receiver, 'self')
            params.append(spec)
            checks.append(check)
            if native in {'MNN::Express::Scope::Current', 'MNN::Express::Scope::ExitScope'}:
                checks.append('require(reinterpret_cast<const MNN::Express::Scope<void *> *>(self)->ScopedLevel() > 0, "Scope stack is empty", AILO_OUT_OF_RANGE);\n')
        for index, param in enumerate(entry.get('parameters', [])):
            local = words(param['name']) or f'arg{index + 1}'
            if local in C_RESERVED or local in {'self', 'out', 'error'}:
                local += '_arg'
            while any(n == local for _, n in params):
                local += '_arg'
            spec, check, arg = self.input(self.resolve(param['type'], scope), local)
            params.append(spec)
            checks.append(check)
            converted.append(arg)
        args = ', '.join(converted)
        if kind == 'CXXConstructorDecl':
            value = f'reinterpret_cast<{returns.abi} *>(new {returns.cpp}({args}))'
        elif kind == 'CXXDestructorDecl':
            value = f'delete reinterpret_cast<{receiver.cpp} *>(self)'
            checks.clear()
        else:
            returns = self.resolve(template_views[native] if entry.get('template')
                                   else result_type(entry['type']), scope)
            if kind == 'CXXMethodDecl' and not entry.get('static'):
                const = 'const ' if entry['type'].endswith(' const') else ''
                target = f'reinterpret_cast<{const}{receiver.cpp} *>(self)->{member}'
            elif entry.get('friend'):
                target = member
            else:
                target = '::' + native
            if entry.get('template_arguments'):
                arguments = entry['template_arguments']
                if native == 'halide_type_of':
                    # The LP64 Halide specializations use fixed-width types.
                    # Darwin's int64_t is long long, unlike Linux's long.
                    fixed_width = {'long': 'int64_t', 'unsigned long': 'uint64_t'}
                    arguments = [fixed_width.get(arg, arg) for arg in arguments]
                target += '<' + ', '.join(arguments) + '>'
            elif entry.get('template'):
                target += '<void *>' if native == 'halide_type_of' else '<void>'
            value = f'{target}({args})'
            if returns.cpp == 'void' and not returns.indirect:
                returns = None
            if returns:
                value = returns.publish(value)
        result = returns.ctype(False) if returns else None
        statement = ('*out = ' if returns else '') + value + ';'
        self.emit(name, params, result, ''.join(checks) + statement)

    def public_name(self, entry):
        native = entry['name']
        owner, _, member = native.rpartition('::')
        if entry['kind'] == 'CXXConstructorDecl':
            return cname(owner) + '_new'
        if entry['kind'] == 'CXXDestructorDecl':
            return cname(owner) + '_free'
        if member.startswith('operator'):
            operation = OPERATOR.get(member.removeprefix('operator').strip())
            if operation:
                return cname(owner) + '_' + operation
        return cname(native)

    def functions(self):
        callables = {'FunctionDecl', 'CXXMethodDecl', 'CXXConstructorDecl', 'CXXDestructorDecl'}
        entries = [e for e in self.entries if e['kind'] in callables and
                   not e.get('explicitlyDeleted') and
                   (not e.get('access') or e.get('virtual'))]
        unimplemented = UNIMPLEMENTED.get(self.version, set())
        missing = unimplemented - {e['name'] for e in entries}
        if missing:
            raise ValueError('Unimplemented MNN declarations missing from inventory: ' +
                             ', '.join(sorted(missing)))
        entries = [e for e in entries if e['name'] not in unimplemented]
        names = Counter(self.public_name(e) for e in entries)
        equivalent = []
        extensions = {
            'MNN::Express::Module::Module': 'ailo_mnn_express_module_new',
            'MNN::Express::Module::onClearCache': 'ailo_mnn_express_module_new',
            'MNN::Express::Module::onOptimize': 'ailo_mnn_express_module_new',
            'MNN::Express::Optimizer::Optimizer': 'ailo_mnn_express_optimizer_new',
        }
        for entry in entries:
            if entry['name'] in extensions:
                self.coverage.append({'native': entry['name'], 'type': entry['type'],
                                      'c': extensions[entry['name']], 'extension': True})
                continue
            # These inline overloads immediately delegate to the same explicit
            # type or borrowed-Op API. Use that operation from C89.
            aliases = {
                'MNN::CV::ImageProcess::createImageTensor': 'halide_type_t',
                'MNN::Express::_Cast': 'halide_type_t',
                'MNN::Express::_Scalar': 'halide_type_t',
                'MNN::Tensor::create': 'halide_type_t',
                'MNN::Tensor::createDevice': 'halide_type_t',
            }
            selector = aliases.get(entry['name']) if entry.get('template') else None
            if entry['name'] == 'MNN::Express::Expr::create' and 'std::unique_ptr' in entry['type']:
                selector = 'const OpT *'
            if selector:
                equivalent.append((entry, selector))
                continue
            name = self.public_name(entry)
            if name in {cname(n) for n in self.types}:
                name += '_view'
            if names[name] > 1:
                signature = '_'.join(words(p['type']) for p in entry['parameters'])
                if entry['type'].endswith(' const'):
                    signature += '_const'
                if entry.get('template_arguments'):
                    signature += '_' + '_'.join(map(words, entry['template_arguments']))
                name += '_' + signature.strip('_') if signature.strip('_') else '_default'
            if entry.get('template') and entry['name'] == 'halide_type_of':
                name = 'ailo_mnn_halide_type_of_pointer'
            try:
                self.build(entry, name)
            except ValueError as failure:
                self.gaps.append({'native': entry['name'], 'type': entry['type'],
                                  'reason': str(failure)})
            else:
                self.coverage.append({'native': entry['name'], 'type': entry['type'], 'c': name})
        for entry, selector in equivalent:
            candidates = [row for row in self.coverage if row['native'] == entry['name']
                          and selector in row['type']]
            if len(candidates) != 1:
                raise ValueError('cannot resolve inline delegation: ' + entry['name'])
            self.coverage.append({'native': entry['name'], 'type': entry['type'],
                                  'c': candidates[0]['c'], 'inline_alias': True})

    def field(self, entry):
        native = entry['name']
        scope, _, member = native.rpartition('::')
        if entry.get('access'):
            raise ValueError('requires an extension hook')
        field = entry['type']
        procedure = re.fullmatch(r'(\w+)\s*\(\*\)\((.*)\)', field)
        if procedure and scope == 'halide_device_interface_t':
            return self.halide_procedure(member, procedure[1],
                                         split_types(procedure[2]))
        array = re.fullmatch(r'(.*)\[(\d+)\]', field)
        extent = int(array[2]) if array else None
        type_ = self.resolve(array[1] if array else field, scope)
        receiver = self.resolve(scope, '')
        base = cname(native)
        static = entry['kind'] == 'VarDecl'
        params = [] if static else [('const ' + receiver.abi + ' *', 'self')]
        body = '' if static else 'require(self, "A record is required");\n'
        if array:
            params.append(('size_t', 'index'))
            body += f'require(index < {extent}, "Array index is out of range", AILO_OUT_OF_RANGE);\n'
        obj = '::' + scope + '::' if static else f'reinterpret_cast<const {receiver.cpp} *>(self)->'
        suffix = member + ('[index]' if array else '')
        result = replace(type_, constant=True, indirect='&') if (
            type_.kind == 'opaque' and type_.value) else type_
        owner_available = self.available
        self.available = not native.startswith('MNNVulkan')
        self.emit(base + '_get', params, result.ctype(False),
                  body + f'*out = {result.publish(obj + suffix)};')
        api = [base + '_get']
        if not static and (not type_.constant or type_.indirect):
            spec, check, value = self.input(type_, 'value')
            body += check
            obj = f'reinterpret_cast<{receiver.cpp} *>(self)->'
            self.emit(base + '_set', [(receiver.abi + ' *', 'self')] +
                      params[1:] + [spec], None, body + f'{obj}{suffix} = {value};')
            api.append(base + '_set')
        self.available = owner_available
        return api

    def halide_procedure(self, member, returns, parameters):
        owner = self.resolve('halide_device_interface_t', '')
        result = self.resolve(returns, '')
        args = [self.resolve(arg, '') for arg in parameters]
        base = owner.abi + '_' + member
        handle = base + '_callback'
        signature = base + '_fn'
        self.handles[handle] = handle + '_bridge'
        abi = [a.ctype(False) + f' arg{i + 1}' for i, a in enumerate(args)]
        self.extra_types.append(f'typedef {result.abi} (*{signature})(void *user, ' + ', '.join(abi) + ');')
        holder = handle + '_bridge'
        self.cpp_types.append(
            f'using {holder} = halide_callback<decltype(halide_device_interface_t::{member}), {signature}>;')
        holder_ptr = f'reinterpret_cast<{holder} *>(self)'
        self.emit(handle + '_new', [(signature, 'function'), ('void *', 'user')],
                  handle + ' *', 'require(function, "A callback procedure is required");\n' +
                  f'*out = reinterpret_cast<{handle} *>(new {holder}(function, user));')
        self.release(Type(holder, handle, 'opaque'))
        self.emit(handle + '_error', [('const ' + handle + ' *', 'self')], 'ailo_status',
                  'require(self, "A callback is required");\n' +
                  f'*out = reinterpret_cast<const {holder} *>(self)->core.error.load();')
        check = 'require(self, "A device interface is required");\n'
        self.emit(base + '_get', [('const ' + owner.abi + ' *', 'self')], handle + ' *',
                  check + f'auto function = reinterpret_cast<const {owner.cpp} *>(self)->{member};\n'
                  f'if (function) *out = reinterpret_cast<{handle} *>(new {holder}(function));')
        self.emit(base + '_set', [(owner.abi + ' *', 'self'), (handle + ' *', 'value')], None,
                  check + f'reinterpret_cast<{owner.cpp} *>(self)->{member} = value ? '
                  f'reinterpret_cast<{holder} *>(value)->procedure : nullptr;')
        checks = ['require(self, "A callback is required");\n']
        call_params = [(handle + ' *', 'self')]
        converted = []
        for i, argument in enumerate(args):
            param, validity, expression = self.input(argument, f'arg{i + 1}')
            call_params.append(param)
            checks.append(validity)
            converted.append(expression)
        call = f'{holder_ptr}->procedure(' + ', '.join(converted) + ')'
        result_type = None if returns == 'void' else result.abi
        self.emit(handle + '_call', call_params, result_type, ''.join(checks) +
                  (f'*out = {result.publish(call)};' if result_type else call + ';'))
        return [base + '_get', base + '_set', handle + '_call']

    def fields(self):
        for entry in self.entries:
            if entry['kind'] not in {'VarDecl', 'FieldDecl'} or entry.get('access'):
                continue
            try:
                names = self.field(entry)
            except ValueError as failure:
                self.gaps.append({'native': entry['name'], 'type': entry['type'],
                                  'reason': str(failure)})
            else:
                self.coverage.append({'native': entry['name'], 'type': entry['type'], 'c': names})

    def allocate(self, type_):
        self.emit(type_.abi + '_new', [], type_.abi + ' *',
                  f'*out = reinterpret_cast<{type_.abi} *>(new {type_.cpp}{{}});')

    def release(self, type_):
        self.emit(type_.abi + '_free', [(type_.abi + ' *', 'self')], None,
                  f'delete reinterpret_cast<{type_.cpp} *>(self);')

    def record_lifetimes(self):
        for name, entry in self.types.items():
            if entry['kind'] != 'CXXRecordDecl' or entry.get('abstract') or entry.get('template'):
                continue
            prefix = cname(name)
            if prefix not in self.handles:
                continue
            type_ = self.resolve(name, '')
            self.available = not name.startswith('MNNVulkan')
            if entry.get('implicit_default') and prefix + '_new' not in self.prototypes:
                self.allocate(type_)
            if entry.get('implicit_destructor') and prefix + '_free' not in self.prototypes:
                self.release(type_)
        self.available = True

    def record_arrays(self):
        # Matrix operations take contiguous Point records. Halide buffer
        # shapes are likewise native contiguous dimension arrays.
        for name in ['MNN::CV::Point', 'halide_dimension_t']:
            value = self.resolve(name, '')
            base = value.abi + '_array'
            abi = value.abi + ' *'
            self.emit(base + '_new', [('size_t', 'length')], abi,
                      f'if (length) *out = reinterpret_cast<{abi}>(new {value.cpp}[length]{{}});')
            self.emit(base + '_free', [(abi, 'self')], None,
                      f'delete[] reinterpret_cast<{value.cpp} *>(self);')
            for constant in ['', 'const ']:
                c_type = constant + abi
                native = constant + value.cpp + ' *'
                suffix = '_const_at' if constant else '_at'
                self.emit(base + suffix, [(c_type, 'self'), ('size_t', 'length'),
                                          ('size_t', 'index')], c_type,
                          'require(self, "An array is required");\n'
                          'require(index < length, "Array index is out of range", AILO_OUT_OF_RANGE);\n' +
                          f'*out = reinterpret_cast<{c_type}>(reinterpret_cast<{native}>(self) + index);')

    def container_lifetimes(self):
        for type_ in tuple(self.containers.values()):
            if type_.cpp.startswith('std::weak_ptr<'):
                pointee, = type_.arguments
                self.resolve('std::shared_ptr<' + pointee.cpp + '>', '')
        for type_ in self.containers.values():
            self.allocate(type_)
            self.release(type_)
            kind = type_.cpp.split('<', 1)[0]
            mutable = [(type_.abi + ' *', 'self')]
            const = [('const ' + type_.abi + ' *', 'self')]
            value = f'reinterpret_cast<{type_.cpp} *>(self)'
            view = f'reinterpret_cast<const {type_.cpp} *>(self)'
            required = 'require(self, "A container is required");\n'
            if kind in {'std::vector', 'std::map', 'std::set'}:
                self.emit(type_.abi + '_size', const, 'size_t', required + f'*out = {view}->size();')
                self.emit(type_.abi + '_clear', mutable, None, required + f'{value}->clear();')
            if kind == 'std::vector':
                element, = type_.arguments
                spec, check, argument = self.input(element, 'element')
                self.emit(type_.abi + '_push', mutable + [spec], None,
                          required + check + f'{value}->push_back({argument});')
                self.emit(type_.abi + '_get', const + [('size_t', 'index')], element.ctype(False),
                          required + f'require(index < {view}->size(), "Vector index is out of range", AILO_OUT_OF_RANGE);\n' +
                          f'*out = {element.publish(f"(*{view})[index]")};')
                self.emit(type_.abi + '_set', mutable + [('size_t', 'index'), spec], None,
                          required + check +
                          f'require(index < {view}->size(), "Vector index is out of range", AILO_OUT_OF_RANGE);\n' +
                          f'(*{value})[index] = {argument};')
                if element.kind == 'scalar' and element.abi not in {
                    'ailo_bool', 'ailo_i64', 'ailo_u64',
                } and not element.indirect:
                    self.emit(type_.abi + '_data', const, 'const ' + element.abi + ' *',
                              required + f'*out = {view}->data();')
            elif kind == 'std::map':
                key, element = type_.arguments
                key_spec, key_check, native_key = self.input(key, 'key')
                value_spec, value_check, argument = self.input(element, 'element')
                self.emit(type_.abi + '_put', mutable + [key_spec, value_spec], None,
                          required + key_check + value_check +
                          f'{value}->insert_or_assign({native_key}, {argument});')
                self.emit(type_.abi + '_get', const + [key_spec], element.ctype(False),
                          required + key_check + f'auto match = {view}->find({native_key});\n' +
                          f'require(match != {view}->end(), "Map key is absent", AILO_NOT_FOUND);\n' +
                          f'*out = {element.publish("match->second")};')
                self.emit(type_.abi + '_key', const + [('size_t', 'index')], key.ctype(False),
                          required + f'require(index < {view}->size(), "Map index is out of range", AILO_OUT_OF_RANGE);\n' +
                          f'auto match = std::next({view}->begin(), index);\n*out = {key.publish("match->first")};')
            elif kind == 'std::set':
                element, = type_.arguments
                spec, check, argument = self.input(element, 'element')
                self.emit(type_.abi + '_insert', mutable + [spec], 'ailo_bool',
                          required + check + f'*out = {value}->insert({argument}).second;')
                self.emit(type_.abi + '_contains', const + [spec], 'ailo_bool',
                          required + check + f'*out = {view}->count({argument}) != 0;')
            elif kind in {'std::shared_ptr', 'std::weak_ptr'}:
                self.emit(type_.abi + '_copy', const, type_.abi + ' *', required +
                          f'*out = reinterpret_cast<{type_.abi} *>(new {type_.cpp}(*{view}));')
                if kind == 'std::shared_ptr':
                    pointee = replace(type_.arguments[0], indirect='*')
                    self.emit(type_.abi + '_get', const, pointee.ctype(False),
                              required + f'*out = {pointee.publish(f"{view}->get()")};')
                    adopters = {
                        'MNN::Express::Module': 'destroy',
                        'MNN::Express::Executor::RuntimeManager': 'destroy',
                        'MNN::Express::Optimizer::Parameters': None,
                    }
                    if pointee.cpp in adopters:
                        native = pointee.cpp
                        release = adopters[native]
                        destructor = f', decltype(&{native}::{release})' if release else ''
                        initialize = f'nullptr, &{native}::{release}' if release else ''
                        # Allocate both owners before consuming the raw handle.
                        body = ('require(source && *source, "An owned handle is required");\n'
                                f'auto owner = std::make_shared<std::unique_ptr<{native}{destructor}>>({initialize});\n'
                                f'auto native = reinterpret_cast<{native} *>(*source);\n'
                                f'auto shared = std::make_unique<{type_.cpp}>(owner, native);\n'
                                'owner->reset(native);\n*source = nullptr;\n'
                                f'*out = reinterpret_cast<{type_.abi} *>(shared.release());')
                        self.emit(type_.abi + '_adopt', [(pointee.abi + ' **', 'source')],
                                  type_.abi + ' *', body)
                else:
                    pointee, = type_.arguments
                    shared = self.resolve('std::shared_ptr<' + pointee.cpp + '>', '')
                    self.emit(type_.abi + '_lock', const, shared.ctype(False),
                              required + f'*out = {shared.publish(f"{view}->lock()")};')
                    self.emit(type_.abi + '_from_shared',
                              [('const ' + shared.abi + ' *', 'source')],
                              type_.abi + ' *', 'require(source, "A shared handle is required");\n' +
                              f'*out = reinterpret_cast<{type_.abi} *>(new {type_.cpp}(*reinterpret_cast<const {shared.cpp} *>(source)));')
            elif kind == 'std::pair':
                for member, element in zip(('first', 'second'), type_.arguments):
                    self.emit(type_.abi + '_' + member, const, element.ctype(False),
                              required + f'*out = {element.publish(f"{view}->{member}")};')
        string = Type('std::string', 'ailo_mnn_string', 'opaque')
        self.emit('ailo_mnn_string_new', [('const char *', 'bytes'), ('size_t', 'length')],
                  'ailo_mnn_string *', 'require(bytes || !length, "String bytes are required");\n' +
                  '*out = reinterpret_cast<ailo_mnn_string *>(new std::string(bytes ? bytes : "", length));')
        self.emit('ailo_mnn_string_data', [('const ailo_mnn_string *', 'self')], 'const char *',
                  'require(self, "A string is required");\n*out = reinterpret_cast<const std::string *>(self)->data();')
        self.emit('ailo_mnn_string_size', [('const ailo_mnn_string *', 'self')], 'size_t',
                  'require(self, "A string is required");\n*out = reinterpret_cast<const std::string *>(self)->size();')
        self.release(string)

    def callback_lifetimes(self):
        for type_ in self.callbacks.values():
            callback = type_.abi + '_fn'
            params = []
            c_args = []
            expressions = []
            for index, arg in enumerate(type_.arguments):
                name = f'arg{index + 1}'
                params.append(arg.qualified + (' ' + arg.indirect if arg.indirect else '') + ' ' + name)
                if arg.kind == 'opaque' and arg.indirect != '*':
                    c_type = 'const ' + arg.abi + ' *'
                    expression = f'reinterpret_cast<{c_type}>(&{name})'
                else:
                    c_type = arg.ctype(False)
                    expression = arg.publish(name)
                c_args.append(f'{c_type} {name}')
                expressions.append(expression)
            self.extra_types.append(f'typedef ailo_bool (*{callback})(void *user, ' + ', '.join(c_args) + ');')
            signature = ', '.join(params)
            args = ', '.join(['user'] + expressions)
            # Stored callbacks copy C procedure/state identities. C89 callers
            # keep the referenced user state alive while native copies exist.
            body = (f'auto value = std::make_unique<{type_.cpp}>();\n'
                    f'if (function) *value = [function, user]({signature}) noexcept {{\n'
                    f'try {{ return function({args}) != 0; }} catch (...) {{ return false; }}\n'
                    f'}};\n*out = reinterpret_cast<{type_.abi} *>(value.release());')
            self.emit(type_.abi + '_new', [(callback, 'function'), ('void *', 'user')],
                      type_.abi + ' *', body)
            self.release(type_)

    def enum_definitions(self):
        for name, entry in self.types.items():
            if entry['kind'] != 'EnumDecl':
                continue
            abi = cname(name)
            values = ',\n'.join(f'{abi.upper()}_{v["name"].upper()} = {v["value"]}'
                                 for v in entry['values'])
            self.enums.append(f'typedef enum {abi} {{\n{values}\n}} {abi};\n')

    def public_aliases(self):
        for name, spelling in self.aliases.items():
            scope, _, _ = name.rpartition('::')
            native = self.resolve(spelling, scope)
            alias = cname(name)
            if native.abi != alias:
                self.extra_types.append(f'typedef {native.abi} {alias};')


def generate_files(generator, inventory, check):
    sdk = ROOT / 'include/ailo/mnn.h'
    source = ROOT / 'src/ailo_mnn.cpp'
    notice = ('/* Generated from the MNN public declarations. Upstream copyright (c)\n'
              ' * 2018 Alibaba Group Holding Limited. See vendor/licenses/mnn.txt. */\n')
    header = PREAMBLE + notice + '''#ifndef AILO_MNN_H
#define AILO_MNN_H
#include "ailo/base.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Native status results are separate from bridge failures. Outputs supplied
 * by value are owned. Outputs from native references and session/tensor views
 * are borrowed from their original owner. Match constructors and factories
 * with the corresponding release operation. See the upstream native contract
 * for model trust, callback timing, and operation-specific preconditions. */
'''
    header += '\n'.join(f'typedef struct {tag} {tag};' for tag in sorted(generator.handles))
    version = inventory['dependency']['version']
    for label, number in zip(('MAJOR', 'MINOR', 'PATCH'), version.split('.')):
        header += f'\n#define AILO_MNN_VERSION_{label} {number}'
    header += f'\n#define AILO_MNN_VERSION "{version}"'
    header += '\n\n' + '\n'.join(generator.enums)
    header += '\n' + '\n'.join(generator.extra_types) + '\n'
    header += '\n' + '\n'.join(generator.prototypes.values()) + '''
#ifdef __cplusplus
}
#endif
#endif
'''
    implementation = PREAMBLE + notice + '''#include "ailo/mnn.h"
#include "ailo_callback_internal.hpp"
#include "ailo_client_internal.hpp"
#include "ailo_integer_bridge.hpp"
#include <MNN/HalideRuntime.h>
#ifdef AILO_NATIVE_VULKAN
#include <vulkan/vulkan_core.h>
#define MNN_VULKAN
#endif
'''
    implementation += ''.join(f'#include <{h.removeprefix("include/")}>\n'
                              for h in inventory['headers']
                              if not h.endswith(('HalideRuntime.h', 'MathOp.hpp', 'NeuralNetWorkOp.hpp')))
    implementation += '''
#include <iterator>
#include <set>
#include <type_traits>
#include <utility>
#define AILO_MNN_PUBLIC extern "C" __attribute__((visibility("default")))

namespace {
void require(bool condition, const char *message,
             ailo_status status = AILO_INVALID_ARGUMENT) {
  if (!condition)
    throw ailo::client::failure(status, message);
}
using ailo::detail::to_native;
using ailo::detail::from_signed;
using ailo::detail::from_unsigned;

/* Halide stores native procedures in public records. Build a typed closure
 * for every C registration instead of casting incompatible C89 arguments. */
template <typename C, typename Native> C callback_argument(Native value) {
  if constexpr (std::is_pointer_v<C>)
    return reinterpret_cast<C>(value);
  else if constexpr (std::is_same_v<C, ailo_u64>)
    return from_unsigned(value);
  else if constexpr (std::is_same_v<C, ailo_i64>)
    return from_signed(value);
  else
    return static_cast<C>(value);
}

template <typename Native, typename Facade> struct halide_callback;
template <typename R, typename... A, typename C, typename... B>
struct halide_callback<R (*)(A...), C (*)(void *, B...)> {
  using Native = R (*)(A...);
  using Facade = C (*)(void *, B...);
  ailo::detail::callback_core core;
  Native procedure;
  Facade function{};
  void *user{};
  explicit halide_callback(Native existing) : procedure(existing) {}
  halide_callback(Facade callback, void *data) : function(callback), user(data) {
    core.prepare(ailo::detail::ffi_scalar<R>(),
                 {ailo::detail::ffi_scalar<A>()...}, dispatch, this);
    procedure = reinterpret_cast<Native>(core.entry);
  }
  template <size_t... I> R invoke(void **args, std::index_sequence<I...>) {
    return function(user, callback_argument<B>(*static_cast<A *>(args[I]))...);
  }
  static void dispatch(ffi_cif *, void *result, void **args, void *data) noexcept {
    auto &self = *static_cast<halide_callback *>(data);
    try {
      if constexpr (std::is_void_v<R>)
        self.invoke(args, std::index_sequence_for<A...>{});
      else
        ailo::detail::ffi_store(result, self.invoke(args, std::index_sequence_for<A...>{}));
    } catch (...) {
      self.core.failed();
      if constexpr (!std::is_void_v<R>)
        ailo::detail::ffi_store(result, R{-1});
    }
  }
};
'''
    implementation += '\n'.join(generator.cpp_types) + '\n} // namespace\n\n'
    implementation += '\n'.join(generator.cpp)
    outputs = {}
    for path, content in [(sdk, header), (source, implementation)]:
        formatted = subprocess.check_output(['clang-format', '--assume-filename=' + str(path)],
                                            text=True, input=content)
        outputs[path] = formatted
    exports = set(generator.prototypes) | {entry['c'] for entry in generator.coverage
                                         if entry.get('extension')}
    outputs[ROOT / 'cmake/ailo-mnn.exports'] = '\n'.join(sorted(exports)) + '\n'
    for path, content in outputs.items():
        if not check:
            path.write_text(content)
        elif path.read_text() != content:
            raise SystemExit('Generated MNN bindings differ: ' + str(path.relative_to(ROOT)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--report', action='store_true')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--write', action='store_true')
    mode.add_argument('--check', action='store_true')
    options = parser.parse_args()
    inventory = json.loads((ROOT / 'docs/mnn-upstream-api.json').read_text())
    generator = Generator(inventory)
    generator.functions()
    generator.fields()
    generator.enum_definitions()
    generator.public_aliases()
    generator.record_lifetimes()
    generator.record_arrays()
    generator.container_lifetimes()
    generator.callback_lifetimes()
    if options.report or generator.gaps:
        for gap in generator.gaps:
            print(f'{gap["native"]} {gap["type"]}: {gap["reason"]}')
    if options.report:
        for native in sorted(UNIMPLEMENTED.get(generator.version, ())):
            print(f'{native}: upstream declaration without an implementation')
    print(f'{len(generator.coverage)} bindings, {len(generator.gaps)} callable gaps')
    if generator.gaps and (options.write or options.check):
        raise SystemExit('MNN callable coverage is incomplete')
    if options.write or options.check:
        generate_files(generator, inventory, options.check)


if __name__ == '__main__':
    main()
