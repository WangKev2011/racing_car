// Use the same executable as the desktop shortcut. Drivers can cache the Cmd
// executable separately. This optional tool never runs on a normal launch.
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseArgs } from 'node:util';

const { values: options } = parseArgs({ options: {
    'garage-only': { type: 'boolean' },
    'save-cockpits': { type: 'string' },
    'engine-root': { type: 'string', default: join(process.env.USERPROFILE, 'Epic Games', 'UE_5.9') },
    cache: { type: 'string', default: 'D:/ApexInfinite/DerivedDataCache' }
}});
const game = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const exe = join(options['engine-root'], 'Engine/Binaries/Win64/UnrealEditor.exe');
const saved = join(game, 'Saved');
const logs = join(saved, 'Logs');
mkdirSync(logs, { recursive: true });
const work = mkdtempSync(join(saved, 'DrivingWarmup-'));
const log = join(logs, 'DrivingShaderWarmup.log');
const tests = ['ApexInfinite.Vehicle.Shots', 'ApexInfinite.WorldTour'];
try {
    const config = 'Config/WindowsEditor/GameUserSettings.ini';
    if (existsSync(join(saved, config))) {
        const dest = join(work, 'Saved', config);
        mkdirSync(dirname(dest), { recursive: true });
        copyFileSync(join(saved, config), dest);
    }
    const args = [join(game, 'ApexInfinite.uproject'), '-game', '-windowed', '-ResX=1600', '-ResY=900',
        '-NoSplash', '-RenderOffscreen', '-NoSound', '-Unattended', '-NoP4', '-NoIni',
        '-UserDir=' + work, '-ApexTuneDir=' + join(work, 'tunes'), '-abslog=' + log];
    if (existsSync(options.cache)) args.push('-DDC=(InstalledEnginePak,ZenLocal,Local(ReadOnly=true))', '-LocalDataCachePath=' + options.cache);
    if (options['save-cockpits'] && !options['garage-only']) args.push('-ApexNavProbe');
    if (options['garage-only']) args.push('-seconds=3', '-ExecCmds=t.MaxFPS 24');
    else args.push('-ApexCaptureDir=' + join(work, 'shots'), '-seconds=900',
        '-ExecCmds=t.MaxFPS 45,Automation RunTests ' + tests.join('+'), '-TestExit=Automation Test Queue Empty');

    console.log('Warming local graphics pipelines. Log: ' + log);
    const start = Date.now();
    const result = spawnSync(exe, args, { windowsHide: true, stdio: 'ignore' });
    if (result.error) throw result.error;
    if (result.status !== 0) throw Error('UE exit ' + result.status);
    const text = readFileSync(log, 'utf8');
    if (/Fatal error:|LogAutomationController: Error:|Failed to compile Material/.test(text))
        throw Error('Warm-up failed. Inspect ' + log);
    if (!options['garage-only']) for (const name of tests) {
        if (!text.split('\n').some(line => line.includes('Result={Success}') && line.includes('Path={' + name + '}')))
            throw Error('Incomplete warm-up: ' + name);
    }
    if (options['save-cockpits'] && !options['garage-only']) {
        const out = resolve(options['save-cockpits']);
        mkdirSync(out, { recursive: true });
        const shots = join(work, 'shots');
        for (const name of readdirSync(shots).filter(file => /^vehicle-.*-cockpit\.png$/.test(file)))
            copyFileSync(join(shots, name), join(out, name));
    }
    const stamp = text.match(/^\[(\d{4})\.(\d\d)\.(\d\d)-(\d\d)\.(\d\d)\.(\d\d):(\d{3})\]\[\s*[1-9]\d*\]/m);
    if (!stamp) throw Error('No logged frames');
    const [year, month, ...rest] = stamp.slice(1).map(Number);
    console.log('First logged frame: ' + ((Date.UTC(year, month-1, ...rest) - start)/1000).toFixed(2) + ' s');
} finally {
    // Only the private, newly-created test profile and captures are disposable.
    if (dirname(work) === saved) rmSync(work, { recursive: true, force: true, maxRetries: 3 });
}
