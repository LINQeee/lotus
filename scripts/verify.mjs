#!/usr/bin/env node
import fs from 'node:fs'
import path from 'node:path'
import {spawnSync} from 'node:child_process'
import {fileURLToPath} from 'node:url'
import {parseArgs} from 'node:util'

const root = fileURLToPath(new URL('../', import.meta.url))
const usage = `Usage: node scripts/verify.mjs --feature PATH | --full
  --feature PATH  Run a test feature or .lt file in JIT and AOT
  --full          Check style, all language tests, then CLI tests
  -h, --help      Show this help

Paths are relative to testsDir in lotus-test-config.json.
Logs are kept in tests/.results/verify-*/. Checks use the working tree.`

const main = () => {
    const {values} = parseArgs({options: {
        feature: {type: 'string'}, full: {type: 'boolean'}, help: {type: 'boolean', short: 'h'}
    }})
    if (values.help) {
        console.log(usage)
        return 0
    }
    if (Boolean(values.full) === (values.feature !== undefined)) throw new Error(usage)

    const config = JSON.parse(fs.readFileSync(path.join(root, 'lotus-test-config.json'), 'utf8'))
    if (config.build !== true) throw new Error('Verification requires build: true in lotus-test-config.json')
    const selection = []
    if (values.feature !== undefined) {
        if (!values.feature.trim()) throw new Error('--feature requires a test directory or .lt file')
        const tests = fs.realpathSync(path.resolve(root, config.testsDir))
        const file = fs.realpathSync(path.resolve(tests, values.feature))
        const relative = path.relative(tests, file)
        if (relative === '..' || relative.startsWith(`..${path.sep}`) || path.isAbsolute(relative))
            throw new Error('--feature must be inside testsDir')
        if (!fs.statSync(file).isDirectory() && !file.endsWith('.lt')) throw new Error('Expected a directory or .lt file')
        selection.push(file)
    }

    const parent = path.join(root, 'tests/.results')
    fs.mkdirSync(parent, {recursive: true})
    const directory = fs.mkdtempSync(path.join(parent, 'verify-'))
    const git = args => {
        const result = spawnSync('git', args, {cwd: root, encoding: 'utf8'})
        return result.status === 0 ? result.stdout.trimEnd() : null
    }
    const summary = {
        startedAt: new Date().toISOString(), root, platform: process.platform, arch: process.arch,
        node: process.version, head: git(['rev-parse', 'HEAD']),
        workingTree: git(['status', '--short']), submodules: git(['submodule', 'status', '--recursive']),
        scope: values.full ? 'full' : values.feature, status: 'running', steps: []
    }
    const summaryPath = path.join(directory, 'summary.json')
    const save = () => fs.writeFileSync(summaryPath, JSON.stringify(summary, null, 2) + '\n')
    const steps = [
        ...(values.full ? [{name: 'style', command: ['bash', 'scripts/style.sh', '--check']}] : []),
        {name: 'language', command: [process.execPath, 'tools/lotus-test/bin/lotus-test.mjs', '--mode', 'both', ...selection]},
        ...(values.full ? [{name: 'cli', command: [process.execPath, '--test', 'scripts/test-cli.mjs']}] : [])
    ]
    summary.steps = steps.map(step => ({...step, status: 'pending', log: path.join(directory, `${step.name}.log`)}))
    save()
    console.log(`Lotus verification: ${summary.scope} (working tree)\nLogs: ${directory}`)

    const env = {...process.env, NO_COLOR: '1', LOTUS_COMPILER: path.resolve(root, config.compiler)}
    // Node suppresses nested --test runs when this internal marker is inherited
    delete env.NODE_TEST_CONTEXT
    let exitCode = 0
    for (const step of summary.steps) {
        if (exitCode) {
            step.status = 'skipped'
            console.log(`SKIP ${step.name}: earlier check failed`)
            continue
        }
        step.status = 'running'
        save()
        console.log(`RUN  ${step.name}`)
        const started = performance.now()
        const log = fs.openSync(step.log, 'w')
        let result
        try {
            fs.writeSync(log, `Command: ${JSON.stringify(step.command)}\nDirectory: ${root}\n\n`)
            result = spawnSync(step.command[0], step.command.slice(1), {
                cwd: root, stdio: ['ignore', log, log],
                env
            })
            if (result.error) fs.writeSync(log, `\n${result.error.message}\n`)
            if (result.signal) fs.writeSync(log, `\nTerminated by ${result.signal}\n`)
        } finally {
            fs.closeSync(log)
        }
        step.seconds = Number(((performance.now() - started) / 1000).toFixed(2))
        step.exitCode = result.status
        step.signal = result.signal
        step.error = result.error?.message
        step.status = result.status === 0 && !result.error && !result.signal ? 'passed' : 'failed'
        if (step.status === 'failed') exitCode = result.status || 1
        save()
        console.log(`${step.status === 'passed' ? 'PASS' : 'FAIL'} ${step.name} (${step.seconds}s): ${step.log}`)
        if (exitCode) {
            const fd = fs.openSync(step.log, 'r')
            try {
                const size = fs.fstatSync(fd).size
                const buffer = Buffer.alloc(Math.min(size, 4096))
                fs.readSync(fd, buffer, 0, buffer.length, size - buffer.length)
                console.error(buffer.toString().trimEnd().split('\n').slice(-12).join('\n'))
            } finally {
                fs.closeSync(fd)
            }
        }
    }
    summary.status = exitCode ? 'failed' : 'passed'
    summary.exitCode = exitCode
    summary.finishedAt = new Date().toISOString()
    save()
    console.log(`${summary.status.toUpperCase()}: ${summaryPath}`)
    return exitCode
}

try {
    process.exitCode = main()
} catch (error) {
    console.error(`ERROR: ${error.message}`)
    process.exitCode = 2
}
