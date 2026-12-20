(() => {
    'use strict';

    const vscode = acquireVsCodeApi();
    const wasm = document.currentScript.dataset.wasm;
    const canvas = document.getElementById('canvas');
    const fail = error => vscode.postMessage({ error: String(error) });
    const print = log => vscode.postMessage({ log });
    window.addEventListener('error', event => fail(event.message || 'Webview resource failed to load'), true);
    window.addEventListener('unhandledrejection', event => fail(event.reason));
    if (!navigator.gpu) return fail('WebGPU is unavailable in VS Code');

    // Window::display yields here after submitting the frame. Copy it before
    // the browser compositor clears the WebGPU drawing buffer.
    const snapshot = new OffscreenCanvas(640, 400).getContext('2d');
    const background = [9, 13, 27];
    const lastCell = [635, 383];
    let sawGrid = false;
    let sawClear = false;
    const schedule = window.requestAnimationFrame.bind(window);
    window.requestAnimationFrame = callback => {
        snapshot.drawImage(canvas, 0, 0, 640, 400);

        // Match scene content so unrelated animation callbacks cannot shift the checks.
        if (!sawGrid) {
            sawGrid = !pixelError(...lastCell, 128, 0, 128);
        } else if (!sawClear) {
            sawClear = !pixelError(...lastCell, ...background) && !pixelError(320, 132, ...background);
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
        if (!sawGrid) return fail('The final grid cell never showed half-alpha blue over red');
        if (!sawClear) return fail('No clear-only frame followed the grid');

        // The smaller batch must leave the old grid cells clear.
        for (const sample of [[4, 4, ...background], [...lastCell, ...background],
                              [320, 132, 191, 30, 32], [281, 268, 64, 61, 128],
                              [359, 268, 64, 121, 64], [260, 374, 255, 191, 64], [380, 366, 255, 191, 64]]) {
            const error = pixelError(...sample);
            if (error) return fail(error);
        }

        vscode.postMessage({ passed: true, log: 'Verified WebGPU batch order, clear, triangle, rectangular base and background' });
    }

    window.Module = {
        canvas,
        locateFile: (name, base) => name.endsWith('.wasm') ? wasm : base + name,
        print,
        printErr: print,
        onAbort: fail,
        onExit: code => {
            if (code) fail('GoogleTest exited with code ' + code);
            else checkFrame();
        }
    };
})();
