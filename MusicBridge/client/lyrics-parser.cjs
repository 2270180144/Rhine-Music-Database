'use strict';

const MAX_CONTENT_LENGTH = 1000000;

function cleanText(value) {
    return String(value || '')
        .replace(/&lt;/g, '<')
        .replace(/&gt;/g, '>')
        .replace(/&quot;/g, '"')
        .replace(/&apos;/g, "'")
        .replace(/&#(x[0-9a-f]+|\d+);/gi, (match, code) => {
            const point = code[0].toLowerCase() === 'x' ? parseInt(code.slice(1), 16) : Number(code);
            return point <= 0x10ffff ? String.fromCodePoint(point) : match;
        })
        .replace(/&amp;/g, '&')
        .replace(/\r\n?/g, '\n')
        .slice(0, MAX_CONTENT_LENGTH);
}

function parseTags(content) {
    const tags = {};
    for (const match of content.matchAll(/^\s*\[([a-z]+):([^\]\n]*)\]\s*$/gim)) {
        tags[match[1].toLowerCase()] ??= match[2].trim();
    }
    return tags;
}

function parseLrc(input) {
    const content = cleanText(input);
    const lines = [];
    for (const row of content.split('\n')) {
        const match = /^\s*((?:\[[-+]?\d+:\d+(?:[.:]\d+)?\])+)(.*)$/.exec(row);
        if (!match) {
            continue;
        }
        const translation = /【(.*)】$/.exec(match[2]);
        const text = match[2].replace(/【.*】$/, '').trim();
        for (const stamp of match[1].matchAll(/\[([-+]?\d+):(\d+)(?:[.:](\d+))?\]/g)) {
            const startMs = Math.max(
                0,
                Math.round(
                    (Number(stamp[1]) * 60 + Number(stamp[2])) * 1000 +
                        Number('0.' + (stamp[3] || '0')) * 1000,
                ),
            );
            lines.push({ startMs, text, ...(translation?.[1] ? { translation: translation[1] } : {}) });
        }
    }
    return lines.sort((left, right) => left.startMs - right.startMs);
}

function attachTranslation(lines, translationText) {
    const translated = parseLrc(translationText);
    if (!translated.length) {
        return;
    }
    for (const line of lines) {
        if (!line.text) {
            continue;
        }
        let closest = null;
        let distance = 700;
        for (const candidate of translated) {
            const delta = Math.abs(line.startMs - candidate.startMs);
            if (candidate.text && delta < distance) {
                closest = candidate;
                distance = delta;
            }
        }
        if (closest) {
            line.translation = closest.text;
        }
    }
}

function toLyricsDocument(raw, metadata = {}) {
    if (!raw || typeof raw !== 'object') {
        return null;
    }
    const original = cleanText(raw.lrc?.lyric || '');
    if (!original.trim()) {
        return null;
    }
    const translation = cleanText(raw.tlyric?.lyric || '');
    const romaji = cleanText(raw.romalrc?.lyric || '');
    const lines = parseLrc(original);
    attachTranslation(lines, translation);

    const tags = parseTags(original);
    const rawOffset = Number(tags.offset || 0);
    const offsetMs = Number.isFinite(rawOffset) ? Math.max(-10000, Math.min(10000, rawOffset)) : 0;

    const nonEmptyLines = lines.filter((line) => line.text);
    const timed = nonEmptyLines.length > 0 && new Set(lines.map((line) => line.startMs)).size > 1;
    const plainText = timed
        ? ''
        : original
              .replace(/^\[[a-z]+:.*\]\s*$/gim, '')
              .replace(/\[[^\]\n]+\]/g, '')
              .trim();

    if (!lines.length && !plainText) {
        return null;
    }

    const document = {
        version: 1,
        source: 'netease',
        timing: timed ? 'line' : 'none',
        offsetMs,
        lines: timed ? lines : [],
        // plainText 在 SDK 契约里是可选的，但 Qt 宿主按固定字段读取；
        // 定时歌词也始终写出（空串），与 lyrics-format.cjs 的文档形状保持一致。
        plainText,
    };

    if (romaji.trim() && timed) {
        const romaLines = parseLrc(romaji)
            .filter((line) => line.text)
            .slice(0, 5000);
        if (romaLines.length && new Set(romaLines.map((line) => line.startMs)).size > 1) {
            document.romanization = {
                line: {
                    offsetMs,
                    lines: romaLines,
                },
            };
        }
    }

    if (metadata.language) {
        document.language = String(metadata.language).slice(0, 80);
    }
    return document;
}

module.exports = {
    toLyricsDocument,
};
