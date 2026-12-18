import crypto from './netease-crypto.cjs';
import lyricsParser from './lyrics-parser.cjs';
import unblock from './unblock.cjs';

const { weapi, eapi } = crypto;
const { toLyricsDocument } = lyricsParser;
const { descriptor, resolveAlternativeSource } = unblock;

const ORIGIN = 'https://music.163.com';
const INTERFACE_ORIGIN = 'https://interface.music.163.com';
const USER_AGENT =
    'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/121.0.0.0 Safari/537.36';
const REQUEST_TIMEOUT_MS = 15000;

function makeError(code, message, extra = {}) {
    const error = new Error(message);
    error.code = code;
    Object.assign(error, extra);
    return error;
}

function upgradeHttps(url) {
    const value = typeof url === 'string' ? url.trim() : '';
    if (!value) {
        return '';
    }
    return value.replace(/^http:\/\/([a-z0-9.-]*music\.126\.net\/)/i, 'https://$1');
}

function formatDate(timestamp) {
    if (typeof timestamp !== 'number' || !Number.isFinite(timestamp) || timestamp <= 0) {
        return '';
    }
    const date = new Date(timestamp);
    if (Number.isNaN(date.getTime())) {
        return '';
    }
    const yyyy = date.getUTCFullYear();
    const mm = String(date.getUTCMonth() + 1).padStart(2, '0');
    const dd = String(date.getUTCDate()).padStart(2, '0');
    return `${yyyy}-${mm}-${dd}`;
}

function upstreamStatusCode(code, requireAuth) {
    if (requireAuth && (code === 301 || code === 302)) {
        return 401;
    }
    if (code >= 400 && code < 600) {
        return code;
    }
    return 502;
}

function qrLoginStatus(code) {
    if (code === 803) {
        return 'confirmed';
    }
    if (code === 802) {
        return 'scanned';
    }
    if (code === 801) {
        return 'waiting';
    }
    if (code === 800) {
        return 'expired';
    }
    // 未知状态不按过期处理，避免接口异常被误报为「二维码已过期」。
    return 'unknown';
}

function normalizeArtists(rawList) {
    if (!Array.isArray(rawList)) {
        return [];
    }
    const result = [];
    for (const item of rawList) {
        if (!item || typeof item !== 'object') {
            continue;
        }
        const name = String(item.name || '').trim();
        if (!name) {
            continue;
        }
        result.push({
            id: item.id !== undefined && item.id !== null ? String(item.id) : '',
            name: name.slice(0, 240),
        });
        if (result.length >= 64) {
            break;
        }
    }
    return result;
}

function normalizeTrack(raw) {
    const id = String(raw?.id ?? '');
    const artists = normalizeArtists(raw?.ar || raw?.artists);
    const artist = artists
        .map((item) => item.name)
        .join(' / ')
        .slice(0, 500);
    const albumObj = raw?.al || raw?.album || {};
    const cover = upgradeHttps(albumObj.picUrl || raw?.picUrl || '');
    const duration = Number(raw?.dt ?? raw?.duration ?? 0);
    return {
        provider: 'netease',
        kind: 'song',
        id,
        key: `netease:song:${id}`,
        title:
            String(raw?.name || '未知曲目')
                .trim()
                .slice(0, 500) || '未知曲目',
        artist,
        artists,
        ...(albumObj.id !== undefined && albumObj.id !== null ? { albumID: String(albumObj.id) } : {}),
        ...(albumObj.name ? { album: String(albumObj.name).slice(0, 500) } : {}),
        ...(cover ? { cover } : {}),
        ...(Number.isFinite(duration) && duration >= 0 ? { duration: Math.round(duration) } : {}),
        ...(raw?.mv ? { mvID: String(raw.mv) } : {}),
        ...(typeof raw?.publishTime === 'number' && raw.publishTime > 0
            ? { date: formatDate(raw.publishTime) }
            : {}),
    };
}

function normalizeAlbum(raw) {
    const id = String(raw?.id ?? '');
    const artists = normalizeArtists(raw?.artists || (raw?.artist ? [raw.artist] : []));
    const artist = artists
        .map((item) => item.name)
        .join(' / ')
        .slice(0, 500);
    const cover = upgradeHttps(raw?.picUrl || raw?.blurPicUrl || '');
    return {
        provider: 'netease',
        kind: 'album',
        id,
        key: `netease:album:${id}`,
        title:
            String(raw?.name || '未知专辑')
                .trim()
                .slice(0, 500) || '未知专辑',
        artist,
        artists,
        ...(cover ? { cover } : {}),
        ...(raw?.description ? { description: String(raw.description).slice(0, 20000) } : {}),
        ...(typeof raw?.size === 'number' && raw.size >= 0 ? { trackCount: raw.size } : {}),
        ...(typeof raw?.publishTime === 'number' && raw.publishTime > 0
            ? { date: formatDate(raw.publishTime) }
            : {}),
    };
}

function normalizeArtist(raw) {
    const id = String(raw?.id ?? '');
    const name =
        String(raw?.name || '未知歌手')
            .trim()
            .slice(0, 240) || '未知歌手';
    const cover = upgradeHttps(raw?.picUrl || raw?.img1v1Url || '');
    return {
        provider: 'netease',
        kind: 'artist',
        id,
        key: `netease:artist:${id}`,
        title: name,
        artist: name,
        artists: [{ id, name }],
        ...(cover ? { cover } : {}),
        ...(raw?.briefDesc ? { description: String(raw.briefDesc).slice(0, 20000) } : {}),
        ...(typeof raw?.musicSize === 'number' && raw.musicSize >= 0 ? { trackCount: raw.musicSize } : {}),
    };
}

function normalizePlaylist(raw) {
    const id = String(raw?.id ?? '');
    const creator = raw?.creator || {};
    const creatorName = String(creator.nickname || raw?.creatorName || '').trim();
    const creatorID = creator.userId !== undefined && creator.userId !== null ? String(creator.userId) : '';
    const artists = creatorName ? [{ id: creatorID, name: creatorName.slice(0, 240) }] : [];
    const cover = upgradeHttps(raw?.coverImgUrl || raw?.picUrl || '');
    return {
        provider: 'netease',
        kind: 'playlist',
        id,
        key: `netease:playlist:${id}`,
        title:
            String(raw?.name || '未知歌单')
                .trim()
                .slice(0, 500) || '未知歌单',
        artist: creatorName.slice(0, 500),
        artists,
        ...(creatorID ? { creatorID } : {}),
        ...(cover ? { cover } : {}),
        ...(raw?.description ? { description: String(raw.description).slice(0, 20000) } : {}),
        ...(typeof raw?.trackCount === 'number' && raw.trackCount >= 0 ? { trackCount: raw.trackCount } : {}),
        ...(typeof raw?.playCount === 'number' && raw.playCount >= 0
            ? { playCount: Math.round(raw.playCount) }
            : {}),
        ...(raw?.specialType === 5 ? { isDefault: true, special: true } : {}),
        ...(typeof raw?.createTime === 'number' && raw.createTime > 0
            ? { date: formatDate(raw.createTime) }
            : {}),
    };
}

function qualityToLevel(qualityId) {
    switch (String(qualityId || 'lossless')) {
        case 'standard':
            return 'standard';
        case 'hq':
        case 'exhigh':
            return 'exhigh';
        case 'hires':
            return 'hires';
        case 'master':
        case 'jymaster':
            return 'jymaster';
        case 'lossless':
        case 'sq':
        default:
            return 'lossless';
    }
}

function levelToTier(level, bitrate) {
    switch (String(level || '')) {
        case 'jymaster':
            return 'master';
        case 'hires':
            return 'hires';
        case 'lossless':
        case 'sq':
            return 'lossless';
        case 'exhigh':
        case 'hq':
            return 'hq';
        case 'standard':
            return 'standard';
        default:
            if (typeof bitrate === 'number' && bitrate >= 700000) {
                return 'lossless';
            }
            if (typeof bitrate === 'number' && bitrate >= 256000) {
                return 'hq';
            }
            return 'standard';
    }
}

function mapComment(raw) {
    const user = raw?.user || {};
    const beReplied = Array.isArray(raw?.beReplied) ? raw.beReplied[0] : null;
    const avatarUrl = upgradeHttps(user.avatarUrl || '');
    return {
        id: String(raw?.commentId ?? ''),
        content: String(raw?.content || '').slice(0, 4000) || ' ',
        nickname:
            String(user.nickname || '网易云用户')
                .trim()
                .slice(0, 240) || '网易云用户',
        ...(user.userId !== undefined && user.userId !== null ? { userId: String(user.userId) } : {}),
        ...(avatarUrl ? { avatarUrl } : {}),
        ...(typeof raw?.time === 'number' && raw.time >= 0 ? { time: raw.time } : {}),
        ...(typeof raw?.likedCount === 'number' && raw.likedCount >= 0 ? { likedCount: raw.likedCount } : {}),
        ...(raw?.ipLocation?.location ? { location: String(raw.ipLocation.location).slice(0, 120) } : {}),
        ...(beReplied?.user?.nickname ? { replyTo: String(beReplied.user.nickname).slice(0, 240) } : {}),
    };
}

/**
 * 内置网易云音乐与 UnblockNeteaseMusic 适配层（非外部插件）。
 */
export class NeteaseAPI {
    constructor(base) {
        this.host = base.host;
        this.descriptor = descriptor;
    }

    async capabilities() {
        return this.descriptor.capabilities || {};
    }

    cookieHeader(extra = {}) {
        const merged = {
            os: 'pc',
            appver: '8.10.90',
            channel: 'netease',
            ...(this.host.cookies?.() || {}),
            ...extra,
        };
        return Object.entries(merged)
            .filter(([, value]) => value !== undefined && value !== null && value !== '')
            .map(([key, value]) => `${key}=${value}`)
            .join('; ');
    }

    captureCookies(response) {
        let lines = [];
        if (typeof response.headers?.getSetCookie === 'function') {
            lines = response.headers.getSetCookie();
        } else {
            const raw = response.headers?.get?.('set-cookie');
            if (raw) {
                lines = [raw];
            }
        }
        if (lines.length && typeof this.host.acceptCookies === 'function') {
            this.host.acceptCookies(JSON.stringify(lines));
        }
    }

    async fetchJson(url, { method = 'POST', body = undefined, headers = {}, requireAuth = false } = {}) {
        const controller = new AbortController();
        const timer = setTimeout(() => controller.abort(), REQUEST_TIMEOUT_MS);
        try {
            const response = await fetch(url, {
                method,
                headers: {
                    'User-Agent': USER_AGENT,
                    Referer: `${ORIGIN}/`,
                    Origin: ORIGIN,
                    Cookie: this.cookieHeader(),
                    ...headers,
                },
                ...(body !== undefined ? { body } : {}),
                signal: controller.signal,
            });
            this.captureCookies(response);
            if (!response.ok) {
                throw makeError(response.status, `网易云接口请求失败（HTTP ${response.status}）`, {
                    upstreamHttpStatus: response.status,
                    retryable: response.status >= 500 || response.status === 429,
                });
            }
            const json = await response.json();
            if (json && typeof json.code === 'number' && json.code !== 200) {
                const expired = requireAuth && (json.code === 301 || json.code === 302);
                throw makeError(
                    upstreamStatusCode(json.code, requireAuth),
                    json.message || json.msg || '网易云接口返回异常',
                    {
                        upstreamCode: json.code,
                        ...(expired ? { authExpired: true } : {}),
                        retryable: json.code === -460 || json.code === 500 || json.code === 503,
                    },
                );
            }
            return json;
        } catch (error) {
            if (error?.name === 'AbortError') {
                throw makeError(504, '网易云接口请求超时', { retryable: true });
            }
            throw error;
        } finally {
            clearTimeout(timer);
        }
    }

    async weapiPost(path, payload, options = {}) {
        const encrypted = weapi(payload);
        const body = new URLSearchParams(encrypted).toString();
        return this.fetchJson(`${ORIGIN}${path}`, {
            method: 'POST',
            body,
            headers: {
                'Content-Type': 'application/x-www-form-urlencoded',
            },
            ...options,
        });
    }

    async eapiPost(urlPath, payload, options = {}) {
        const encrypted = eapi(urlPath, payload);
        const body = new URLSearchParams(encrypted).toString();
        return this.fetchJson(`${INTERFACE_ORIGIN}${urlPath.replace(/^\/api\//, '/eapi/')}`, {
            method: 'POST',
            body,
            headers: {
                'Content-Type': 'application/x-www-form-urlencoded',
            },
            ...options,
        });
    }

    async apiPost(path, payload, options = {}) {
        const body = new URLSearchParams(
            Object.entries(payload || {}).map(([k, v]) => [k, typeof v === 'string' ? v : JSON.stringify(v)]),
        ).toString();
        return this.fetchJson(`${ORIGIN}${path}`, {
            method: 'POST',
            body,
            headers: {
                'Content-Type': 'application/x-www-form-urlencoded',
            },
            ...options,
        });
    }

    async search(text, kind = 'song', offset = 0) {
        const query = String(text || '').trim();
        if (!query) {
            return { items: [], rawCount: 0, total: 0, more: false };
        }
        const typeMap = { song: 1, album: 10, artist: 100, playlist: 1000 };
        const type = typeMap[kind] || 1;
        const limit = 30;
        const start = Math.max(0, Number(offset) || 0);
        const payload = {
            s: query,
            type,
            limit,
            offset: start,
            total: true,
        };
        let response;
        try {
            response = await this.eapiPost('/api/cloudsearch/pc', payload);
        } catch {
            response = await this.apiPost('/api/cloudsearch/pc', payload);
        }
        const result = response.result || {};
        let items = [];
        let total = 0;
        if (type === 1) {
            const raw = result.songs || [];
            items = raw.map(normalizeTrack);
            total = Math.max(0, Number(result.songCount ?? items.length) || 0);
        } else if (type === 10) {
            const raw = result.albums || [];
            items = raw.map(normalizeAlbum);
            total = Math.max(0, Number(result.albumCount ?? items.length) || 0);
        } else if (type === 100) {
            const raw = result.artists || [];
            items = raw.map(normalizeArtist);
            total = Math.max(0, Number(result.artistCount ?? items.length) || 0);
        } else if (type === 1000) {
            const raw = result.playlists || [];
            items = raw.map(normalizePlaylist);
            total = Math.max(0, Number(result.playlistCount ?? items.length) || 0);
        }
        const rawCount = items.length;
        return {
            items,
            rawCount,
            total,
            more: rawCount > 0 && start + rawCount < total,
        };
    }

    async suggest(text) {
        const query = String(text || '').trim();
        if (!query) {
            return [];
        }
        const response = await this.weapiPost('/weapi/search/suggest/keyword', { s: query });
        const matches = response.result?.allMatch || [];
        return matches
            .map((item) => String(item?.keyword || '').trim())
            .filter(Boolean)
            .slice(0, 10);
    }

    async resolveLink(text) {
        let input = String(text || '').trim();
        if (!input) {
            return null;
        }
        if (/https?:\/\/163cn\.tv\//i.test(input)) {
            try {
                const response = await fetch(input, { method: 'GET', redirect: 'follow' });
                if (response.url) {
                    input = response.url;
                }
            } catch {
                return null;
            }
        }
        const normalized = input.replace('/#/', '/');
        const match = /music\.163\.com\/(?:m\/)?(song|album|artist|playlist)(?:\/|\?id=)(\d+)/i.exec(
            normalized,
        );
        if (!match) {
            return null;
        }
        return {
            provider: 'netease',
            kind: match[1].toLowerCase(),
            id: match[2],
        };
    }

    async songs(ids) {
        const list = (Array.isArray(ids) ? ids : []).map((id) => String(id).trim()).filter(Boolean);
        if (!list.length) {
            return [];
        }
        const tracks = [];
        for (let i = 0; i < list.length; i += 200) {
            const slice = list.slice(i, i + 200);
            const response = await this.weapiPost('/weapi/v3/song/detail', {
                c: JSON.stringify(slice.map((id) => ({ id: Number(id) }))),
            });
            for (const song of response.songs || []) {
                tracks.push(normalizeTrack(song));
            }
        }
        return tracks;
    }

    async detail(ref) {
        const kind = ref?.kind || 'song';
        const id = String(ref?.id || '').trim();
        if (!id) {
            throw makeError(400, '缺少条目 ID');
        }
        if (kind === 'song') {
            const items = await this.songs([id]);
            if (!items.length) {
                throw makeError(404, '未找到歌曲详情');
            }
            return [items[0], [], []];
        }
        if (kind === 'album') {
            const response = await this.weapiPost(`/weapi/v1/album/${id}`, {});
            const album = normalizeAlbum(response.album || { id, name: '未知专辑' });
            const tracks = (response.songs || []).map(normalizeTrack);
            return [album, tracks, tracks.map((t) => t.id)];
        }
        if (kind === 'artist') {
            const response = await this.weapiPost(`/weapi/v1/artist/${id}`, {});
            const artist = normalizeArtist(response.artist || { id, name: '未知歌手' });
            const tracks = (response.hotSongs || []).map(normalizeTrack);
            return [artist, tracks, tracks.map((t) => t.id)];
        }
        if (kind === 'playlist') {
            const limit = Math.min(1000, Math.max(1, Number(ref?.archiveTrackLimit) || 1000));
            const response = await this.weapiPost('/weapi/v6/playlist/detail', {
                id,
                n: limit,
                s: 8,
            });
            const rawPlaylist = response.playlist || {};
            const playlist = normalizePlaylist(rawPlaylist);
            const allIds = (rawPlaylist.trackIds || []).map((entry) => String(entry.id));
            let tracks = (rawPlaylist.tracks || []).map(normalizeTrack);
            if (tracks.length < Math.min(limit, allIds.length)) {
                const missingIds = allIds.slice(0, limit);
                tracks = await this.songs(missingIds);
            }
            return [playlist, tracks, allIds.length ? allIds : tracks.map((t) => t.id)];
        }
        throw makeError(400, `不支持的详情类型: ${kind}`);
    }

    async artistAlbums(id, offset = 0) {
        const start = Math.max(0, Number(offset) || 0);
        const response = await this.weapiPost(`/weapi/artist/albums/${id}`, {
            offset: start,
            limit: 30,
            total: true,
        });
        const items = (response.hotAlbums || []).map(normalizeAlbum);
        return {
            items,
            rawCount: items.length,
            more: Boolean(response.more) && items.length > 0,
        };
    }

    async trackPage(ref, offset = 0) {
        const artistId = String(ref?.id || '').trim();
        const start = Math.max(0, Number(offset) || 0);
        const response = await this.weapiPost('/weapi/v1/artist/songs', {
            id: artistId,
            private_cloud: 'true',
            work_type: 1,
            order: 'hot',
            offset: start,
            limit: 50,
        });
        const rawSongs = response.songs || [];
        const ids = rawSongs.map((item) => String(item.id));
        const items = ids.length ? await this.songs(ids) : [];
        const total = Math.max(0, Number(response.total ?? start + rawSongs.length) || 0);
        return {
            items,
            rawCount: rawSongs.length,
            total,
            more: Boolean(response.more) && rawSongs.length > 0,
        };
    }

    async fetchOfficialPlayback(trackId, level) {
        const response = await this.eapiPost('/api/song/enhance/player/url/v1', {
            ids: JSON.stringify([Number(trackId)]),
            level,
            encodeType: 'flac',
        });
        return response?.data?.[0] || null;
    }

    async playback(track, qualityId = 'lossless', alternative = true) {
        const trackId = String(track?.id || track || '').trim();
        if (!trackId) {
            throw makeError(400, '缺少歌曲 ID');
        }
        const level = qualityToLevel(qualityId);
        let officialItem = null;
        try {
            officialItem = await this.fetchOfficialPlayback(trackId, level);
        } catch {
            officialItem = null;
        }

        const officialUrl = typeof officialItem?.url === 'string' ? officialItem.url.trim() : '';
        const trackDuration = Number(track?.duration || 0);
        const isTrial = Boolean(
            officialItem?.freeTrialInfo ||
            (officialItem?.fee === 1 && !officialItem?.payed) ||
            (trackDuration > 45000 &&
                officialItem?.time > 0 &&
                officialItem.time <= 45000 &&
                officialItem.time < trackDuration * 0.6),
        );
        const officialUsable = Boolean(officialUrl && officialItem?.code === 200 && !isTrial);

        if (officialUsable) {
            const tier = levelToTier(officialItem.level || level, officialItem.br);
            return {
                url: officialUrl,
                tier,
                ...(officialItem.type ? { format: String(officialItem.type).toLowerCase() } : {}),
                ...(typeof officialItem.br === 'number' && officialItem.br > 0
                    ? { bitrate: Math.round(officialItem.br) }
                    : {}),
                providerTier: String(officialItem.level || level),
                qualityId: tier,
                trial: false,
            };
        }

        if (alternative) {
            let targetTrack = track;
            if (!targetTrack || typeof targetTrack !== 'object' || !targetTrack.title) {
                const resolved = await this.songs([trackId]).catch(() => []);
                if (resolved.length) {
                    targetTrack = resolved[0];
                }
            }
            let unblocked = null;
            try {
                unblocked = await resolveAlternativeSource(
                    trackId,
                    targetTrack,
                    qualityId,
                    this.descriptor.media,
                );
            } catch {
                unblocked = null;
            }
            this.host.diagnostics?.record?.({
                unblockAttempted: true,
                unblockMatched: Boolean(unblocked),
            });
            if (unblocked) {
                return unblocked;
            }
        }

        if (officialUrl && officialItem?.code === 200) {
            const tier = levelToTier(officialItem.level || level, officialItem.br);
            return {
                url: officialUrl,
                tier,
                ...(officialItem.type ? { format: String(officialItem.type).toLowerCase() } : {}),
                ...(typeof officialItem.br === 'number' && officialItem.br > 0
                    ? { bitrate: Math.round(officialItem.br) }
                    : {}),
                providerTier: String(officialItem.level || level),
                qualityId: tier,
                trial: true,
            };
        }

        throw makeError(
            404,
            alternative
                ? '官方及 UnblockNeteaseMusic 替代音源均未匹配到可播放地址'
                : '此歌曲暂无可用音源，可在设置中开启「替代音源」或登录后重试',
        );
    }

    async preview(track, qualityId = 'standard') {
        const trackId = String(track?.id || track || '').trim();
        if (!trackId) {
            throw makeError(400, '缺少歌曲 ID');
        }
        const officialItem = await this.fetchOfficialPlayback(trackId, qualityToLevel(qualityId));
        if (!officialItem?.url) {
            throw makeError(404, '暂无试听片段');
        }
        return {
            url: officialItem.url,
            tier: 'standard',
            ...(officialItem.type ? { format: String(officialItem.type).toLowerCase() } : {}),
            ...(typeof officialItem.br === 'number' && officialItem.br > 0
                ? { bitrate: Math.round(officialItem.br) }
                : {}),
            trial: true,
        };
    }

    async lyrics(track) {
        const trackId = String(track?.id || track || '').trim();
        if (!trackId) {
            return null;
        }
        const response = await this.apiPost('/api/song/lyric', {
            id: trackId,
            lv: -1,
            tv: -1,
            rv: -1,
            kv: -1,
        });
        return toLyricsDocument(response, { title: track?.title, artist: track?.artist });
    }

    async comments(track, id, sort = 'hot', page = 0) {
        const targetId = String(id || track?.id || '').trim();
        if (!targetId) {
            throw makeError(400, '缺少评论目标 ID');
        }
        const pageIndex = Math.max(0, Number(page) || 0);
        const offset = pageIndex * 20;
        if (sort === 'hot') {
            const hotResp = await this.apiPost(`/api/v1/resource/hotcomments/R_SO_4_${targetId}`, {
                limit: 20,
                offset,
            });
            const rawHot = hotResp.hotComments || [];
            if (rawHot.length > 0 || pageIndex > 0) {
                return {
                    comments: rawHot.filter((item) => item?.commentId).map(mapComment),
                    totalCount: Math.max(0, Number(hotResp.total ?? rawHot.length) || 0),
                    hasMore: Boolean(hotResp.hasMore),
                    cursor: String(offset + rawHot.length),
                };
            }
        }
        const response = await this.apiPost(`/api/v1/resource/comments/R_SO_4_${targetId}`, {
            limit: 20,
            offset,
        });
        const rawComments =
            sort === 'hot' &&
            pageIndex === 0 &&
            Array.isArray(response.hotComments) &&
            response.hotComments.length
                ? response.hotComments
                : response.comments || [];
        return {
            comments: rawComments.filter((item) => item?.commentId).map(mapComment),
            totalCount: Math.max(0, Number(response.total ?? rawComments.length) || 0),
            hasMore: Boolean(response.more),
            cursor: String(offset + rawComments.length),
        };
    }

    async commentReplies(track, id, parentCommentId, cursor = '-1', limit = 20) {
        const targetId = String(id || track?.id || '').trim();
        const response = await this.weapiPost('/weapi/comment/resource/comments/floor/get', {
            parentCommentId,
            threadId: `R_SO_4_${targetId}`,
            time: cursor || '-1',
            limit: Math.min(50, Math.max(1, Number(limit) || 20)),
        });
        const data = response.data || {};
        return {
            comments: (data.comments || []).map(mapComment),
            hasMore: Boolean(data.hasMore),
            ...(data.time !== undefined && data.time !== null ? { time: String(data.time) } : {}),
        };
    }

    async account() {
        const cookies = this.host.cookies?.() || {};
        if (!cookies.MUSIC_U) {
            return null;
        }
        const response = await this.weapiPost('/weapi/nuser/account/get', {}, { requireAuth: true });
        const profile = response.profile;
        if (!profile || !profile.userId) {
            return null;
        }
        return {
            uid: String(profile.userId),
            nickname: String(profile.nickname || '网易云用户').slice(0, 200),
        };
    }

    async loginBegin() {
        const response = await this.weapiPost('/weapi/login/qrcode/unikey', { type: 1 });
        const key = String(response.unikey || '');
        if (!key) {
            throw makeError(502, '无法获取二维码凭证');
        }
        return {
            token: key,
            qrText: `${ORIGIN}/login?codekey=${encodeURIComponent(key)}`,
            pollIntervalMs: 2000,
        };
    }

    async loginPoll(token) {
        // 网易云扫码状态接口为 /weapi/login/qrcode/client/login（不是 client/check）。
        // 正确接口返回 800=过期、801=等待扫码、802=已扫码、803=登录成功。
        const response = await this.fetchJson(`${ORIGIN}/weapi/login/qrcode/client/login`, {
            method: 'POST',
            body: new URLSearchParams(weapi({ key: token, type: 1 })).toString(),
            headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        }).catch((error) => {
            if (error?.upstreamCode) {
                return { code: error.upstreamCode, message: error.message };
            }
            throw error;
        });
        const code = Number(response.code) || 0;
        return {
            code,
            status: qrLoginStatus(code),
            ...(response.message ? { message: String(response.message) } : {}),
        };
    }

    async loginSms(phone) {
        const normalizedPhone = String(phone || '').trim();
        if (!/^\d{6,15}$/.test(normalizedPhone)) {
            throw makeError(400, '请输入有效的手机号码');
        }
        await this.weapiPost('/weapi/sms/captcha/sent', {
            cellphone: normalizedPhone,
            ctcode: 86,
        });
        return true;
    }

    async loginSubmit(phone, captcha) {
        const normalizedPhone = String(phone || '').trim();
        const normalizedCaptcha = String(captcha || '').trim();
        if (!/^\d{6,15}$/.test(normalizedPhone) || !/^[0-9]{4,8}$/.test(normalizedCaptcha)) {
            throw makeError(400, '请输入手机号码和短信验证码');
        }
        await this.weapiPost('/weapi/login/cellphone', {
            phone: normalizedPhone,
            countrycode: '86',
            captcha: normalizedCaptcha,
            rememberLogin: 'true',
        });
        return { ok: true };
    }

    async loginCancel() {
        return { ok: true };
    }

    async logout() {
        try {
            await this.weapiPost('/weapi/logout', {});
        } catch {
            // 本地凭据清理仍继续。
        }
        return { ok: true };
    }

    async userPlaylists(uid) {
        let userId = String(uid || '').trim();
        if (!userId) {
            const me = await this.account();
            userId = me?.uid || '';
        }
        if (!userId) {
            throw makeError(401, '请先登录', { authExpired: true });
        }
        const response = await this.weapiPost(
            '/weapi/user/playlist',
            { uid: userId, limit: 100, offset: 0, includeVideo: true },
            { requireAuth: true },
        );
        const items = (response.playlist || []).map((item) => ({
            ...normalizePlaylist(item),
            owned: String(item.creator?.userId || '') === userId,
        }));
        return { items, rawCount: items.length, more: Boolean(response.more) };
    }

    async likedIDs(uid) {
        let userId = String(uid || '').trim();
        if (!userId) {
            const me = await this.account();
            userId = me?.uid || '';
        }
        if (!userId) {
            throw makeError(401, '请先登录', { authExpired: true });
        }
        const response = await this.weapiPost('/weapi/song/like/get', { uid: userId }, { requireAuth: true });
        return (response.ids || []).map((id) => String(id));
    }

    async likedSongs(offset = 0) {
        const lists = await this.userPlaylists();
        const likedPlaylist = lists.items.find((item) => item.isDefault) || lists.items[0];
        if (!likedPlaylist) {
            return { items: [], rawCount: 0, total: 0, more: false };
        }
        const [, , ids] = await this.detail(likedPlaylist);
        const start = Math.max(0, Number(offset) || 0);
        const slice = ids.slice(start, start + 50);
        const items = slice.length ? await this.songs(slice) : [];
        return {
            items,
            rawCount: slice.length,
            total: ids.length,
            more: start + slice.length < ids.length,
        };
    }

    async likedAlbums(offset = 0) {
        const start = Math.max(0, Number(offset) || 0);
        const response = await this.weapiPost(
            '/weapi/album/sublist',
            { limit: 30, offset: start, total: true },
            { requireAuth: true },
        );
        const items = (response.data || []).map(normalizeAlbum);
        const total = Math.max(0, Number(response.count ?? items.length) || 0);
        return {
            items,
            rawCount: items.length,
            total,
            more: Boolean(response.hasMore) && items.length > 0,
        };
    }

    async likedState(ids, uid) {
        const idList = (Array.isArray(ids) ? ids : []).map((id) => String(id));
        if (!idList.length) {
            return {};
        }
        let liked = [];
        try {
            liked = await this.likedIDs(uid);
        } catch {
            const fallback = {};
            for (const id of idList) {
                fallback[id] = 'unknown';
            }
            return fallback;
        }
        const likedSet = new Set(liked);
        const state = {};
        for (const id of idList) {
            state[id] = likedSet.has(id) ? 'subscribed' : 'not-subscribed';
        }
        return state;
    }

    async discover(tab = 'playlists', offset = 0, category = '全部') {
        const start = Math.max(0, Number(offset) || 0);
        if (tab === 'daily') {
            const response = await this.weapiPost(
                '/weapi/v3/discovery/recommend/songs',
                {},
                { requireAuth: true },
            );
            const items = (response.data?.dailySongs || []).map(normalizeTrack);
            return { items, rawCount: items.length, total: items.length, more: false };
        }
        if (tab === 'charts') {
            const response = await this.weapiPost('/weapi/toplist', {});
            const items = (response.list || []).map((item) => ({ ...normalizePlaylist(item), chart: true }));
            return { items, rawCount: items.length, total: items.length, more: false };
        }
        if (tab === 'albums') {
            const response = await this.weapiPost('/weapi/album/new', {
                area: 'ALL',
                limit: 30,
                offset: start,
                total: true,
            });
            const items = (response.albums || []).map(normalizeAlbum);
            const total = Math.max(0, Number(response.total ?? items.length) || 0);
            return {
                items,
                rawCount: items.length,
                total,
                more: items.length > 0 && start + items.length < total,
            };
        }
        if (tab === 'categories') {
            const cat = String(category || '全部').trim() || '全部';
            const response = await this.weapiPost('/weapi/playlist/list', {
                cat,
                order: 'hot',
                limit: 30,
                offset: start,
                total: true,
            });
            const items = (response.playlists || []).map(normalizePlaylist);
            const total = Math.max(0, Number(response.total ?? items.length) || 0);
            return {
                items,
                rawCount: items.length,
                total,
                more: Boolean(response.more) && items.length > 0,
                category: cat,
            };
        }
        const response = await this.weapiPost('/weapi/personalized/playlist', {
            limit: 30,
            total: true,
            n: 1000,
        });
        const items = (response.result || []).map(normalizePlaylist);
        return { items, rawCount: items.length, total: items.length, more: false };
    }

    async categories() {
        const response = await this.weapiPost('/weapi/playlist/catalogue', {});
        const names = ['全部', ...(response.sub || []).map((item) => item.name).filter(Boolean)];
        const unique = [...new Set(names)].slice(0, 40);
        return unique.map((name) => ({ id: name, name }));
    }

    async mutate(route, values = {}) {
        if (route === '/like') {
            const trackId = String(values.id || '').trim();
            const like = Boolean(values.like);
            await this.weapiPost(
                '/weapi/radio/like',
                { trackId, like, alg: 'itembased', time: 25 },
                { requireAuth: true },
            );
            return {
                applied: true,
                state: like ? 'subscribed' : 'not-subscribed',
                countDelta: like ? 1 : -1,
            };
        }
        if (route === '/playlist/subscribe') {
            const id = String(values.id || '').trim();
            const subscribe = Boolean(values.subscribe);
            await this.weapiPost(
                subscribe ? '/weapi/playlist/subscribe' : '/weapi/playlist/unsubscribe',
                { id },
                { requireAuth: true },
            );
            return { applied: true, state: subscribe ? 'subscribed' : 'not-subscribed' };
        }
        if (route === '/album/subscribe') {
            const id = String(values.id || '').trim();
            const subscribe = Boolean(values.subscribe);
            await this.weapiPost(
                subscribe ? '/weapi/album/sub' : '/weapi/album/unsub',
                { id },
                { requireAuth: true },
            );
            return { applied: true, state: subscribe ? 'subscribed' : 'not-subscribed' };
        }
        if (route === '/playlist/create') {
            const name = String(values.name || '').trim();
            const response = await this.weapiPost(
                '/weapi/playlist/create',
                { name, privacy: values.privacy ? 10 : 0, type: 'NORMAL' },
                { requireAuth: true },
            );
            return {
                applied: true,
                ...(response.playlist ? { item: normalizePlaylist(response.playlist) } : {}),
            };
        }
        if (route === '/playlist/delete') {
            const id = String(values.id || '').trim();
            await this.weapiPost('/weapi/playlist/remove', { ids: `[${id}]` }, { requireAuth: true });
            return { applied: true };
        }
        if (route === '/playlist/tracks') {
            const pid = String(values.pid || '').trim();
            const tracks = Array.isArray(values.tracks) ? values.tracks : [values.tracks].filter(Boolean);
            const op = values.op === 'del' ? 'del' : 'add';
            await this.weapiPost(
                '/weapi/playlist/manipulate/tracks',
                { pid, trackIds: JSON.stringify(tracks.map(Number)), op },
                { requireAuth: true },
            );
            return { applied: true, countDelta: op === 'add' ? tracks.length : -tracks.length };
        }
        throw makeError(400, `不支持的写操作: ${route}`);
    }
}
