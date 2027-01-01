import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { join } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { run } from '../browser/chrome.mjs';

const active = 'document.activeElement.getAttribute("aria-label") || document.activeElement.id';
const control = name => 'document.querySelector(\'#controls [aria-label="' + name + '"]\')';

await run(async ({send, evaluate, expect, key, openExample, profile}) => {
    async function tab(name, backward = false) {
        await key('Tab', backward);
        await expect(active, name);
    }

    async function checkNode(name, role, state = {}) {
        const { nodes } = await send('Accessibility.getFullAXTree');
        const node = nodes.find(n => n.name?.value === name && n.role?.value === role);
        assert(node, 'Expected ' + role + ' named ' + name);
        for (const [field, value] of Object.entries(state)) {
            assert.equal(node.properties.find(p => p.name === field)?.value.value, value, name + ' ' + field);
        }
    }

    async function checkDownload(button, filename, side) {
        await evaluate(control(button) + '.click()');
        await expect(active, button);
        // Chrome renames the file into place when the download finishes.
        const deadline = Date.now() + 6000;
        for (;;) {
            try {
                const png = await readFile(join(profile, filename));
                assert.equal(png.toString('hex', 0, 8), '89504e470d0a1a0a');
                assert.equal(png.toString('ascii', 12, 16), 'IHDR');
                assert.equal(png.readUInt32BE(16), side);
                assert.equal(png.readUInt32BE(20), side);
                return;
            } catch (error) {
                if (error.code !== 'ENOENT' || Date.now() >= deadline) throw error;
                await delay(30);
            }
        }
    }

    async function panel() {
        await openExample('instrumentpanel', 1184, 680);
        await checkNode('Radar range', 'group');
        await tab('Tile');
        await tab('before', true);
        await tab('Tile');
        await tab('Pause');
        await key('Space');
        await expect(control('Pause') + '.ariaPressed', 'true');
        await checkNode('Pause', 'button', { pressed: 'true', focused: true });
        // Leave a paused canvas and return while it is waiting for events.
        const other = await send('Target.createTarget', { url: 'about:blank' });
        await expect('document.hidden', true);
        await send('Page.bringToFront');
        await expect('document.hasFocus()', true);
        await send('Target.closeTarget', { targetId: other.targetId });
        await expect(active, 'Pause');
        await evaluate(control('Pause') + '.click()');
        await expect(control('Pause') + '.ariaPressed', 'false');
        for (const name of ['Reset', '10 nautical miles', '20 nautical miles', '40 nautical miles',
                            '80 nautical miles', 'Automatic flight', 'after']) await tab(name);
        await tab('Automatic flight', true);
        await key('Enter');
        await expect(control('Automatic flight') + '.ariaPressed', 'false');
        // Move the radar above the flight display. Tab cannot escape during the drag.
        const mouse = (type, x, y) => send('Input.dispatchMouseEvent', {
            type, x, y, button: 'left', buttons: type === 'mouseReleased' ? 0 : 1, clickCount: 1
        });
        await mouse('mousePressed', 100, 104);
        await mouse('mouseMoved', 772, 104);
        await key('Tab');
        await mouse('mouseReleased', 772, 104);
        await expect('!!' + control('Automatic flight'), false);
        await tab('80 nautical miles', true);
        await key('KeyP');
        await expect('!!' + control('80 nautical miles'), false);
        await tab('Reset', true);
        await evaluate(control('Tile') + '.click()');
        await expect('!!' + control('80 nautical miles'), true);
        console.log('Panel traversal, exits, re-entry, pause, drag capture and covered controls passed');
    }

    async function painter() {
        await openExample('pixelpainter', 390, 844);
        await checkNode('Undo', 'button', { disabled: true });
        await checkNode('Ink color', 'radiogroup');
        await checkNode('Red', 'radio', { checked: 'true' });
        await tab('Open PNG');
        await tab('Save PNG as');
        await tab('Clear');
        await tab('Export PNG');
        await tab('Tile preview');
        await key('Space');
        await expect(control('Tile preview') + '.ariaPressed', 'true');
        await evaluate(control('Eraser') + '.click()');
        await expect(control('Eraser') + '.ariaChecked', 'true');
        await evaluate(control('Red') + '.click()');
        await expect(control('Pencil') + '.ariaChecked', 'true');
        await expect(active, 'Red');
        await key('ArrowRight');
        await expect(active, 'Orange');
        await checkNode('Orange', 'radio', { checked: 'true', focused: true });
        await tab('Pencil');
        await tab('after');
        await tab('Pencil', true);
        // Intercept only the two failed attempts in this temporary page.
        await evaluate(`window.originalObjectURL = URL.createObjectURL;
            URL.createObjectURL = () => {throw Error("test download failure")};
            window.spoken = [];
            if (document.ariaNotify) {
                const notify = document.ariaNotify.bind(document);
                document.ariaNotify = (text, options) => { spoken.push(text); notify(text, options); };
            }
            window.results = () => spoken.concat([...document.querySelector('#results').children].map(n => n.textContent));
            void 0`);
        for (let count = 1; count <= 2; ++count) {
            await evaluate(control('Export PNG') + '.click()');
            await expect('results().length', count);
        }
        await expect(active, 'Export PNG');
        assert.deepEqual(await evaluate('results()'), ['PNG export failed', 'PNG export failed']);
        await checkNode('Export PNG', 'button', { focused: true });
        console.log('Painter compact names, radio state, keyboard, two failed exports and stable focus passed');

        // The clipped palette is one radio group and therefore one Tab stop.
        const resize = (width, height) => send('Emulation.setDeviceMetricsOverride',
            { width, height, deviceScaleFactor: 1, mobile: false });
        const buttons = 'document.querySelectorAll("#controls button:enabled").length';
        await resize(45, 22);
        await expect(buttons, 2);
        await tab('Midnight');
        await tab('after');
        await tab('Midnight', true);
        await tab('before', true);
        await resize(22, 12);
        await expect(buttons, 0);
        await tab('after');
        await tab('before', true);
        await resize(260, 180);
        await expect(buttons, 26);
        await tab('Open PNG');
        await tab('Save PNG as');
        await tab('Clear');
        await checkNode('Undo', 'button', { disabled: true });
        assert.deepEqual(await evaluate('results()'), ['PNG export failed', 'PNG export failed']);
        console.log('One and zero Tab stops, re-entry, compact resize and no repeated announcement passed');

        await evaluate(control('Clear') + '.click()');
        await expect(control('Undo') + '.disabled', false);
        await evaluate(control('Undo') + '.click()');
        await expect(control('Undo') + '.disabled', true);
        await evaluate('URL.createObjectURL = originalObjectURL; void 0');
        await send('Browser.setDownloadBehavior', { behavior: 'allow', downloadPath: profile });
        await checkDownload('Export PNG', 'pixel-painter.png', 16);
        await checkDownload('Export preview PNG', 'pixel-painter-preview.png', 192);
        assert.deepEqual(await evaluate('results()'), [
            'PNG export failed', 'PNG export failed', 'PNG exported', 'PNG exported'
        ]);
        console.log('Clear, Undo and artwork and preview PNG downloads passed');
    }

    await panel();
    await painter();
});
