'use strict';

const crypto = require('node:crypto');

const IV = Buffer.from('0102030405060708');
const PRESET_KEY = Buffer.from('0CoJUm6Qyw8W8jud');
const EAPI_KEY = Buffer.from('e82ckenh8dichen8');
const BASE62 = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789';
const MODULUS = BigInt(
    '0x00e0b509f6259df8642dbc35662901477df22677ec152b5ff68ace615bb7b725152b3ab17a876aea8a5aa76d2e417629ec4ee341f56135fccf695280104e0312ecbda92557c93870114af6c9d05c4f7f0c3685b7a46bee255932575cce10b424d813cfe4875d3e82047b97ddef52741d546b8e289dc6935b3ece0462db0a22b8e7',
);
const EXPONENT = 0x10001n;

function modPow(base, exponent, modulus) {
    let result = 1n;
    let x = base % modulus;
    let e = exponent;
    while (e > 0n) {
        if (e & 1n) {
            result = (result * x) % modulus;
        }
        x = (x * x) % modulus;
        e >>= 1n;
    }
    return result;
}

function aesEncrypt(buffer, mode, key, iv) {
    const cipher = crypto.createCipheriv(mode, key, iv);
    return Buffer.concat([cipher.update(buffer), cipher.final()]);
}

function rsaEncryptRaw(buffer) {
    const reversed = Buffer.from(buffer).reverse();
    const hexInput = reversed.toString('hex') || '00';
    const encrypted = modPow(BigInt('0x' + hexInput), EXPONENT, MODULUS);
    return encrypted.toString(16).padStart(256, '0');
}

function randomBase62(length) {
    const bytes = crypto.randomBytes(length);
    let output = '';
    for (let i = 0; i < length; i++) {
        output += BASE62[bytes[i] % BASE62.length];
    }
    return output;
}

function weapi(payload) {
    const text = JSON.stringify(payload);
    const secretKey = randomBase62(16);
    const first = aesEncrypt(Buffer.from(text), 'aes-128-cbc', PRESET_KEY, IV).toString('base64');
    const params = aesEncrypt(Buffer.from(first), 'aes-128-cbc', Buffer.from(secretKey), IV).toString(
        'base64',
    );
    const encSecKey = rsaEncryptRaw(Buffer.from(secretKey));
    return { params, encSecKey };
}

function eapi(urlPath, payload) {
    const text = typeof payload === 'string' ? payload : JSON.stringify(payload);
    const message = `nobody${urlPath}use${text}md5forencrypt`;
    const digest = crypto.createHash('md5').update(message).digest('hex');
    const data = `${urlPath}-36cd479b6b5-${text}-36cd479b6b5-${digest}`;
    return {
        params: aesEncrypt(Buffer.from(data), 'aes-128-ecb', EAPI_KEY, null).toString('hex').toUpperCase(),
    };
}

module.exports = {
    weapi,
    eapi,
};
