import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {fileURLToPath} from 'node:url'
import {test} from 'node:test'

const script = fileURLToPath(new URL('./verify.mjs', import.meta.url))
const fixture = t => {
    const root = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'lotus verify ')))
    t.after(() => fs.rmSync(root, {recursive: true, force: true}))
    for (const dir of ['scripts', 'tools/lotus-test/bin', 'tests/a feature'])
        fs.mkdirSync(path.join(root, dir), {recursive: true})
    fs.copyFileSync(script, path.join(root, 'scripts/verify.mjs'))
    fs.writeFileSync(path.join(root, 'lotus-test-config.json'), JSON.stringify({
        build: true, compiler: 'custom build/lotus', testsDir: 'tests'
    }))
    fs.writeFileSync(path.join(root, 'tests/a feature/example.lt'), '// expect: ""\n')
    fs.writeFileSync(path.join(root, 'scripts/style.sh'), 'printf "style\\n" >> order.log\n')
    fs.writeFileSync(path.join(root, 'tools/lotus-test/bin/lotus-test.mjs'), `
import fs from 'node:fs'
fs.appendFileSync('order.log', 'language\\n')
fs.writeFileSync('arguments.json', JSON.stringify(process.argv.slice(2)))
console.log('x'.repeat(2 * 1024 * 1024))
console.error('runner diagnostic')
process.exitCode = Number(process.env.VERIFY_TEST_EXIT ?? 0)
`)
    fs.writeFileSync(path.join(root, 'scripts/test-cli.mjs'), `
import fs from 'node:fs'
fs.appendFileSync('order.log', 'cli\\n')
console.log(process.env.LOTUS_COMPILER)
`)
    const run = (args, env = {}) => spawnSync(process.execPath, [path.join(root, 'scripts/verify.mjs'), ...args], {
        cwd: os.tmpdir(), encoding: 'utf8', env: {...process.env, ...env}
    })
    const reports = () => fs.readdirSync(path.join(root, 'tests/.results')).map(name => {
        const directory = path.join(root, 'tests/.results', name)
        return JSON.parse(fs.readFileSync(path.join(directory, 'summary.json'), 'utf8'))
    })
    return {root, run, reports}
}

test('feature selection runs both modes from another directory and keeps large logs', t => {
    const {root, run, reports} = fixture(t)
    const result = run(['--feature', 'a feature'])
    assert.equal(result.status, 0, result.stderr)
    assert.ok(result.stdout.length < 2000)
    assert.equal(result.stderr, '')
    assert.deepEqual(JSON.parse(fs.readFileSync(path.join(root, 'arguments.json'))),
        ['--mode', 'both', path.join(root, 'tests/a feature')])
    assert.equal(fs.readFileSync(path.join(root, 'order.log'), 'utf8'), 'language\n')
    const [report] = reports()
    assert.equal(report.status, 'passed')
    assert.equal(report.steps.length, 1)
    const log = fs.readFileSync(report.steps[0].log, 'utf8')
    assert.ok(log.length > 2 * 1024 * 1024)
    assert.match(log, /runner diagnostic/)
})

test('full verification runs existing commands in order with the configured compiler', t => {
    const {root, run, reports} = fixture(t)
    const result = run(['--full'], {LOTUS_COMPILER: '/wrong/compiler'})
    assert.equal(result.status, 0, result.stderr)
    assert.equal(fs.readFileSync(path.join(root, 'order.log'), 'utf8'), 'style\nlanguage\ncli\n')
    assert.deepEqual(JSON.parse(fs.readFileSync(path.join(root, 'arguments.json'))), ['--mode', 'both'])
    const [report] = reports()
    assert.ok(report.steps.every(step => step.status === 'passed'))
    assert.ok(fs.readFileSync(report.steps[2].log, 'utf8').includes(path.join(root, 'custom build/lotus')))
})

test('a failed command preserves its exit status and logs and skips later checks', t => {
    const {root, run, reports} = fixture(t)
    const result = run(['--full'], {VERIFY_TEST_EXIT: '7'})
    assert.equal(result.status, 7)
    assert.match(result.stderr, /runner diagnostic/)
    assert.ok(result.stderr.length < 4500)
    assert.equal(fs.readFileSync(path.join(root, 'order.log'), 'utf8'), 'style\nlanguage\n')
    const [report] = reports()
    assert.equal(report.status, 'failed')
    assert.equal(report.exitCode, 7)
    assert.deepEqual(report.steps.map(step => step.status), ['passed', 'failed', 'skipped'])
    assert.equal(fs.existsSync(report.steps[2].log), false)
})

test('a style failure cannot produce a passing full verification', t => {
    const {root, run, reports} = fixture(t)
    fs.writeFileSync(path.join(root, 'scripts/style.sh'), 'echo "style error" >&2\nexit 3\n')
    assert.equal(run(['--full']).status, 3)
    assert.equal(fs.existsSync(path.join(root, 'order.log')), false)
    assert.deepEqual(reports()[0].steps.map(step => step.status), ['failed', 'skipped', 'skipped'])
})

test('repeated runs preserve separate reports', t => {
    const {run, reports} = fixture(t)
    assert.equal(run(['--feature', 'a feature/example.lt']).status, 0)
    assert.equal(run(['--feature', 'a feature/example.lt']).status, 0)
    const saved = reports()
    assert.equal(saved.length, 2)
    assert.notEqual(saved[0].steps[0].log, saved[1].steps[0].log)
})

test('help and invalid selections do not launch commands', t => {
    const {root, run} = fixture(t)
    assert.equal(run(['--help']).status, 0)
    for (const args of [[], ['--full', '--feature', 'a feature'], ['--feature', ''],
        ['--feature', '..'], ['--feature', 'missing'], ['--unknown']])
        assert.equal(run(args).status, 2, JSON.stringify(args))
    assert.equal(fs.existsSync(path.join(root, 'order.log')), false)
    assert.equal(fs.existsSync(path.join(root, 'tests/.results')), false)
})

test('verification refuses to silently reuse stale binaries', t => {
    const {root, run} = fixture(t)
    fs.writeFileSync(path.join(root, 'lotus-test-config.json'), JSON.stringify({build: false}))
    const result = run(['--feature', 'a feature'])
    assert.equal(result.status, 2)
    assert.match(result.stderr, /build: true/)
    assert.equal(fs.existsSync(path.join(root, 'order.log')), false)
})

test('a command that cannot start fails with a retained diagnostic', t => {
    const {root, run, reports} = fixture(t)
    const result = run(['--full'], {PATH: path.join(root, 'missing-tools')})
    assert.equal(result.status, 1)
    assert.match(result.stderr, /ENOENT/)
    const [report] = reports()
    assert.equal(report.status, 'failed')
    assert.match(report.steps[0].error, /ENOENT/)
    assert.equal(report.steps[1].status, 'skipped')
})

test('a terminated command is never reported as passed', {skip: process.platform === 'win32'}, t => {
    const {root, run, reports} = fixture(t)
    fs.writeFileSync(path.join(root, 'tools/lotus-test/bin/lotus-test.mjs'), "process.kill(process.pid, 'SIGTERM')\n")
    const result = run(['--feature', 'a feature'])
    assert.equal(result.status, 1)
    const [report] = reports()
    assert.equal(report.status, 'failed')
    assert.equal(report.steps[0].signal, 'SIGTERM')
    assert.match(fs.readFileSync(report.steps[0].log, 'utf8'), /Terminated by SIGTERM/)
})
