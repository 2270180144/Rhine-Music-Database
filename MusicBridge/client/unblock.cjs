'use strict';

const { SOURCE_ORDER } = require('./unblock-modules.cjs');
const descriptor = require('../plugins/descriptors/netease.json');

let matchModule = null;
let selectModule = null;

function ensureUnblockLoaded() {
    if (!matchModule) {
        process.env.LOG_LEVEL = 'silent';
        process.env.JSON_LOG = 'true';
        delete process.env.LOG_FILE;
        matchModule = require('@unblockneteasemusic/server');
        selectModule = require('@unblockneteasemusic/server/src/provider/select');
    }
    return { match: matchModule, select: selectModule };
}

function inferFormat(url, bitrate) {
    const clean = String(url || '')
        .split('?')[0]
        .toLowerCase();
    for (const ext of ['flac', 'mp3', 'm4a', 'aac', 'ogg', 'opus', 'wav']) {
        if (clean.endsWith('.' + ext)) {
            return ext;
        }
    }
    if (typeof bitrate === 'number' && bitrate >= 500000) {
        return 'flac';
    }
    return 'mp3';
}

function inferTier(format, bitrate) {
    if (format === 'flac' || (typeof bitrate === 'number' && bitrate >= 700000)) {
        return 'lossless';
    }
    if (typeof bitrate === 'number' && bitrate >= 256000) {
        return 'hq';
    }
    return 'standard';
}

function isAllowedHost(urlString, allowedPatterns) {
    if (!allowedPatterns || !allowedPatterns.length) {
        return true;
    }
    let host;
    try {
        host = new URL(urlString).hostname.toLowerCase();
    } catch {
        return false;
    }
    return allowedPatterns.some((pattern) => {
        const normalized = String(pattern || '').toLowerCase();
        return normalized === host || (normalized.startsWith('*.') && host.endsWith(normalized.slice(1)));
    });
}

function buildSongData(trackId, track) {
    if (!track || typeof track !== 'object' || !track.title) {
        return undefined;
    }
    const artists = Array.isArray(track.artists)
        ? track.artists
              .map((artist) => ({ id: artist.id || '', name: artist.name || '' }))
              .filter((a) => a.name)
        : [];
    if (!artists.length && track.artist) {
        for (const name of String(track.artist).split(/\s*\/\s*/)) {
            if (name.trim()) {
                artists.push({ id: '', name: name.trim() });
            }
        }
    }
    return {
        id: Number(trackId) || trackId,
        name: String(track.title),
        ...(typeof track.duration === 'number' && track.duration > 0 ? { duration: track.duration } : {}),
        album: {
            id: track.albumID || '',
            name: track.album || '',
        },
        artists,
    };
}

/**
 * 使用内置的 @unblockneteasemusic/server 匹配可用替代音源，并映射为 Rhine PlaybackSource。
 */
async function resolveAlternativeSource(
    trackId,
    track,
    qualityId,
    mediaPolicy = descriptor.media,
    options = {},
) {
    const loaded = options.match
        ? { match: options.match, select: options.select || { ENABLE_FLAC: false } }
        : ensureUnblockLoaded();
    const { match, select } = loaded;
    const wantFlac = ['auto', 'lossless', 'hires', 'master', 'original'].includes(qualityId);
    select.ENABLE_FLAC = wantFlac;

    const sources = Array.isArray(options.sources) && options.sources.length ? options.sources : SOURCE_ORDER;
    const songData = buildSongData(trackId, track);
    const timeoutMs = Number(options.timeoutMs) > 0 ? Number(options.timeoutMs) : 12000;

    let timer;
    const matched = await Promise.race([
        match(Number(trackId) || String(trackId), sources, songData),
        new Promise((_, reject) => {
            timer = setTimeout(() => reject(new Error('替代音源匹配超时')), timeoutMs);
        }),
    ]).finally(() => {
        if (timer) {
            clearTimeout(timer);
        }
    });

    if (!matched || typeof matched.url !== 'string' || !/^https?:\/\//i.test(matched.url)) {
        return null;
    }

    const effectivePolicy = mediaPolicy || descriptor.media || {};
    const allowHttp = Boolean(effectivePolicy.allowHttp || effectivePolicy.schemePolicy === 'http-or-https');
    if (matched.url.startsWith('http://') && !allowHttp) {
        return null;
    }

    const allowedHosts = [...(effectivePolicy.hosts || []), ...(effectivePolicy.alternativeHosts || [])];
    if (!isAllowedHost(matched.url, allowedHosts)) {
        return null;
    }

    const bitrate =
        typeof matched.br === 'number' && Number.isFinite(matched.br) && matched.br > 0
            ? Math.round(matched.br)
            : undefined;
    const format = inferFormat(matched.url, bitrate);
    const tier = inferTier(format, bitrate);
    const sourceTag = String(matched.source || 'unblock').slice(0, 24);

    return {
        url: matched.url,
        tier,
        ...(format ? { format } : {}),
        ...(bitrate ? { bitrate } : {}),
        providerTier: `unblock-${sourceTag}`,
        qualityId: tier,
        trial: false,
    };
}

module.exports = {
    descriptor,
    ensureUnblockLoaded,
    inferFormat,
    inferTier,
    isAllowedHost,
    resolveAlternativeSource,
};
