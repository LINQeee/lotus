import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {test, after} from 'node:test'
import {fileURLToPath} from 'node:url'

const root = fileURLToPath(new URL('../', import.meta.url))
const compiler = path.resolve(process.env.LOTUS_COMPILER ?? path.join(root, 'cmake-build-debug/lotus'))
const temp = fs.realpathSync(fs.mkdtempSync(path.join(os.tmpdir(), 'lotus-cli-')))
const suffix = process.platform === 'win32' ? '.exe' : '.out'
const source = path.join(temp, 'hello world.lt')
fs.writeFileSync(source, 'fn twice(n: int): int { return n * 2 }\nprint(twice(21))\n')
after(() => fs.rmSync(temp, {recursive: true, force: true}))
const run = (args, env = {}) => spawnSync(compiler, args, {
    cwd: temp, encoding: 'utf8', env: {...process.env, LOTUS_LIBS: path.join(root, 'libs'), ...env}
})

const expectOutput = result => {
    assert.equal(result.status, 0, result.stderr)
    assert.equal(result.stdout.replaceAll('\r\n', '\n'), '42\n')
    assert.equal(result.stderr, '')
}

for (const args of [[source], ['run', source]])
    test(`execute ${args[0] === 'run' ? 'explicit' : 'implicit'} run`, () => {
        const result = run(args)
        expectOutput(result)
        assert.equal(fs.existsSync(path.join(temp, 'output.ll')), false)
    })

test('check does not execute the source', () => {
    const result = run(['check', source])
    assert.equal(result.status, 0, result.stderr)
    assert.equal(result.stdout, '')
})

test('help needs no source or runtime', () => {
    const result = run(['--help'], {LOTUS_LIBS: '/missing-runtime'})
    assert.equal(result.status, 0)
    assert.match(result.stdout, /Usage: lotus/)
})

test('new creates a runnable project from the bundled template without loading runtime', () => {
    const name = 'привет world'
    const result = run(['new', name, temp], {LOTUS_LIBS: '/missing-runtime'})
    assert.equal(result.status, 0, result.stderr)
    const file = path.join(temp, name, 'main.lt')
    assert.equal(fs.readFileSync(file, 'utf8'), fs.readFileSync(path.join(root, 'templates/main.lt'), 'utf8'))
    const execution = run(['run', file])
    assert.equal(execution.status, 0, execution.stderr)
    assert.equal(execution.stdout.replaceAll('\r\n', '\n'), 'Hello, World!\n')
})

test('new preserves an existing directory and its files', () => {
    const directory = path.join(temp, 'existing')
    fs.mkdirSync(directory)
    fs.writeFileSync(path.join(directory, 'main.lt'), 'keep me')
    const result = run(['new', 'existing', '.'])
    assert.equal(result.status, 1)
    assert.match(result.stderr, /Cannot create project/)
    assert.equal(fs.readFileSync(path.join(directory, 'main.lt'), 'utf8'), 'keep me')
})

test('new reports invalid arguments and missing parent directories', () => {
    for (const args of [[], ['name'], ['name', '.', 'extra']]) {
        const result = run(['new', ...args])
        assert.equal(result.status, 1)
        assert.match(result.stderr, /Usage: lotus new NAME PATH/)
    }
    for (const name of ['', '.', '..', '../escape', 'nested/name', 'nested\\name']) {
        const result = run(['new', name, '.'])
        assert.equal(result.status, 1)
        assert.match(result.stderr, /Expected a project name/)
    }
    assert.match(run(['new', 'name', 'missing-parent']).stderr, /Cannot create project/)
    assert.match(run(['new', 'name', '']).stderr, /Expected a parent directory/)
    assert.equal(run(['new', '--help']).status, 0)
})

for (const [args, message] of [
    [['--unknown'], 'Unknown option'],
    [['--libs'], 'Missing value'],
    [[source, source], 'Expected one source'],
    [['missing.lt'], 'Cannot read'],
    [['--libs', 'missing', source], 'Cannot open library directory'],
    [['check', '--emit-ir', 'out.ll', source], '--emit-ir requires run or build'],
    [['--emit-ir', 'missing/out.ll', source], 'Cannot write IR']
]) test(message, () => {
    const result = run(args)
    assert.equal(result.status, 1)
    assert.equal(result.stdout, '')
    assert.ok(result.stderr.includes(message), result.stderr)
})

test('debug and IR output are explicit', () => {
    const output = path.join(temp, 'saved.ll')
    const result = run(['run', '--debug', '--emit-ir', output, source])
    assert.equal(result.status, 0, result.stderr)
    assert.match(result.stdout, /###### RUNNING main\(\):\r?\n42\r?\n/)
    assert.match(fs.readFileSync(output, 'utf8'), /define[^\n]* i32 @main/)
})

test('explicit library directory overrides environment', () => {
    const result = run(['--libs', path.join(root, 'libs'), source], {LOTUS_LIBS: '/missing-runtime'})
    assert.equal(result.status, 0, result.stderr)
})

test('JIT does not create an executable', () => {
    const file = path.join(temp, 'jit.lt')
    fs.copyFileSync(source, file)
    const result = run(['run', file])
    expectOutput(result)
    assert.equal(fs.existsSync(`${file}${suffix}`), false)
})

test('build creates an executable without running it', () => {
    const result = run(['build', source])
    assert.equal(result.status, 0, result.stderr)
    assert.equal(result.stdout, '')
    const executable = spawnSync(`${source}${suffix}`, {cwd: os.tmpdir(), encoding: 'utf8'})
    expectOutput(executable)
})

test('linker failure does not execute an old binary', () => {
    const result = run(['build', source], {CC: '/missing-cc'})
    assert.equal(result.status, 1)
    assert.equal(result.stdout, '')
    assert.match(result.stderr, /Cannot execute/)
})

test('diagnostics include the input path', () => {
    const file = path.join(temp, 'invalid.lt')
    fs.writeFileSync(file, 'print(unknown)')
    const result = run(['check', file])
    assert.equal(result.status, 1)
    assert.ok(result.stderr.includes(`${file}:1:`), result.stderr)
})

test('reject embedded null bytes', () => {
    const file = path.join(temp, 'null.lt')
    fs.writeFileSync(file, 'print(1)\0print(2)')
    assert.match(run([file]).stderr, /contains a null byte/)
})

test('default runtime works outside the checkout', () => {
    const result = run([source], {LOTUS_LIBS: undefined})
    expectOutput(result)
})

test('missing source prints usage and fails', () => {
    const result = run([])
    assert.equal(result.status, 1)
    assert.match(result.stdout, /Usage: lotus/)
})

test('run does not need a linker', () => {
    expectOutput(run(['run', source], {CC: '/missing-cc'}))
})

test('build exports IR without executing', () => {
    const output = path.join(temp, 'build.ll')
    const result = run(['build', '--emit-ir', output, source])
    assert.equal(result.status, 0, result.stderr)
    assert.equal(result.stdout, '')
    assert.match(fs.readFileSync(output, 'utf8'), /define[^\n]* i32 @main/)
})

test('native arguments keep their values across the platform ABI', () => {
    const file = path.join(temp, 'native values.lt')
    fs.writeFileSync(file, `
print(1, "|", 2l, "|", 3.5f, "|", 4.5, "|", true, "|", "hello")
print(toBool(1), toBool(0), toBool("true"), toBool(1.5))
long big = 9223372036854775807l
print(big)
double exponent = (double)toInt("3")
print(2.0 ** exponent)
string value = "a"
for i in 1..100 value += "b"
print(value == "a" + value)
`)
    const expected = '1|2|3.500000|4.500000|true|hello\ntruefalsetruetrue\n9223372036854775807\n8.000000\nfalse\n'
    const jit = run(['run', file])
    assert.equal(jit.status, 0, jit.stderr)
    assert.equal(jit.stdout.replaceAll('\r\n', '\n'), expected)
    const build = run(['build', file])
    assert.equal(build.status, 0, build.stderr)
    const executable = spawnSync(`${file}${suffix}`, {cwd: os.tmpdir(), encoding: 'utf8'})
    assert.equal(executable.status, 0, executable.stderr)
    assert.equal(executable.stdout.replaceAll('\r\n', '\n'), expected)
})


test('UTF-8 paths and runtime strings work with redirected input', () => {
    const file = path.join(temp, 'пример.lt')
    fs.writeFileSync(file, 'print(input() + "世界")\n')
    const options = {cwd: temp, encoding: 'utf8', input: 'привет\n', env: {...process.env, LOTUS_LIBS: path.join(root, 'libs')}}
    const jit = spawnSync(compiler, ['run', file], options)
    assert.equal(jit.status, 0, jit.stderr)
    assert.equal(jit.stdout.replaceAll('\r\n', '\n'), 'привет世界\n')
    const build = run(['build', file])
    assert.equal(build.status, 0, build.stderr)
    const executable = spawnSync(`${file}${suffix}`, [], options)
    assert.equal(executable.status, 0, executable.stderr)
    assert.equal(executable.stdout.replaceAll('\r\n', '\n'), 'привет世界\n')
})

test('arrays work in JIT and executable builds', () => {
    const file = path.join(temp, 'arrays.lt')
    fs.writeFileSync(file, `
fn words(): string[] { return ["hel" + "lo", "world"] }
string[] items = words()
string[] alias = items
items = []
alias[1] = "Lotus"
for word in alias print(word)
int[] values = new int[2]
values[1] = 42
print(values[1])
print(items.length)
`)
    const expected = 'hello\nLotus\n42\n0\n'
    const jit = run(['run', file])
    assert.equal(jit.status, 0, jit.stderr)
    assert.equal(jit.stdout.replaceAll('\r\n', '\n'), expected)
    const build = run(['build', file])
    assert.equal(build.status, 0, build.stderr)
    const executable = spawnSync(`${file}${suffix}`, {cwd: temp, encoding: 'utf8'})
    assert.equal(executable.status, 0, executable.stderr)
    assert.equal(executable.stdout.replaceAll('\r\n', '\n'), expected)
})

test('array bounds fail at runtime in both execution modes', () => {
    const file = path.join(temp, 'bounds.lt')
    fs.writeFileSync(file, 'int[] values = [1]\nprint(values[values.length])\n')
    assert.equal(run(['check', file]).status, 0)
    const jit = run(['run', file])
    assert.equal(jit.status, 1)
    assert.match(jit.stderr, /Array index 1 out of bounds for length 1/)
    assert.equal(run(['build', file]).status, 0)
    const executable = spawnSync(`${file}${suffix}`, {cwd: temp, encoding: 'utf8'})
    assert.equal(executable.status, 1)
    assert.match(executable.stderr, /Array index 1 out of bounds for length 1/)
})

// Generate large inputs here to keep boundary tests readable and avoid giant fixtures
const checkDynamicProgram = (name, text, expected, libs = path.join(root, 'libs')) => {
    const file = path.join(temp, `${name}.lt`)
    fs.writeFileSync(file, text)
    const checked = run(['check', '--libs', libs, file])
    assert.equal(checked.status, 0, checked.stderr)
    const jit = run(['run', '--libs', libs, file])
    assert.equal(jit.status, 0, jit.stderr)
    assert.equal(jit.stdout.replaceAll('\r\n', '\n'), expected)
    const built = run(['build', '--libs', libs, file])
    assert.equal(built.status, 0, built.stderr)
    const aot = spawnSync(`${file}${suffix}`, {cwd: temp, encoding: 'utf8'})
    assert.equal(aot.status, 0, aot.stderr)
    assert.equal(aot.stdout.replaceAll('\r\n', '\n'), expected)
    return file
}

test('function tables and identifiers grow beyond former limits', () => {
    const name = `function_${'long_name_'.repeat(30)}`
    const functions = Array.from({length: 300}, (_, i) => `fn f${i}(): int {\n    return ${i}\n}\n`).join('\n')
    checkDynamicProgram('many-functions', `${functions}\nfn ${name}(): int {\n    return f299()\n}\nprint(${name}())\n`, '299\n')
})

test('variable tables grow and preserve shadowed bindings', () => {
    const declarations = Array.from({length: 4200}, (_, i) => `int v${i} = ${i}`).join('\n')
    checkDynamicProgram('many-variables', `${declarations}\nif true {\n    int v4199 = 42\n    print(v4199)\n}\nprint(v4199)\n`, '42\n4199\n')
})

test('user, method and variadic calls accept more than 256 arguments', () => {
    const params = Array.from({length: 300}, (_, i) => `    p${i}: int`).join(',\n')
    const args = Array.from({length: 300}, (_, i) => `    ${i}`).join(',\n')
    checkDynamicProgram('many-arguments', `fn last(\n${params}\n): int {\n    return p299\n}\nclass Box {\n    fn last(\n${params}\n): int {\n        return p299\n    }\n}\nBox box = {}\nprint(last(\n${args}\n))\nprint(box.last(\n${args}\n))\nprint(\n${Array(300).fill('    "x"').join(',\n')}\n)\n`, `299\n299\n${'x'.repeat(300)}\n`)
})

test('loop stack and AST indentation grow beyond former limits', () => {
    const depth = 270
    const lines = Array.from({length: depth}, (_, i) => `${'    '.repeat(i)}for i${i} in 0..!1 {`)
    lines.push(`${'    '.repeat(depth)}print(42)`)
    for (let i = depth - 1; i >= 0; i--) lines.push(`${'    '.repeat(i)}}`)
    const file = checkDynamicProgram('nested-loops', `${lines.join('\n')}\n`, '42\n')
    const debug = spawnSync(compiler, ['check', '--debug', file], {
        cwd: temp, encoding: 'utf8', maxBuffer: 16 * 1024 * 1024,
        env: {...process.env, LOTUS_LIBS: path.join(root, 'libs')}
    })
    assert.equal(debug.status, 0, debug.stderr)
    assert.match(debug.stdout, /i269/)
})

test('native registrations copy dynamic names and signatures', () => {
    const directory = path.join(temp, 'native-dynamic')
    fs.mkdirSync(directory)
    const cFile = path.join(directory, 'dynamic.c')
    const library = path.join(directory, process.platform === 'win32' ? 'dynamic.dll' : process.platform === 'darwin' ? 'libdynamic.dylib' : 'libdynamic.so')
    const params = Array.from({length: 40}, (_, i) => `int p${i}`).join(', ')
    fs.writeFileSync(cFile, `#include "lotus.h"
#include <stdio.h>
LOTUS_EXPORT int LOTUS_CALL native_function_with_a_name_longer_than_the_previous_sixty_three_byte_limit_299(${params}) {
    return p39;
}
LOTUS_EXPORT void LOTUS_CALL show(int value) {
    printf("%d\\n", value);
}
LOTUS_NATIVE_LIBRARY {
    char name[256];
    NativeType args[40];
    for (int i = 0; i < 40; i++) args[i] = LOTUS_I32;
    for (int i = 0; i < 300; i++) {
        snprintf(name, sizeof(name), "native_function_with_a_name_longer_than_the_previous_sixty_three_byte_limit_%d", i);
        reg(&(LotusFunctionInfo){.name = name, .returnType = LOTUS_I32, .argc = 40, .args = args, .fn = native_function_with_a_name_longer_than_the_previous_sixty_three_byte_limit_299});
    }
    LOTUS_FUNCTION(show, LOTUS_VOID, LOTUS_I32);
}
`)
    const flags = process.platform === 'darwin' ? ['-dynamiclib'] : ['-shared', '-fPIC']
    const built = spawnSync(process.env.CC ?? 'cc', [...flags, '-I', path.join(root, 'lotus-core'), cFile, '-o', library], {encoding: 'utf8'})
    assert.equal(built.status, 0, built.stderr)
    const args = Array.from({length: 40}, (_, i) => `    ${i}`).join(',\n')
    checkDynamicProgram('native-tables', `show(native_function_with_a_name_longer_than_the_previous_sixty_three_byte_limit_299(\n${args}\n))\n`, '39\n', directory)
})

let frontendHarness
const buildFrontendHarness = () => {
    if (frontendHarness) return frontendHarness
    const config = JSON.parse(fs.readFileSync(path.join(root, 'lotus-scripts-config.json'), 'utf8'))
    const cmake = process.env.CMAKE ?? config.cmake ?? 'cmake'
    let buildDirectory = path.dirname(compiler)
    if (!fs.existsSync(path.join(buildDirectory, 'CMakeCache.txt'))) {
        buildDirectory = path.join(temp, 'frontend-build')
        const configured = spawnSync(cmake, [
            '-S', root, '-B', buildDirectory, '-G', 'Ninja', '-DLOTUS_BUILD_CORE=OFF',
            '-DCMAKE_BUILD_TYPE=Debug'
        ], {encoding: 'utf8'})
        assert.equal(configured.status, 0, configured.error?.message || configured.stderr || configured.stdout)
    }
    const built = spawnSync(cmake, [
        '--build', buildDirectory, '--target', 'source_context_test'
    ], {encoding: 'utf8'})
    assert.equal(built.status, 0, built.error?.message || built.stderr || built.stdout)
    frontendHarness = path.join(buildDirectory, `source_context_test${process.platform === 'win32' ? '.exe' : ''}`)
    return frontendHarness
}

test('source contexts retain independent files, ASTs and diagnostic locations', () => {
    const harness = buildFrontendHarness()
    const first = path.join(temp, 'first source.lt')
    const second = path.join(temp, 'second source.lt')
    const firstText = 'class Shared {\n    int value = 1\n}\nShared item = {}\nitem.value += 2\n'
    const secondText = 'class Shared {\n    string value = "second"\n}\nShared item = {}\nitem.value += "!"\n'
    fs.writeFileSync(first, firstText)
    fs.writeFileSync(second, secondText)
    for (let i = 0; i < 20; i++) fs.writeFileSync(`${second}.${i}.lt`, secondText)
    const execute = mode => spawnSync(harness, [first, second, mode], {encoding: 'utf8'})
    const success = execute('check')
    assert.equal(success.status, 0, success.stderr)
    assert.equal(success.stdout, 'ok\n')
    for (const [mode, file, marker, line] of [
        ['diagnostic-first', first, 'first file marker', 'int value = 1'],
        ['diagnostic-second', second, 'second file marker', 'string value = "second"']
    ]) {
        const result = execute(mode)
        assert.equal(result.status, 1)
        assert.ok(result.stderr.includes(`${file}:2:5`), result.stderr)
        assert.ok(result.stderr.includes(marker), result.stderr)
        assert.ok(result.stderr.includes(`2 |     ${line}`), result.stderr)
    }
    fs.writeFileSync(first, 'int wrong = "first source type error"\n')
    const error = execute('check-first')
    assert.equal(error.status, 1)
    assert.ok(error.stderr.includes(`${first}:1:`), error.stderr)
    assert.ok(error.stderr.includes('int wrong = "first source type error"'), error.stderr)
    assert.ok(!error.stderr.includes('string value = "second"'), error.stderr)
    fs.writeFileSync(first, firstText)
    fs.writeFileSync(second, 'int unfinished =\n')
    const syntax = execute('check')
    assert.equal(syntax.status, 1)
    assert.ok(syntax.stderr.includes(`${second}:2:1`), syntax.stderr)
    fs.writeFileSync(second, '&\n')
    const lexical = execute('check')
    assert.equal(lexical.status, 1)
    assert.ok(lexical.stderr.includes(`${second}:1:1`), lexical.stderr)
    assert.ok(lexical.stderr.includes('1 | &'), lexical.stderr)
})

const writeModules = (name, files) => {
    const directory = path.join(temp, name)
    for (const [relative, source] of Object.entries(files)) {
        const file = path.join(directory, relative)
        fs.mkdirSync(path.dirname(file), {recursive: true})
        fs.writeFileSync(file, source)
    }
    return directory
}

const loadModules = (entry, count) => {
    const result = spawnSync(buildFrontendHarness(), [entry, String(count), 'modules'], {
        cwd: os.tmpdir(), encoding: 'utf8'
    })
    assert.equal(result.status, 0, result.stderr)
    assert.ok(result.stdout.startsWith(`files ${count}\n`), result.stdout)
    return result.stdout
}

test('module loader resolves relative paths, aliases and shared dependencies once', () => {
    const directory = writeModules('diamond', {
        'main.lt': 'import { value as leftValue, extra, } from "./left.lt"\nimport { value as rightValue } from "./right.lt"\nimport { value } from "./sub/../shared.lt"\n',
        'left.lt': 'import { value as shared } from "./shared.lt"\nexport fn value(): int {\n    return shared()\n}\nexport fn extra() {\n}\n',
        'right.lt': 'import { value as shared } from "./shared.lt"\nexport fn value(): int {\n    return shared()\n}\n',
        'shared.lt': 'export fn value(): int {\n    return 42\n}\n',
        'sub/empty.lt': ''
    })
    const output = loadModules(path.join(directory, 'main.lt'), 4)
    assert.match(output, /import value as leftValue/)
    assert.match(output, /import extra as extra/)
    assert.match(output, /import value as rightValue/)
    assert.equal(output.split('\n').filter(line => line.startsWith('module ') && line.endsWith('shared.lt')).length, 1)
})

test('two module graphs can load the same library outside their project directories', () => {
    const directory = writeModules('shared-library', {
        'one/main.lt': 'import { value } from "../shared library/общая.lt"\n',
        'two/main.lt': 'import { value } from "../shared library/общая.lt"\n',
        'shared library/общая.lt': 'export fn value(): int {\n    return 42\n}\n'
    })
    loadModules(path.join(directory, 'one/main.lt'), 2)
    loadModules(path.join(directory, 'two/main.lt'), 2)
})

test('module identity and relative paths follow symbolic link targets', {skip: process.platform === 'win32'}, () => {
    const directory = writeModules('module-symlinks', {
        'main.lt': 'import { value } from "./alias.lt"\nimport { value as original } from "./library/value.lt"\n',
        'library/value.lt': 'import { other } from "./other.lt"\nexport fn value(): int {\n    return other()\n}\n',
        'library/other.lt': 'export fn other(): int {\n    return 42\n}\n'
    })
    fs.symlinkSync(path.join(directory, 'library/value.lt'), path.join(directory, 'alias.lt'))
    loadModules(path.join(directory, 'main.lt'), 3)
    fs.writeFileSync(path.join(directory, 'library/other.lt'), 'import { value } from "../alias.lt"\n')
    const result = run(['check', path.join(directory, 'main.lt')])
    assert.equal(result.status, 1)
    assert.match(result.stderr, /Import cycle:/)
    assert.match(result.stderr, /value\.lt:1:/)
    assert.match(result.stderr, /other\.lt:1:/)
})

test('module cycles show the full cycle with source positions', () => {
    const directory = writeModules('module-cycles', {
        'main.lt': 'import { value } from "./a.lt"\n',
        'a.lt': 'import { value } from "./b.lt"\n',
        'b.lt': 'import { value } from "./c.lt"\n',
        'c.lt': 'import { value } from "./a.lt"\n',
        'self.lt': 'import { value } from "./self.lt"\n'
    })
    for (const command of ['check', 'run', 'build']) {
        const result = run([command, path.join(directory, 'main.lt')])
        assert.equal(result.status, 1)
        assert.equal(result.stdout, '')
        assert.match(result.stderr, /Import cycle:/)
        for (const file of ['a.lt', 'b.lt', 'c.lt']) assert.ok(result.stderr.includes(`${file}:1:`), result.stderr)
        assert.ok(!fs.existsSync(path.join(directory, `main.lt${suffix}`)))
    }
    const self = run(['check', path.join(directory, 'self.lt')])
    assert.equal(self.status, 1)
    assert.match(self.stderr, /Import cycle:/)
    assert.ok(self.stderr.includes('self.lt:1:'), self.stderr)
})

test('dependency read and syntax errors identify the right file and import', () => {
    const directory = writeModules('module-errors', {
        'main.lt': 'import { value } from "./library/value.lt"\n',
        'library/value.lt': 'import { value } from "../missing.lt"\n'
    })
    const entry = path.join(directory, 'main.lt')
    let result = run(['check', entry])
    assert.equal(result.status, 1)
    assert.match(result.stderr, /Cannot import/)
    assert.ok(result.stderr.includes('value.lt:1:'), result.stderr)
    fs.writeFileSync(path.join(directory, 'library/value.lt'), 'int value =\n')
    result = run(['check', entry])
    assert.equal(result.status, 1)
    assert.ok(result.stderr.includes('value.lt:2:1'), result.stderr)
    fs.writeFileSync(path.join(directory, 'library/value.lt'), '&\n')
    result = run(['check', entry])
    assert.equal(result.status, 1)
    assert.ok(result.stderr.includes('value.lt:1:1'), result.stderr)
    assert.ok(result.stderr.includes('1 | &'), result.stderr)
})

test('module checking resolves bindings without executing dependencies', () => {
    const directory = writeModules('module-bindings', {
        'main.lt': 'import { value } from "./value.lt"\nprint("entry must not run")\n',
        'value.lt': 'export fn value(): int {\n    return 42\n}\nprint("dependency must not run")\n'
    })
    loadModules(path.join(directory, 'main.lt'), 2)
    const checked = run(['check', path.join(directory, 'main.lt')])
    assert.equal(checked.status, 0, checked.stderr)
    assert.equal(checked.stdout, '')
    for (const command of ['run', 'build']) {
        const result = run([command, path.join(directory, 'main.lt')])
        assert.equal(result.status, 1)
        assert.equal(result.stdout, '')
        assert.match(result.stderr, /Module execution is not implemented yet/)
    }
})

test('module dependency graphs grow beyond fixed table sizes', () => {
    const files = {}
    for (let i = 0; i < 300; i++)
        files[`part${i}.lt`] = (i === 299 ? '' : `import { value as following } from "./part${i + 1}.lt"\n`) + 'export fn value(): int {\n    return 1\n}\n'
    const directory = writeModules('module-chain', files)
    loadModules(path.join(directory, 'part0.lt'), 300)
})

const checkModules = (name, files) => {
    const directory = writeModules(name, files)
    return run(['check', path.join(directory, 'main.lt')])
}

test('imported functions and classes resolve aliases, signatures, defaults and methods', () => {
    const result = checkModules('exported-api', {
        'main.lt': `Box box = { value: make().value }
int answer = box.read()
Wrapper wrapped = { box: box }

class Wrapper {
    Box box
}

fn unwrap(value: Box): Box {
    return value
}

import { Value as Box, create as make } from "./api.lt"
`,
        'api.lt': `export fn create(): Value {
    return { value: helper() }
}

export class Value {
    int value = helper()

    fn read(): int {
        return this.value
    }
}

fn helper(): int {
    return stored
}

int stored = 42
`
    })
    assert.equal(result.status, 0, result.stderr)
    assert.equal(result.stdout, '')
})

test('modules keep identical private names and methods isolated', () => {
    const result = checkModules('private-names', {
        'main.lt': `import { Value as NumberBox, create as numberBox } from "./number.lt"
import { Value as TextBox, create as textBox } from "./text.lt"

NumberBox first = numberBox()
TextBox second = textBox()
int number = first.read()
string text = second.read()
`,
        'number.lt': `int stored = 42

fn helper(): int {
    return stored
}

export class Value {
    int value = helper()

    fn read(): int {
        return this.value
    }
}

export fn create(): Value {
    return {}
}
`,
        'text.lt': `string stored = "text"

fn helper(): string {
    return stored
}

export class Value {
    string value = helper()

    fn read(): string {
        return this.value
    }
}

export fn create(): Value {
    return {}
}
`
    })
    assert.equal(result.status, 0, result.stderr)
})

test('imports reject private and missing names and implicit re-exports', () => {
    for (const [name, declaration, message] of [
        ['private-function', 'fn hidden() {\n}\n', /'hidden' is not exported/],
        ['private-class', 'class hidden {\n}\n', /'hidden' is not exported/],
        ['private-global', 'int hidden = 42\n', /'hidden' is not exported/],
        ['missing', '', /has no declaration 'hidden'/],
        ['re-export', 'import { hidden } from "./inner.lt"\n', /has no declaration 'hidden'/]
    ]) {
        const result = checkModules(name, {
            'main.lt': 'import { hidden } from "./api.lt"\n',
            'api.lt': declaration,
            'inner.lt': 'export fn hidden() {\n}\n'
        })
        assert.equal(result.status, 1, name)
        assert.match(result.stderr, message)
        assert.match(result.stderr, /main\.lt:1:10/)
    }
})

test('import aliases reject duplicate and conflicting module names', () => {
    for (const [name, source, message] of [
        ['duplicate', 'import { value as item, value as item } from "./api.lt"\n', /imported name 'item' is already declared/],
        ['two-imports', 'import { value } from "./api.lt"\nimport { value } from "./api.lt"\n', /imported name 'value' is already declared/],
        ['function', 'import { value } from "./api.lt"\nfn value() {\n}\n', /name 'value' conflicts with an import/],
        ['class', 'import { value } from "./api.lt"\nclass value {\n}\n', /name 'value' conflicts with an import/],
        ['global', 'import { value } from "./api.lt"\nint value = 1\n', /name 'value' conflicts with an import/],
        ['native', 'import { value as print } from "./api.lt"\n', /function 'print' is already declared/]
    ]) {
        const result = checkModules(`binding-conflict-${name}`, {
            'main.lt': source,
            'api.lt': 'export fn value(): int {\n    return 1\n}\n'
        })
        assert.equal(result.status, 1, name)
        assert.match(result.stderr, message)
        assert.match(result.stderr, /main\.lt:/)
    }
})

test('class aliases share identity but equal class names in separate modules do not', () => {
    const api = 'export class Value {\n    int value = 1\n}\n'
    const good = checkModules('class-alias-identity', {
        'main.lt': `import { Value as First, Value as Second } from "./api.lt"
First first = {}
Second second = first
`,
        'api.lt': api
    })
    assert.equal(good.status, 0, good.stderr)
    const bad = checkModules('class-module-identity', {
        'main.lt': `import { Value as First } from "./first.lt"
import { Value as Second } from "./second.lt"
First first = {}
Second second = first
`,
        'first.lt': api,
        'second.lt': api
    })
    assert.equal(bad.status, 1)
    assert.match(bad.stderr, /main\.lt:4:/)
})

test('only imported aliases are visible and functions cannot be used as types', () => {
    for (const [name, source, message] of [
        ['original-name', 'original()\n', /function 'original' is not declared/],
        ['private-name', 'helper()\n', /function 'helper' is not declared/],
        ['function-type', 'alias item = {}\n', /Unknown type 'alias'/],
        ['argument-type', 'alias("text")\n', /argument 1 of 'alias': expected int, got string/]
    ]) {
        const result = checkModules(name, {
            'main.lt': `import { original as alias } from "./api.lt"\n${source}`,
            'api.lt': `export fn original(value: int): int {
    return helper(value)
}

fn helper(value: int): int {
    return value
}
`
        })
        assert.equal(result.status, 1, name)
        assert.match(result.stderr, message)
        assert.match(result.stderr, /main\.lt:2:/)
    }
})

test('unused private function bodies are checked in the declaring module', () => {
    const result = checkModules('dependency-body', {
        'main.lt': `import { value } from "./api.lt"

fn onlyHere(): int {
    return 1
}
`,
        'api.lt': `export fn value(): int {
    return 42
}

fn unused(): int {
    return onlyHere()
}
`
    })
    assert.equal(result.status, 1)
    assert.match(result.stderr, /function 'onlyHere' is not declared/)
    assert.match(result.stderr, /api\.lt:6:/)
})
