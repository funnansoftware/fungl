// Drive built WebGPU examples in an isolated Chrome profile over a private pipe.
// Use only the loopback server, simulated media input and muted browser output.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { mkdtemp, readFile, rm } from 'node:fs/promises';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { once } from 'node:events';
import { setTimeout as delay } from 'node:timers/promises';

export async function run(...checks) {
    const [, , directory, browser] = process.argv;
    if (!directory || !browser) throw Error('Usage: node <check.mjs> <build/example> <chrome>');

    const types = { html: 'text/html', js: 'text/javascript', wasm: 'application/wasm' };
    const server = createServer(async (request, response) => {
        const match = /^\/(instrumentpanel|pixelpainter|meteorcourier|sceneeditor|pushtotalk)\.(html|js|wasm)$/.exec(request.url);
        if (match) {
            try {
                const file = await readFile(join(directory, match[0]));
                response.writeHead(200, {
                    'Content-Type': types[match[2]],
                    'Cross-Origin-Opener-Policy': 'same-origin',
                    'Cross-Origin-Embedder-Policy': 'require-corp'
                });
                response.end(file);
                return;
            } catch (error) {
                console.error(error.message);
            }
        }
        response.writeHead(404).end();
    });
    server.listen(0, '127.0.0.1');
    await once(server, 'listening');
    const origin = 'http://127.0.0.1:' + server.address().port;
    const profile = await mkdtemp(join(tmpdir(), 'fungl-ui-'));
    const chrome = spawn(browser, [
        '--headless', '--mute-audio', '--use-fake-device-for-media-stream',
        '--enable-gpu', '--force-renderer-accessibility', '--remote-debugging-pipe',
        '--no-first-run', '--no-default-browser-check', '--disable-background-networking',
        '--disable-extensions', '--user-data-dir=' + profile, 'about:blank'
    ], { stdio: ['ignore', 'ignore', 'inherit', 'pipe', 'pipe'] });

    let sequence = 0;
    let sessionId;
    let messages = '';
    const pending = new Map();
    const errors = [];
    const logs = [];
    const events = [];
    chrome.stdio[4].setEncoding('utf8').on('data', data => {
        const replies = (messages + data).split('\0');
        messages = replies.pop();
        for (const line of replies) {
            const reply = JSON.parse(line);
            if (reply.method === 'Runtime.exceptionThrown') errors.push(reply.params.exceptionDetails);
            if (reply.method === 'Runtime.consoleAPICalled') {
                logs.push(reply.params.args.map(arg => arg.value ?? arg.description).join(' '));
            }
            if (reply.method === 'Page.fileChooserOpened') events.push(reply.params);
            if (pending.has(reply.id)) {
                pending.get(reply.id)(reply);
                pending.delete(reply.id);
            }
        }
    });

    function send(method, params = {}) {
        const id = ++sequence;
        return new Promise((resolve, reject) => {
            const timeout = setTimeout(() => {
                pending.delete(id);
                reject(Error('No response for ' + method));
            }, 10000);
            pending.set(id, reply => {
                clearTimeout(timeout);
                if (reply.error) reject(Error(reply.error.message));
                else resolve(reply.result);
            });
            chrome.stdio[3].write(JSON.stringify({ method, params, id, sessionId }) + '\0');
        });
    }

    async function evaluate(expression) {
        const reply = await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true });
        if (reply.exceptionDetails) throw Error(reply.exceptionDetails.exception.description);
        return reply.result.value;
    }

    async function expect(expression, expected) {
        const deadline = Date.now() + 6000;
        let value;
        do {
            assert.deepEqual(errors, []);
            value = await evaluate(expression);
            if (value === expected) return;
            await delay(30);
        } while (Date.now() < deadline);
        assert.equal(value, expected, expression);
    }

    async function openExample(example, width, height) {
        await send('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: 1, mobile: false });
        await send('Page.navigate', { url: origin + '/' + example + '.html' });
        await expect('location.pathname', '/' + example + '.html');
        await expect('window.presenting === true', true);
        if (example === 'instrumentpanel' || example === 'pixelpainter') {
            await expect('!!document.querySelector("#controls button")', true);
        }
        const gpu = await evaluate('navigator.gpu.requestAdapter().then(a => [a.info.vendor, a.info.isFallbackAdapter])');
        assert.equal(gpu[1], false);
        console.log(example, width, height, 'WebGPU', gpu);
    }

    async function press(name, down, shift = false) {
        const keys = { Tab: 9, Enter: 13, Escape: 27, Space: 32, ArrowLeft: 37, ArrowUp: 38,
                       ArrowRight: 39, ArrowDown: 40, ShiftLeft: 16 };
        const letter = /^Key[A-Z]$/.test(name);
        const key = letter ? name[3].toLowerCase() : name === 'Space' ? ' ' : name === 'ShiftLeft' ? 'Shift' : name;
        const code = letter ? name.charCodeAt(3) : keys[name];
        assert(code, 'Unknown key ' + name);
        await send('Input.dispatchKeyEvent', {
            type: down ? 'rawKeyDown' : 'keyUp', key, code: name, windowsVirtualKeyCode: code, modifiers: shift ? 8 : 0
        });
    }

    async function key(name, shift = false) {
        if (shift) await press('ShiftLeft', true, true);
        await press(name, true, shift);
        await press(name, false, shift);
        if (shift) await press('ShiftLeft', false);
    }

    async function screenshot() {
        const {data} = await send('Page.captureScreenshot', {format: 'png'});
        await evaluate(`(async () => {
            const png = Uint8Array.from(atob('${data}'), c => c.charCodeAt(0));
            const image = await createImageBitmap(new Blob([png], {type: 'image/png'}));
            window.frame = new OffscreenCanvas(image.width, image.height).getContext('2d', {willReadFrequently: true});
            frame.drawImage(image, 0, 0);
            image.close();
        })()`);
        return data;
    }

    // Keep touch emulation, permission requests, gamepads and audio contexts
    // in separate tabs. Each check starts with a new input and focus state.
    async function checkExample(check) {
        logs.length = 0;
        events.length = 0;
        const { targetId } = await send('Target.createTarget', { url: 'about:blank' });
        ({ sessionId } = await send('Target.attachToTarget', { targetId, flatten: true }));
        await send('Runtime.enable');
        await send('Page.enable');
        await send('Accessibility.enable');
        await send('Page.addScriptToEvaluateOnNewDocument', {source: `
            const originalTexture = GPUCanvasContext.prototype.getCurrentTexture;
            GPUCanvasContext.prototype.getCurrentTexture = function() {
                const texture = originalTexture.call(this);
                window.presenting = true;
                return texture;
            };
        `});
        await check({send, evaluate, expect, openExample, press, key, screenshot, logs, events, profile, origin});
        assert.deepEqual(errors, []);
        sessionId = undefined;
        await send('Target.closeTarget', {targetId});
    }

    try {
        await once(chrome, 'spawn');
        for (const check of checks) await checkExample(check);
    } catch (error) {
        console.error(logs.slice(-12));
        throw error;
    } finally {
        server.close();
        if (chrome.pid && chrome.exitCode === null) {
            const exited = once(chrome, 'exit');
            chrome.kill();
            await exited;
        }
        await rm(profile, { recursive: true, force: true, maxRetries: 3 });
    }
}
