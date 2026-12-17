import { SirenAPI } from './siren.mjs';
import { NeteaseAPI } from './netease.mjs';
import { safeLoginDetails } from '../plugins/sdk/failure.mjs';
import models from '../plugins/sdk/models.cjs';
import errors from '../core/errors.cjs';

const { assertValid, normalizeLyricsRomanization, normalizePluginResult } = models;
const { errorBody } = errors;

const SIREN_OPERATIONS = new Set([
    'mv',
    'mvVersions',
    'request',
    'search',
    'songs',
    'detail',
    'artistAlbums',
    'wiki',
    'account',
    'userPlaylists',
    'likedIDs',
    'likedSongs',
    'likedAlbums',
    'playback',
    'preview',
    'trackPage',
    'catalog',
    'discover',
    'categories',
    'lyrics',
    'mutate',
    'subscriptionStatus',
    'capabilities',
    'vip',
]);

const NETEASE_OPERATIONS = new Set([
    'search',
    'suggest',
    'resolveLink',
    'songs',
    'detail',
    'artistAlbums',
    'trackPage',
    'playback',
    'preview',
    'lyrics',
    'comments',
    'commentReplies',
    'account',
    'loginBegin',
    'loginPoll',
    'loginSms',
    'loginSubmit',
    'loginCancel',
    'logout',
    'userPlaylists',
    'likedIDs',
    'likedSongs',
    'likedAlbums',
    'likedState',
    'discover',
    'categories',
    'mutate',
    'capabilities',
]);

function buildBuiltinHost(message, options = {}) {
    const cookies = { ...(message.cookies || {}) };
    const env = { ...(message.env || {}) };
    const receivedCookies = [];

    function acceptCookies(values) {
        let lines;
        try {
            lines = JSON.parse(values || '[]');
        } catch {
            lines = [];
        }
        for (const line of lines) {
            receivedCookies.push(line);
            const match = String(line).match(/^\s*([^=;]+)=([^;]*)/);
            if (match) {
                cookies[match[1]] = match[2];
            }
        }
    }

    return {
        cookies: () => ({ ...cookies }),
        delay: (milliseconds, callback) => setTimeout(callback, milliseconds),
        authenticated: () => message.authenticated !== false,
        env: () => ({ ...env }),
        ...(options.resolveSystemProxy ? { resolveSystemProxy: options.resolveSystemProxy } : {}),
        acceptCookies,
        diagnostics: {
            record: (fields) => options.recordDiagnostic?.(fields),
        },
        receivedCookies: () => receivedCookies,
    };
}

function validateResult(operation, value) {
    const normalized =
        operation === 'lyrics' ? normalizeLyricsRomanization(value) : normalizePluginResult(operation, value);
    return assertValid(operation, normalized);
}

/**
 * 内置来源（塞壬 / 网易云 + UnblockNeteaseMusic）分派，不经过外部插件加载器。
 */
export async function dispatch(message, options = {}) {
    const [, prefix, provider, operation] = String(message.route).split('/');
    const args = message.params?.args;
    if (prefix !== 'native' || !Array.isArray(args)) {
        return { body: { code: 400, message: '不支持的音乐接口操作' }, cookies: [] };
    }
    const operations = provider === 'netease' ? NETEASE_OPERATIONS : SIREN_OPERATIONS;
    if ((provider !== 'siren' && provider !== 'netease') || !operations.has(operation)) {
        return { body: { code: 400, message: '不支持的音乐接口操作' }, cookies: [] };
    }
    const host = buildBuiltinHost(message, options);
    const api = provider === 'netease' ? new NeteaseAPI({ host }) : new SirenAPI({ host });
    if (operation !== 'lyrics' && typeof api[operation] !== 'function') {
        return { body: { code: 400, message: '此来源不支持该接口' }, cookies: [] };
    }
    try {
        let value = operation === 'lyrics' ? await api.lyrics(args[0]) : await api[operation](...args);
        if (provider === 'netease') {
            value = validateResult(operation, value);
        }
        return { body: { code: 200, value: value ?? null }, cookies: host.receivedCookies() };
    } catch (error) {
        if (provider === 'netease') {
            return {
                body: errorBody(error, '音乐接口请求失败'),
                cookies: host.receivedCookies(),
            };
        }
        return {
            body: {
                code: typeof error.code === 'number' ? error.code : 503,
                message: error.message || '音乐接口请求失败',
                authExpired: !!error.authExpired,
                ...safeLoginDetails(error),
            },
            cookies: [],
        };
    }
}
