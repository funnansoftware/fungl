import assert from 'node:assert/strict';
import { observeOutput } from './audio.mjs';

// Replace the browser Gamepad API in this page only. SDL still discovers
// and polls both devices and processes a browser disconnect event.
function simulatePads() {
    window.pulses = [];
    window.pads = ['Pilot', 'Copilot'].map((id, index) => ({
        id, index, mapping: 'standard', connected: true, timestamp: 0, axes: [0, 0, 0, 0],
        buttons: Array.from({length: 17}, () => ({pressed: false, value: 0})),
        vibrationActuator: index ? null : {
            effects: ['dual-rumble'],
            playEffect(type, {strongMagnitude, weakMagnitude}) {
                pulses.push([index, type, strongMagnitude, weakMagnitude]);
                return Promise.resolve('complete');
            }
        }
    }));
    navigator.getGamepads = () => {
        window.sampledAxis = pads[0]?.axes[0];
        return pads;
    };
    window.button = (index, code, pressed) => {
        pads[index].buttons[code] = {pressed, value: Number(pressed)};
    };
}

// The red rocket fins are unique in this horizontal strip. The top bar is
// opaque, so its volume caption has the same width across moving frames.
function flight() {
    const {data} = frame.getImageData(0, 0, 1280, 720);
    const points = (y0, y1, red, green, blue) => {
        let first = 1280, last = -1;
        for (let i = y0 * 1280 * 4; i < y1 * 1280 * 4; i += 4) {
            if (data[i] !== red || data[i + 1] !== green || data[i + 2] !== blue) continue;
            first = Math.min(first, i / 4 % 1280);
            last = Math.max(last, i / 4 % 1280);
        }
        return last < 0 ? null : {center: (first + last + 1) / 2, width: last - first + 1};
    };
    return {
        x: points(522, 600, 255, 78, 107)?.center,
        volume: points(43, 66, 191, 186, 240)?.width,
        paused: points(425, 440, 102, 255, 219)?.width === 540
    };
}

async function openWithPads({send, openExample, evaluate, expect}) {
    const {identifier} = await send('Page.addScriptToEvaluateOnNewDocument', {source: `(${simulatePads})();`});
    await openExample('meteorcourier', 1280, 720);
    await send('Page.removeScriptToEvaluateOnNewDocument', {identifier});
    await observeOutput(evaluate);
    // SDL uses the first axis change as its initial reading.
    await evaluate('pads[0].axes[0] = -0.02');
    await expect('window.sampledAxis', -0.02);
}

export async function pickup(host) {
    const {evaluate, expect, key} = host;
    await openWithPads(host);
    // At 5% speed the pilot reaches the first crystal near x=590.
    // Space is the very first user interaction in this tab.
    await evaluate('pads[0].axes[0] = -0.24');
    assert.equal(await evaluate('!!Module.SDL3.audio_playback'), false);
    await key('Space');
    await expect('peaks.some(p => p > 0.15)', true);
    await expect('peaks.slice(-6).every(p => p === 0)', true);
    assert(await evaluate('Math.max(...peaks) < 0.19'));
    assert.deepEqual(await evaluate('pulses'), []);
    console.log('First gesture enabled Web Audio, pickup sounded once without rumble');
}

export async function gamepad(host) {
    const {send, expect, evaluate, key, press, logs, screenshot} = host;
    const firstLog = logs.length;
    await openWithPads(host);
    const waitFor = async (description, condition) => {
        const deadline = Date.now() + 5000;
        let view;
        do {
            await screenshot();
            view = await evaluate(`(${flight})()`);
            if (condition(view)) return view;
        } while (Date.now() < deadline);
        assert.fail(description + ', got ' + JSON.stringify(view));
    };

    await key('KeyA');
    // This stick tilt travels left at about 200 pixels/s, intercepting the
    // meteor at x=200. Leave it held until impact, including across pause.
    await evaluate('pads[0].axes[0] = -0.6; button(0, 0, true)');
    const start = await waitFor('Pilot launched and steered left', v => v.x < 600 && v.volume > 0);
    const connected = logs.slice(firstLog).filter(line => line.startsWith('Gamepad '));
    const capabilities = '15 buttons, 6 axes | stick true | direction buttons true | launch true | pause true | rumble ';
    const pilot = connected.find(line => line.endsWith(' connected (Pilot) | ' + capabilities + 'true'));
    assert(pilot, 'Expected a pilot with rumble');
    assert(connected.some(line => line.endsWith(' connected (Copilot) | ' + capabilities + 'false')));
    await evaluate('button(1, 5, true)');
    // The 75% caption is one 12-pixel character shorter than 100%.
    await waitFor('Copilot reduced the effects level', v => v.volume === start.volume - 12);
    await evaluate('button(1, 5, false); button(1, 9, true)');
    await waitFor('Copilot paused', v => v.paused);
    // Lower effects from 75% to zero while paused. Allow a poll per command.
    for (let i = 0; i < 3; ++i) {
        await key('KeyF');
        await screenshot();
    }
    await evaluate('button(1, 9, false); button(1, 0, true)');
    await expect('pulses.some(p => p[2] > 0)', true);
    await expect('pulses.at(-1)[2]', 0);
    const [pulse, stop, ...extra] = await evaluate('pulses');
    assert.equal(extra.length, 0);
    assert.deepEqual(pulse.slice(0, 2), [0, 'dual-rumble']);
    assert(Math.abs(pulse[2] - 0.7) < 0.001 && Math.abs(pulse[3] - 0.3) < 0.001);
    assert.deepEqual(stop, [0, 'dual-rumble', 0, 0]);
    assert(await evaluate('peaks.length > 0 && peaks.every(p => p === 0)'));
    console.log('Simulated copilot volume and pause, silent damage with one pilot pulse and stop passed');

    await evaluate('button(0, 15, true)');
    const before = await waitFor('D-pad overrides the stick', v => v.x > 310);
    const other = await send('Target.createTarget', {url: 'about:blank'});
    await expect('document.hidden', true);
    await send('Page.bringToFront');
    await expect('document.hasFocus()', true);
    await send('Target.closeTarget', {targetId: other.targetId});
    await waitFor('Held launch button left the game paused on return', v => v.paused);
    await evaluate('button(0, 0, false); button(1, 0, false)');
    await key('Space');
    const moving = await waitFor('Resumed with the held D-pad', v => v.x > before.x + 75);
    await evaluate(`{
        const gamepad = pads[0];
        gamepad.connected = false;
        pads[0] = null;
        dispatchEvent(Object.assign(new Event('gamepaddisconnected'), {gamepad}));
    }`);
    await press('ArrowLeft', true);
    await waitFor('Keyboard takeover after disconnect', v => v.x < moving.x - 30);
    await press('ArrowLeft', false);
    assert(logs.slice(firstLog).includes(pilot.split(' connected')[0] + ' disconnected'));
    console.log('Simulated gamepad names and capabilities, focus restoration, disconnect and keyboard takeover passed');
}
