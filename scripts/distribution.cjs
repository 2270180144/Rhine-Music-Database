const fs = require('node:fs');
const path = require('node:path');

// npm 每次重设自己管理的选项，避免上次裁剪配置污染默认包。默认值由 CMake 决定。
function distributionArgs() {
    return ['RHINE_DISTRIBUTION', 'RHINE_ENABLE_UPDATER', 'RHINE_ENABLE_SENTRY'].map((key) =>
        process.env[key] === undefined ? `-U${key}` : `-D${key}=${process.env[key]}`,
    );
}

function readDistribution(build) {
    const config = JSON.parse(fs.readFileSync(path.join(build, 'rhine-distribution.json'), 'utf8'));
    if (!config.profile || typeof config.updater !== 'boolean' || typeof config.sentry !== 'boolean') {
        throw new Error(`Invalid distribution configuration in ${build}`);
    }
    return config;
}

module.exports = { distributionArgs, readDistribution };
