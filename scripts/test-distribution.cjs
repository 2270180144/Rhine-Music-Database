const assert = require('node:assert/strict');
const { spawnSync } = require('node:child_process');
const { test } = require('node:test');
const { distributionArgs } = require('./distribution.cjs');

function check(system, expected, env = {}, error) {
    const args = [
        '-DCMAKE_SYSTEM_NAME=' + system,
        '-DEXPECTED=' + expected,
        ...distributionArgs(env),
        '-P',
        'scripts/test-distribution.cmake',
    ];
    const result = spawnSync('cmake', args, { encoding: 'utf8' });
    if (error) {
        assert.notEqual(result.status, 0);
        assert.match(result.stderr, error);
    } else {
        assert.equal(result.status, 0, result.stderr);
    }
}

test('community platform limits and npm overrides', () => {
    check('Windows', 'DSP;UPDATER;SENTRY;SQL_CACHE;D3D12_BACKEND;FIDELITYFX');
    check('Linux', 'UPDATER;SQL_CACHE;FIDELITYFX', { RHINE_ENABLE_SENTRY: 'ON', RHINE_ENABLE_DSP: 'ON' });
    for (const system of ['Darwin', 'iOS']) {
        check(system, 'DSP;UPDATER;SENTRY;SQL_CACHE', {
            RHINE_ENABLE_FIDELITYFX: 'ON',
            RHINE_ENABLE_D3D12_BACKEND: 'ON',
        });
    }
    check('Windows', 'UPDATER;SENTRY', {
        RHINE_ENABLE_FIDELITYFX: 'OFF',
        RHINE_ENABLE_DSP: 'OFF',
        RHINE_ENABLE_SQL_CACHE: 'OFF',
        RHINE_ENABLE_D3D12_BACKEND: 'OFF',
    });
    check('Linux', '', { RHINE_DISTRIBUTION: 'unknown' }, /Unsupported RHINE_DISTRIBUTION/);
    check('Linux', '', { RHINE_ENABLE_FIDELITYFX: 'OF' }, /RHINE_ENABLE_FIDELITYFX must be ON or OFF/);
});
