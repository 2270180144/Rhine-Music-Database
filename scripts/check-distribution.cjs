// 核对实际桌面应用和播放服务。静态 SDK 不会出现在动态库清单里，同时检查业务入口和随包文件。
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { readDistribution } = require('./distribution.cjs');
const layout = require('./app-layout.cjs');

const { values, positionals } = require('node:util').parseArgs({
    options: { expect: { type: 'string' } },
    allowPositionals: true,
});
const [build = 'output/qt-build', app = layout.app] = positionals;
const config = readDistribution(build);
const mac = process.platform === 'darwin';
const win = process.platform === 'win32';
// CI 的预期独立于生成清单，防止配置和产物一起回退到默认值。
if (values.expect !== undefined) {
    assert(['default', 'trimmed'].includes(values.expect), 'Expected default or trimmed');
    const enabled = values.expect === 'default';
    assert.deepEqual(config, { profile: 'community', updater: enabled, sentry: enabled && (mac || win) });
}
const service = {
    darwin: 'Contents/Helpers/RhinePlaybackService.app/Contents/MacOS/RhinePlaybackService',
    win32: 'RhinePlaybackService.exe',
    linux: 'usr/bin/RhinePlaybackService',
}[process.platform];

function checkBinary(file, updater) {
    const bytes = fs.readFileSync(path.join(app, file));
    const contains = (text) => bytes.includes(text) || bytes.includes(text, 0, 'utf16le');
    for (const marker of ['AppUpdater', '/releases/latest/download/update.json', 'update:check']) {
        assert.equal(contains(marker), updater, `${file} unexpected presence or absence of ${marker}`);
    }
    if (!updater) {
        for (const action of ['update:auto', 'update:cancel', 'update:release']) {
            assert(!contains(action), `${file} contains disabled action ${action}`);
        }
    }
    assert.equal(contains('sentry-consent'), config.sentry, `${file} Sentry preference`);
    if (!config.sentry) {
        for (const marker of [
            'RhineSentry',
            'sentry_options_new',
            '--sentry-crash-test',
            'sentry:diagnose',
        ]) {
            assert(!contains(marker), `${file} contains disabled telemetry marker ${marker}`);
        }
    }
}

checkBinary(layout.executable, config.updater);
checkBinary(service, false);
const helpers = mac
    ? ['Contents/MacOS/sentry-crash', 'Contents/Resources/Sentry-LICENSE']
    : ['sentry-crash.exe', 'sentry-wer.dll', 'Sentry-LICENSE'];
if (mac || win) {
    for (const file of helpers) {
        assert.equal(
            fs.existsSync(path.join(app, file)),
            config.sentry,
            `Unexpected package layout: ${file}`,
        );
    }
}
console.log('Distribution package verified', config);
