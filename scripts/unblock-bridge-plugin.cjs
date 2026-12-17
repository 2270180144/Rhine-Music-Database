'use strict';

const path = require('node:path');

/**
 * 供 scripts/bundle-bridge.cjs 使用的 esbuild 插件：
 * 1. 替换 @unblockneteasemusic/server 的 pino logger，避免 worker_threads 与 stdout 污染；
 * 2. 只保留纯 JS 音源（bodian / kuwo / kugou / migu / qq / pyncmd），禁用依赖子进程/外部工具的音源，
 *    避免 dynamic require 与跨平台二进制依赖。
 */
const DISABLED_PROVIDERS = new Set(['youtube', 'youtube-dl', 'yt-dlp', 'joox', 'bilibili', 'bilivideo']);

function normalizePath(filePath) {
    return filePath.split(path.sep).join('/');
}

module.exports = function unblockBridgePlugin() {
    return {
        name: 'rhine-unblock-bridge',
        setup(build) {
            build.onLoad({ filter: /[\\/]@unblockneteasemusic[\\/]server[\\/]src[\\/]logger\.js$/ }, () => ({
                contents: `
                    'use strict';
                    const noop = () => {};
                    const logger = {
                        fatal: noop,
                        error: noop,
                        warn: noop,
                        info: noop,
                        debug: noop,
                        trace: noop,
                        silent: noop,
                        child: () => logger,
                    };
                    module.exports = { logger, logScope: () => logger };
                `,
                loader: 'js',
            }));

            build.onLoad(
                { filter: /[\\/]@unblockneteasemusic[\\/]server[\\/]src[\\/]provider[\\/][^\\/]+\.js$/ },
                (args) => {
                    const basename = path.basename(args.path, '.js');
                    if (!DISABLED_PROVIDERS.has(basename)) {
                        return undefined;
                    }
                    return {
                        contents: `
                            'use strict';
                            module.exports = {
                                check: () => Promise.reject(new Error('Provider disabled in Rhine built-in bridge: ${basename}')),
                            };
                        `,
                        loader: 'js',
                    };
                },
            );

            build.onLoad(
                { filter: /[\\/]@unblockneteasemusic[\\/]server[\\/]src[\\/]consts\.js$/ },
                (args) => {
                    const directory = normalizePath(path.dirname(args.path));
                    return {
                        contents: `
                        'use strict';
                        const DEFAULT_SOURCE = ['bodian', 'kuwo', 'kugou', 'migu', 'qq', 'pyncmd'];
                        const PROVIDERS = {
                            bodian: require(${JSON.stringify(directory + '/provider/bodian.js')}),
                            kuwo: require(${JSON.stringify(directory + '/provider/kuwo.js')}),
                            kugou: require(${JSON.stringify(directory + '/provider/kugou.js')}),
                            migu: require(${JSON.stringify(directory + '/provider/migu.js')}),
                            qq: require(${JSON.stringify(directory + '/provider/qq.js')}),
                            pyncmd: require(${JSON.stringify(directory + '/provider/pyncmd.js')}),
                        };
                        module.exports = { DEFAULT_SOURCE, PROVIDERS };
                    `,
                        loader: 'js',
                        resolveDir: path.dirname(args.path),
                    };
                },
            );
        },
    };
};
