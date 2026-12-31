(() => {
    'use strict';

    const vscode = acquireVsCodeApi();
    const wasm = document.currentScript.dataset.wasm;
    const canvas = document.getElementById('canvas');
    const fail = error => vscode.postMessage({ error: String(error) });
    // Asyncify can report exit code zero after a suspended test fails.
    // Keep the first GoogleTest failure even if the final canvas looks right.
    let failedTest;
    const print = log => {
        if (/^\[\s*FAILED\s*\]/.test(log)) failedTest ??= log;
        vscode.postMessage({ log });
    };
    window.addEventListener('error', event => fail(event.message || 'Webview resource failed to load'), true);
    window.addEventListener('unhandledrejection', event => fail(event.reason));
    if (!navigator.gpu) return fail('WebGPU is unavailable in VS Code');

    // Window::display yields here after submitting the frame. Copy it before
    // the browser compositor clears the WebGPU drawing buffer.
    const snapshot = new OffscreenCanvas(640, 400).getContext('2d');
    const background = [9, 13, 27];
    const lastCell = [635, 383];
    const budgetRows = ['RGRGRG', 'RRRRGG'];
    let budgetFrame = 0;
    let sawGrid = false;
    let sawClear = false;
    let sawTextureRuns = false;
    const schedule = window.requestAnimationFrame.bind(window);
    window.requestAnimationFrame = callback => {
        snapshot.drawImage(canvas, 0, 0, 640, 400);

        // Match scene content so unrelated animation callbacks cannot shift the checks.
        if (budgetFrame < budgetRows.length) {
            // The last immediate draw is green. All six retained leaves must
            // fit in the remaining two fragment pushes on the blue frame.
            if (!pixelError(4, 4, 0, 255, 0) && !pixelError(12, 24, 0, 0, 255) && !pixelError(116, 24, 0, 0, 255)) {
                const row = budgetRows[budgetFrame];
                if ([...row].every((color, i) => !pixelError(24 + 16 * i, 24, ...(color === 'R' ? [255, 0, 0] : [0, 255, 0])))) {
                    ++budgetFrame;
                }
            }
        } else if (!sawGrid) {
            sawGrid = !pixelError(...lastCell, 128, 0, 128);
        } else if (!sawClear) {
            sawClear = !pixelError(...lastCell, ...background) && !pixelError(320, 132, ...background);
        } else if (!sawTextureRuns) {
            sawTextureRuns = !pixelError(...lastCell, 0, 255, 0);
        }

        return schedule(callback);
    };

    function pixelError(x, y, r, g, b) {
        const actual = snapshot.getImageData(x, y, 1, 1).data;

        if ([r, g, b, 255].some((value, i) => Math.abs(actual[i] - value) > 3)) {
            return `Unexpected pixel at (${x}, ${y}): ${actual} (expected ${r},${g},${b},255)`;
        }
    }

    function checkFrame() {
        if (budgetFrame < budgetRows.length) return fail(`Missing WebGPU fragment-limit row ${budgetRows[budgetFrame]}`);
        if (!sawGrid) return fail('The final grid cell never showed half-alpha blue over red');
        if (!sawClear) return fail('No clear-only frame followed the grid');
        if (!sawTextureRuns) return fail('The frame with 5,001 texture runs never appeared');

        const samples = [
            // The smaller batch must leave the old grid cells clear.
            [4, 4, ...background], [...lastCell, ...background],
            // The level stays above the popup that was inserted beneath it.
            [12, 16, 0, 255, 255], [20, 16, 0, 255, 255], [28, 16, 255, 0, 255], [36, 16, ...background], [48, 16, 255, 0, 255],
            [320, 132, 191, 30, 32], [281, 268, 64, 61, 128], [359, 268, 64, 121, 64],
            // Half-alpha white blends once over the background at the inset apex and base.
            [320, 73, 132, 134, 141], [320, 331, 132, 134, 141], [320, 338, ...background],
            // The rectangle's six-pixel outline stays inside its original bounds.
            [320, 362, 255, 64, 0], [320, 377, 255, 64, 0], [320, 382, ...background],
            [260, 371, 255, 191, 64], [380, 369, 255, 191, 64],
            // Sample the cutaway, curved border and fill at opposite corners.
            [163, 360, ...background], [166, 364, 255, 64, 0], [171, 368, 255, 191, 64],
            [476, 379, ...background], [473, 375, 255, 64, 0], [468, 371, 255, 191, 64],
            // Check the diagonal stroke off its centerline and beyond its flat end.
            [81, 102, 255, 64, 128], [87, 107, ...background], [108, 71, ...background],
            // Sample each fill, its outline and the background beyond it.
            [92, 211, 64, 255, 255], [80, 223, 0, 128, 255], [80, 227, ...background], [100, 220, ...background],
            [108, 306, 191, 128, 255], [80, 320, 255, 64, 191], [80, 327, ...background], [122, 321, ...background],
            // The first sprite shows all four texels, with translucent white over black.
            [492, 80, 255, 0, 0], [520, 80, 0, 255, 0], [492, 120, 0, 0, 255], [520, 120, 128, 128, 128],
            // The cropped texel blends over green and black, then a cyan bar covers the center.
            [536, 80, 64, 223, 16], [548, 80, 64, 32, 16], [584, 120, 64, 32, 16], [560, 98, 0, 255, 255],
            // The offscreen sprite is flipped and rotated. Half-alpha white must blend only once.
            [424, 82, 132, 134, 141], [448, 82, 0, 255, 0], [424, 117, 0, 0, 255], [448, 117, 255, 0, 0],
            // The offset origin places the rotated bounds at (416, 68) with size 40 by 64.
            [412, 80, ...background], [460, 80, ...background], [426, 64, ...background], [426, 136, ...background],
            // The f stem blends over the panel, the gap stays clear, and the underline covers the g.
            [486, 188, 128, 96, 64], [494, 188, 0, 64, 128], [566, 197, 0, 255, 255],
            // The second line contains the accent and open counter of a UTF-8 é.
            [516, 202, 128, 96, 64], [512, 214, 0, 64, 128],
            // The first and last corners distinguish the original A from the edited B.
            [482, 282, ...background], [502, 312, 255, 255, 255],
            [522, 282, 255, 255, 255], [542, 312, ...background],
        ];

        for (const sample of samples) {
            const error = pixelError(...sample);
            if (error) return fail(error);
        }

        vscode.postMessage({ passed: true, log: 'Verified WebGPU fragment budget, batch order, clear, texture runs, retained layers, shapes, outlines, sprites, render textures and multiline UTF-8 text' });
    }

    window.Module = {
        canvas,
        arguments: ['--gtest_color=no'],
        locateFile: (name, base) => name.endsWith('.wasm') ? wasm : base + name,
        print,
        printErr: print,
        onAbort: fail,
        onExit: code => {
            if (failedTest) fail(failedTest);
            else if (code) fail('GoogleTest exited with code ' + code);
            else checkFrame();
        }
    };
})();
