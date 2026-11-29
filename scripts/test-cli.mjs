import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {test, after} from 'node:test'
import {fileURLToPath} from 'node:url'

const root = fileURLToPath(new URL('../', import.meta.url))
const compiler = path.resolve(process.env.LOTUS_COMPILER ?? path.join(root, 'cmake-build-debug/lotus'))
const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'lotus-cli-'))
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

test('source contexts retain independent files, ASTs and diagnostic locations', () => {
    const config = JSON.parse(fs.readFileSync(path.join(root, 'lotus-scripts-config.json'), 'utf8'))
    const buildDirectory = path.dirname(compiler)
    const built = spawnSync(process.env.CMAKE ?? config.cmake ?? 'cmake', [
        '--build', buildDirectory, '--target', 'source_context_test'
    ], {encoding: 'utf8'})
    assert.equal(built.status, 0, built.stderr || built.stdout)
    const harness = path.join(buildDirectory, `source_context_test${process.platform === 'win32' ? '.exe' : ''}`)
    const first = path.join(temp, 'first source.lt')
    const second = path.join(temp, 'second source.lt')
    const firstText = 'class Shared {\n    int value = 1\n}\nShared item = {}\nitem.value += 2\n'
    const secondText = 'class Shared {\n    string value = "second"\n}\nShared item = {}\nitem.value += "!"\n'
    fs.writeFileSync(first, firstText)
    fs.writeFileSync(second, secondText)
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
