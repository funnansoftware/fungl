import assert from 'node:assert/strict';
import { writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';

// Inspect the actual samples leaving SDL's playback callback before Chrome
// mutes the test profile. Ignore the recording node, which emits silence.
export async function observeOutput(evaluate) {
    await evaluate(`{
        window.peaks = [];
        const connect = AudioNode.prototype.connect;
        AudioNode.prototype.connect = function(destination, ...args) {
            if (this === Module.SDL3?.audio_playback?.scriptProcessorNode) {
                this.addEventListener('audioprocess', event => {
                    let peak = 0;
                    for (const sample of event.outputBuffer.getChannelData(0)) peak = Math.max(peak, Math.abs(sample));
                    peaks.push(peak);
                });
            }
            return connect.call(this, destination, ...args);
        };
    }`);
}

// A 100 ms, quarter-scale 400 Hz test signal. Its exact period fits the loop.
function wav() {
    const samples = 4800;
    const bytes = Buffer.alloc(44 + samples * 2);
    bytes.write('RIFF');
    bytes.writeUInt32LE(bytes.length - 8, 4);
    bytes.write('WAVEfmt ', 8);
    bytes.writeUInt32LE(16, 16);
    bytes.writeUInt16LE(1, 20);
    bytes.writeUInt16LE(1, 22);
    bytes.writeUInt32LE(48000, 24);
    bytes.writeUInt32LE(96000, 28);
    bytes.writeUInt16LE(2, 32);
    bytes.writeUInt16LE(16, 34);
    bytes.write('data', 36);
    bytes.writeUInt32LE(samples * 2, 40);
    for (let i = 0; i < samples; ++i) {
        bytes.writeInt16LE(Math.round(8192 * Math.sin(2 * Math.PI * i / 120)), 44 + i * 2);
    }
    return bytes;
}

async function choose(host, name, filename, bytes) {
    const {send, key, events, profile} = host;
    const file = join(profile, filename);
    await writeFile(file, bytes);
    await send('Page.setInterceptFileChooserDialog', {enabled: true});
    await key(name);
    const deadline = Date.now() + 4000;
    while (!events.length && Date.now() < deadline) await delay(20);
    assert(events.length, 'No file chooser after ' + name);
    await send('DOM.setFileInputFiles', {files: [file], backendNodeId: events.shift().backendNodeId});
}

async function outputAt({evaluate, expect}, level) {
    // Collect fresh callbacks so a previous volume cannot satisfy the check.
    await evaluate('peaks.length = 0');
    try {
        await expect(`peaks.length >= 8 && peaks.slice(-8).every(p => Math.abs(p - ${level}) < 0.001)`, true);
    } catch (error) {
        console.error('Playback state and recent peaks', await evaluate('[Module.SDL3.audioContext.state, peaks.slice(-8)]'));
        throw error;
    }
}

async function switchTabs({send, expect}, away) {
    const {targetId} = await send('Target.createTarget', {url: 'about:blank'});
    await expect('document.hidden', true);
    if (away) await away();
    await send('Page.bringToFront');
    await expect('document.hasFocus()', true);
    await send('Target.closeTarget', {targetId});
}

export async function courier(host) {
    const {send, key, press, evaluate, expect, openExample, screenshot} = host;
    await openExample('meteorcourier', 1280, 720);
    await observeOutput(evaluate);
    // Zero also means no file has been chosen yet. Wait for the change
    // event and the game to consume the WAV before delaying the PNG read.
    await evaluate(`document.getElementById('music').addEventListener('change', () => window.wavChosen = true, {once: true})`);
    await choose(host, 'KeyB', 'test.wav', wav());
    await expect('window.wavChosen && Module.musicSelection === 0', true);
    // Delay only the file read. The browser picker, decoder, cache and draw
    // all run normally. A short Space press must survive the pending read.
    const ship = await evaluate(`(async () => {
        const canvas = document.createElement('canvas');
        canvas.width = canvas.height = 16;
        const context = canvas.getContext('2d');
        context.fillStyle = '#00ff00';
        context.fillRect(0, 0, 16, 16);
        const read = File.prototype.arrayBuffer;
        File.prototype.arrayBuffer = async function() {
            await new Promise(resolve => window.finishRead = resolve);
            return read.call(this);
        };
        return canvas.toDataURL().split(',')[1];
    })()`);
    await choose(host, 'KeyL', 'ship.png', Buffer.from(ship, 'base64'));
    await expect('Module.shipSelection', 2);
    await key('Space');
    await delay(120);
    assert.equal(await evaluate('!!Module.SDL3.audio_playback'), false);
    await evaluate('finishRead()');
    await expect('Module.shipSelection', 0);
    await expect('!!Module.SDL3.audio_playback', true);
    await expect('Module.SDL3.audioContext.state', 'running');
    await outputAt(host, 0.0625);
    await screenshot();
    const pixel = (x, y) => evaluate(`Array.from(frame.getImageData(${x},${y},1,1).data)`);
    assert.deepEqual(await pixel(640, 564), [0, 255, 0, 255]);
    // Each drop from 100% to 75% removes one 12-pixel character.
    const caption = () => evaluate(`(() => {
        const {data} = frame.getImageData(0, 43, 1280, 23);
        let left = 1280, right = 0;
        for (let i = 0; i < data.length; i += 4) {
            if (data[i] === 191 && data[i + 1] === 186 && data[i + 2] === 240) {
                left = Math.min(left, i / 4 % 1280);
                right = Math.max(right, i / 4 % 1280);
            }
        }
        return right - left;
    })()`);
    const full = await caption();
    await key('KeyM');
    await outputAt(host, 0.046875);
    await screenshot();
    assert.equal(await caption(), full - 12);
    await key('KeyF');
    await outputAt(host, 0.046875);
    await screenshot();
    assert.equal(await caption(), full - 24);
    await key('KeyP');
    await outputAt(host, 0);
    await key('KeyP');
    await outputAt(host, 0.046875);
    console.log('Pending ship launch, looping WAV, volume and pause/resume passed');

    await press('Space', true);
    await press('ArrowRight', true);
    await switchTabs(host);
    await outputAt(host, 0);
    const paused = await screenshot();
    // An OS repeat can arrive after SDL cleared held keys on focus loss.
    await send('Input.dispatchKeyEvent', {
        type: 'rawKeyDown', key: ' ', code: 'Space', windowsVirtualKeyCode: 32, autoRepeat: true
    });
    await delay(210);
    assert((await screenshot()) === paused, 'Paused frame changed after tab switch');
    await press('Space', false);
    await key('Enter');
    await outputAt(host, 0.046875);
    await screenshot();
    // Chrome clears held keyboard directions on blur. Only a new press
    // moves the ship. Its solid green hull covers 72 px of the playfield.
    const center = () => evaluate(`(() => {
        const {data} = frame.getImageData(0, 564, 1280, 1);
        let sum = 0, count = 0;
        for (let i = 0; i < data.length; i += 4) {
            if (data[i] === 0 && data[i+1] === 255 && data[i+2] === 0) {
                sum += i / 4 + 0.5;
                ++count;
            }
        }
        return count ? sum / count : null;
    })()`);
    const initial = await center();
    assert(initial >= 640 && initial < 680);
    // Probe the two exhaust colors at the same texel as Ship.test.cpp.
    // The solid hull gives the center even if one last steering poll ran
    // before focus was lost.
    const flame = new Set();
    const until = Date.now() + 2000;
    do {
        await screenshot();
        const [r, g, b] = await pixel(Math.round(initial) + 2, 613);
        if (r === 255 && ((g === 126 && b === 64) || (g === 213 && b === 84))) flame.add(g);
    } while (flame.size < 2 && Date.now() < until);
    assert.equal(flame.size, 2, 'Both exhaust frames should return after resume');
    await press('ArrowRight', false);
    await press('ArrowRight', true);
    const deadline = Date.now() + 3000;
    do {
        await screenshot();
    } while (await center() < initial + 65 && Date.now() < deadline);
    assert(await center() >= initial + 65);
    await switchTabs(host, () => press('ArrowRight', false));
    await outputAt(host, 0);
    await key('Space');
    await outputAt(host, 0.046875);
    await screenshot();
    const resumed = await center();
    assert(resumed > initial);
    await delay(220);
    await screenshot();
    assert(Math.abs(await center() - resumed) < 2, 'Steering persisted after key release');
    console.log('Focus pause, exhaust resume, held launch, fresh direction and release while away passed');
}

export async function microphone({send, key, press, evaluate, expect, openExample, origin, logs}) {
    const permission = setting => send('Browser.setPermission', {
        permission: {name: 'microphone'}, setting, origin
    });
    await permission('denied');
    await openExample('pushtotalk', 1200, 800);
    await observeOutput(evaluate);
    await evaluate(`{
        const capture = navigator.mediaDevices.getUserMedia.bind(navigator.mediaDevices);
        window.requests = 0;
        window.tracks = [];
        navigator.mediaDevices.getUserMedia = async constraints => {
            ++window.requests;
            const stream = await capture(constraints);
            tracks.push(...stream.getAudioTracks());
            if (window.holdGrant) await new Promise(resolve => window.grant = resolve);
            return stream;
        };
    }`);
    const closed = '!Module.SDL3.audio_recording';
    async function tone() {
        await evaluate('peaks.length = 0');
        await key('KeyT');
        await expect('peaks.some(peak => peak > 0.08)', true);
        await expect('peaks.length > 5 && peaks.slice(-4).every(p => p === 0)', true);
    }

    await press('Space', true);
    await expect('requests', 1);
    await expect(closed, true);
    await press('Space', false);
    assert.equal(await evaluate('tracks.length'), 0);
    await tone();
    assert(logs.some(line => line.includes('Microphone access denied')));
    console.log('Microphone denial and independent playback passed');

    await permission('granted');
    await evaluate('window.holdGrant = true');
    await press('Space', true);
    await expect('typeof window.grant', 'function');
    await press('Space', false);
    await expect(closed, true);
    await evaluate('window.holdGrant = false; grant()');
    await expect('tracks[0].readyState', 'ended');

    await press('Space', true);
    await expect('tracks.length', 2);
    await expect('!!Module.SDL3.audio_recording?.currentRecordingBuffer', true);
    await tone();
    await evaluate('tracks[1].dispatchEvent(new Event("ended"))');
    await expect(closed, true);
    await expect('tracks[1].readyState', 'ended');
    await press('Space', false);
    await tone();

    await press('Space', true);
    await expect('tracks.length', 3);
    await expect('!!Module.SDL3.audio_recording?.currentRecordingBuffer', true);
    await key('Escape');
    await press('Space', false);
    await expect('tracks.every(track => track.readyState === "ended")', true);
    // Let Chrome's fake microphone supply its test signal, then check
    // actual replay and termination of the last capture track.
    await press('Space', true);
    await expect('tracks.length', 4);
    await expect('Module.SDL3.audio_recording?.currentRecordingBuffer?.getChannelData(0).some(s => Math.abs(s) > 0.001)', true);
    await evaluate('peaks.length = 0');
    await press('Space', false);
    await expect('tracks[3].readyState', 'ended');
    await expect('peaks.some(peak => peak > 0.001)', true);
    await expect(closed, true);
    console.log('Late grant, simulated input loss, playback, reopen, cancellation and fake microphone replay passed');
}
