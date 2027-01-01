import assert from 'node:assert/strict';

// Inspect the mint selection frame inside the board, excluding the title and
// footer. The artwork has no mint pixels. The eye check distinguishes turning
// the square sticker from merely scaling it.
function selection(left, top) {
    const {data} = frame.getImageData(left, top + 54, 960, 532);
    let x0 = 960, y0 = 640, x1 = 0, y1 = 0, count = 0;
    for (let offset = 0; offset < data.length; offset += 4) {
        if (Math.abs(data[offset] - 82) > 1 || data[offset + 1] !== 255 || Math.abs(data[offset + 2] - 204) > 1) continue;
        const x = offset / 4 % 960;
        const y = Math.floor(offset / (4 * 960)) + 54;
        x0 = Math.min(x0, x);
        x1 = Math.max(x1, x);
        y0 = Math.min(y0, y);
        y1 = Math.max(y1, y);
        ++count;
    }
    if (!count) return null;
    return {x: (x0 + x1 + 1) / 2, y: (y0 + y1 + 1) / 2, width: x1 - x0 + 1, height: y1 - y0 + 1, count};
}

export async function scene({send, evaluate, expect, key, openExample, screenshot}) {
    await openExample('sceneeditor', 1280, 960);
    await expect('document.querySelector("canvas").width', 960);
    const [left, top] = await evaluate(`(() => {
        const box = document.querySelector('canvas').getBoundingClientRect();
        return [Math.round(box.x), Math.round(box.y)];
    })()`);
    const mouse = (type, x, y) => send('Input.dispatchMouseEvent', {
        type, x: left + x, y: top + y, button: 'left', buttons: type === 'mouseReleased' ? 0 : 1, clickCount: 1
    });
    async function bounds(x, y, width, height) {
        const deadline = Date.now() + 5000;
        let box;
        do {
            await screenshot();
            box = await evaluate(`(${selection})(${left}, ${top})`);
            // The mint handles extend three pixels past each edge. A pinch
            // magnifies rounding in the initial pointer and finger positions.
            const near = (actual, target) => Math.abs(actual - target) <= 3;
            if (box && box.count > 1000 && near(box.x, x) && near(box.y, y)
                && near(box.width, width + 6) && near(box.height, height + 6)) return;
        } while (Date.now() < deadline);
        assert.fail('Expected selection ' + [x, y, width, height] + ', got ' + JSON.stringify(box));
    }

    // The board camera fits 800 world units to 960 pixels. The point in
    // the top right of the sticker's rotated square exposes the sunset card.
    await bounds(466, 426, 216, 216);
    await mouse('mousePressed', 519, 341);
    await mouse('mouseReleased', 519, 341);
    await bounds(630, 346, 423, 335);
    await mouse('mousePressed', 450, 410);
    await mouse('mouseMoved', 484, 304);
    await mouse('mouseReleased', 484, 304);
    await bounds(500, 320, 216, 216);
    console.log('Scene Editor pointer picking through transparent pixels and off-center drag passed');

    await send('Emulation.setTouchEmulationEnabled', {enabled: true, maxTouchPoints: 2});
    const finger = (id, x, y) => ({id, x: left + x, y: top + y});
    const touch = (type, ...touchPoints) => send('Input.dispatchTouchEvent', {type, touchPoints});
    try {
        await touch('touchStart', finger(1, 460, 320), finger(2, 540, 320));
        await touch('touchMove', finger(1, 500, 260), finger(2, 500, 380));
        await bounds(500, 320, 325, 325);
        const eye = await evaluate(`Array.from(frame.getImageData(${left + 516}, ${top + 282}, 1, 1).data)`);
        assert.deepEqual(eye, [31, 31, 56, 255]);
        await touch('touchEnd', finger(1, 500, 260));
        await touch('touchMove', finger(2, 550, 380));
        await bounds(550, 320, 325, 325);
        const other = await send('Target.createTarget', {url: 'about:blank'});
        await expect('document.hidden', true);
        await send('Page.bringToFront');
        await expect('document.hasFocus()', true);
        await send('Target.closeTarget', {targetId: other.targetId});
        await touch('touchMove', finger(2, 650, 380));
        await touch('touchEnd');
        // Rotate by 15 degrees so an old frame cannot satisfy the check.
        // The center stays put despite the interrupted finger moving right.
        await key('KeyR');
        await bounds(550, 320, 288, 288);
        console.log('Emulated two-finger pinch, quarter turn, handoff and focus cancellation passed');
    } finally {
        await send('Emulation.setTouchEmulationEnabled', {enabled: false});
    }
}
