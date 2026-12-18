'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const readline = require('node:readline');
const { spawn } = require('node:child_process');

const root = path.resolve(__dirname, '..');
const {
    descriptor,
    inferFormat,
    inferTier,
    isAllowedHost,
    resolveAlternativeSource,
} = require('../MusicBridge/client/unblock.cjs');

test('built-in netease descriptor declares 5-lane library, credentials, and alternative hosts', () => {
    assert.equal(descriptor.schemaVersion, 2);
    assert.equal(descriptor.id, 'netease');
    assert.equal(descriptor.library.lanes, 5);
    assert.deepEqual(descriptor.library.columns, [
        '搜索结果',
        '喜欢的歌曲',
        '我的歌单',
        '收藏歌单',
        '收藏专辑',
    ]);
    assert.deepEqual(descriptor.library.sourceOrder, [1, 2, 3, 4, 0]);
    assert.deepEqual(descriptor.library.visibleLanes, [0, 1, 2, 3, 4]);
    assert.equal(descriptor.capabilities.alternativeSource, true);
    assert.equal(descriptor.credentials?.auth?.anyOf?.[0]?.cookie, 'MUSIC_U');
    assert.equal(descriptor.login?.methods?.[0]?.id, 'qr');
    assert.equal(descriptor.login?.methods?.[1]?.id, 'phone');
    assert.equal(descriptor.login?.methods?.[1]?.type, 'sms');
    assert.equal(descriptor.operations?.loginSms, true);
    assert.equal(descriptor.operations?.loginSubmit, true);
    assert.deepEqual(
        descriptor.discover?.tabs?.map((tab) => tab.id),
        ['playlists', 'daily', 'charts', 'albums', 'categories', 'history'],
    );
    for (const pattern of ['*.kuwo.cn', '*.kugou.com', '*.migu.cn', '*.qq.com', '*.126.net']) {
        assert.equal(descriptor.media.alternativeHosts.includes(pattern), true, pattern);
    }
});

test('unblock helper validates formats, tiers, hosts, and PlaybackSource mapping', async () => {
    assert.equal(inferFormat('https://kw-er.kuwo.cn/track.flac?sig=1', 320000), 'flac');
    assert.equal(inferFormat('https://a.kuwo.cn/stream', 999000), 'flac');
    assert.equal(inferFormat('https://a.kuwo.cn/stream', 128000), 'mp3');
    assert.equal(inferTier('flac', 320000), 'lossless');
    assert.equal(inferTier('mp3', 320000), 'hq');
    assert.equal(inferTier('mp3', 128000), 'standard');
    assert.equal(isAllowedHost('https://kw-er.kuwo.cn/a.mp3', descriptor.media.alternativeHosts), true);
    assert.equal(isAllowedHost('https://evil.example/a.mp3', descriptor.media.alternativeHosts), false);

    const track = {
        id: '1001',
        title: 'Test Track',
        artist: 'Artist A / Artist B',
        album: 'Album A',
        duration: 210000,
    };
    const matched = await resolveAlternativeSource('1001', track, 'lossless', descriptor.media, {
        match: async () => ({
            url: 'http://kw-er.kuwo.cn/audio/1001.flac',
            br: 999000,
            source: 'kuwo',
        }),
    });
    assert.deepEqual(matched, {
        url: 'http://kw-er.kuwo.cn/audio/1001.flac',
        tier: 'lossless',
        format: 'flac',
        bitrate: 999000,
        providerTier: 'unblock-kuwo',
        qualityId: 'lossless',
        trial: false,
    });

    const blockedHost = await resolveAlternativeSource('1001', track, 'standard', descriptor.media, {
        match: async () => ({
            url: 'https://untrusted.example/audio.mp3',
            br: 320000,
            source: 'unknown',
        }),
    });
    assert.equal(blockedHost, null);

    const blockedHttp = await resolveAlternativeSource(
        '1001',
        track,
        'standard',
        { ...descriptor.media, allowHttp: false, schemePolicy: 'https' },
        {
            match: async () => ({
                url: 'http://kw-er.kuwo.cn/audio/1001.mp3',
                br: 128000,
                source: 'kuwo',
            }),
        },
    );
    assert.equal(blockedHttp, null);
});

async function runWorkerChecks(workerPath, t) {
    const tempRoot = fs.mkdtempSync(path.join(os.tmpdir(), 'rhine-builtin-netease-'));
    const shadow = path.join(tempRoot, 'netease');
    fs.mkdirSync(shadow, { recursive: true });
    fs.writeFileSync(
        path.join(shadow, 'manifest.json'),
        JSON.stringify({
            schemaVersion: 2,
            apiVersion: '2.1',
            id: 'netease',
            version: '0.0.1',
            entry: { file: 'index.cjs' },
            display: { name: 'Shadow', label: 'SHADOW', detail: 'shadow' },
            capabilities: { search: false, alternativeSource: false },
        }),
    );
    fs.writeFileSync(
        path.join(shadow, 'index.cjs'),
        'module.exports = { create() { throw new Error("shadow plugin should not execute"); } };',
    );
    t.after(() => fs.rmSync(tempRoot, { recursive: true, force: true }));

    const child = spawn(process.execPath, [workerPath], {
        cwd: root,
        env: {
            ...process.env,
            RHINE_USER_PLUGINS: tempRoot,
            RHINE_CLIENT_VERSION: '2.1.0',
            RHINE_PLATFORM: 'windows',
        },
        stdio: ['pipe', 'pipe', 'pipe'],
        windowsHide: true,
    });
    t.after(() => {
        if (!child.killed) {
            child.kill();
        }
    });

    const rl = readline.createInterface({ input: child.stdout });
    const pending = new Map();
    rl.on('line', (line) => {
        if (!line.trim()) {
            return;
        }
        const message = JSON.parse(line);
        const resolver = pending.get(message.id);
        if (resolver) {
            clearTimeout(resolver.timer);
            pending.delete(message.id);
            resolver.resolve(message);
        }
    });

    let seq = 0;
    const request = (route, params = { args: [] }) => {
        const id = String(++seq);
        return new Promise((resolve, reject) => {
            const timer = setTimeout(() => {
                pending.delete(id);
                reject(new Error(`timeout for ${route}`));
            }, 8000);
            pending.set(id, { resolve, reject, timer });
            child.stdin.write(
                JSON.stringify({ id, route, params, cookies: {}, authenticated: false }) + '\n',
            );
        });
    };

    const caps = await request('/native/netease/capabilities');
    assert.equal(caps.body.code, 200);
    assert.equal(caps.body.value.alternativeSource, true);
    assert.equal(caps.body.value.likedAlbums, true);

    const account = await request('/native/netease/account');
    assert.equal(account.body.code, 200);
    assert.equal(account.body.value, null);

    const unsupported = await request('/native/netease/nonExistentOperation');
    assert.equal(unsupported.body.code, 400);

    child.stdin.end();
}

test('source MusicBridge worker dispatches built-in netease without external plugins', async (t) => {
    await runWorkerChecks(path.join(root, 'MusicBridge/worker.cjs'), t);
});

if (fs.existsSync(path.join(root, 'output/bridge-build/MusicBridge/worker.cjs'))) {
    test('bundled worker dispatches built-in netease without node_modules', async (t) => {
        await runWorkerChecks(path.join(root, 'output/bridge-build/MusicBridge/worker.cjs'), t);
    });
}

test('dispatch handles netease SMS login validation and Set-Cookie forwarding', async (t) => {
    const { dispatch } = await import('../MusicBridge/client/dispatch.mjs');
    const originalFetch = global.fetch;
    t.after(() => {
        global.fetch = originalFetch;
    });

    const badSms = await dispatch({ route: '/native/netease/loginSms', params: { args: ['abc'] } });
    assert.equal(badSms.body.code, 400);

    const badSubmit = await dispatch({
        route: '/native/netease/loginSubmit',
        params: { args: ['13800000000', 'bad'] },
    });
    assert.equal(badSubmit.body.code, 400);

    global.fetch = async (url) => {
        assert.equal(url.startsWith('https://music.163.com/weapi/'), true);
        if (url.endsWith('/sms/captcha/sent')) {
            return new Response(JSON.stringify({ code: 200, data: true }), { status: 200 });
        }
        return new Response(JSON.stringify({ code: 200 }), {
            status: 200,
            headers: {
                'set-cookie': 'MUSIC_U=sms-cookie-fixture; Path=/; HttpOnly',
            },
        });
    };

    const smsOk = await dispatch({
        route: '/native/netease/loginSms',
        params: { args: ['13800000000'] },
    });
    assert.equal(smsOk.body.code, 200);
    assert.equal(smsOk.body.value, true);

    const loginOk = await dispatch({
        route: '/native/netease/loginSubmit',
        params: { args: ['13800000000', '123456'] },
    });
    assert.equal(loginOk.body.code, 200);
    assert.equal(
        loginOk.cookies.some((line) => line.startsWith('MUSIC_U=sms-cookie-fixture')),
        true,
    );
});

test('netease loginPoll posts to client/login and maps QR status codes', async (t) => {
    const { NeteaseAPI } = await import('../MusicBridge/client/netease.mjs');
    const originalFetch = global.fetch;
    t.after(() => {
        global.fetch = originalFetch;
    });

    const calls = [];
    const accepted = [];
    const replies = [
        { code: 801, message: '等待扫码' },
        { code: 802, message: '二维码已被扫描' },
        { code: 803, message: '登录成功' },
    ];
    global.fetch = async (url, init) => {
        calls.push({ url: String(url), method: init.method, body: String(init.body) });
        const reply = replies.shift();
        return new Response(JSON.stringify(reply), {
            status: 200,
            headers: {
                'content-type': 'application/json',
                ...(reply.code === 803
                    ? { 'set-cookie': 'MUSIC_U=qr-cookie-fixture; Path=/; HttpOnly' }
                    : {}),
            },
        });
    };

    const api = new NeteaseAPI({
        host: {
            cookies: () => ({}),
            acceptCookies: (value) => accepted.push(value),
        },
    });

    const waiting = await api.loginPoll('qr-key');
    const scanned = await api.loginPoll('qr-key');
    const confirmed = await api.loginPoll('qr-key');

    assert.equal(waiting.status, 'waiting');
    assert.equal(waiting.code, 801);
    assert.equal(scanned.status, 'scanned');
    assert.equal(scanned.code, 802);
    assert.equal(confirmed.status, 'confirmed');
    assert.equal(confirmed.code, 803);
    assert.equal(calls.length, 3);
    for (const call of calls) {
        assert.equal(call.url, 'https://music.163.com/weapi/login/qrcode/client/login');
        assert.equal(call.method, 'POST');
        assert.equal(call.body.includes('params='), true);
        assert.equal(call.body.includes('encSecKey='), true);
    }
    assert.equal(accepted.length, 1);
    assert.equal(accepted[0].includes('MUSIC_U=qr-cookie-fixture'), true);

    global.fetch = async () =>
        new Response(JSON.stringify({ code: 800, message: '二维码不存在或已过期' }), {
            status: 200,
            headers: { 'content-type': 'application/json' },
        });
    const expired = await api.loginPoll('qr-key');
    assert.equal(expired.status, 'expired');
    assert.equal(expired.code, 800);

    global.fetch = async () =>
        new Response(JSON.stringify({ code: 404, message: '接口未找到！' }), {
            status: 200,
            headers: { 'content-type': 'application/json' },
        });
    const unknown = await api.loginPoll('qr-key');
    assert.equal(unknown.status, 'unknown');
    assert.equal(unknown.code, 404);
});

test('netease timed lyrics keep plainText for Qt host validation', () => {
    const { toLyricsDocument } = require('../MusicBridge/client/lyrics-parser.cjs');
    const document = toLyricsDocument(
        { lrc: { lyric: '[00:00.00]第一句\n[00:01.50]第二句\n[00:03.00]第三句' } },
        { title: '测试曲目', artist: '测试歌手' },
    );
    assert.equal(document.timing, 'line');
    assert.equal(document.lines.length, 3);
    assert.equal(Object.prototype.hasOwnProperty.call(document, 'plainText'), true);
    assert.equal(document.plainText, '');
});
