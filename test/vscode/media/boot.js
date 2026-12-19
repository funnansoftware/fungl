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
    const schedule = window.requestAnimationFrame.bind(window);
    window.requestAnimationFrame = callback => {
        snapshot.drawImage(canvas, 0, 0, 640, 400);
        return schedule(callback);
    };

    function checkFrame() {
        // Background, then interior points near the red, blue and green vertices.
        for (const [x, y, r, g, b] of [[4, 4, 9, 13, 27], [320, 132, 191, 30, 32],
                                       [281, 268, 64, 61, 128], [359, 268, 64, 121, 64]]) {
            const actual = snapshot.getImageData(x, y, 1, 1).data;
            if ([r, g, b, 255].some((value, i) => Math.abs(actual[i] - value) > 3)) {
                return fail(`Unexpected pixel at (${x}, ${y}): ${actual} (expected ${r},${g},${b},255)`);
            }
        }
        vscode.postMessage({ passed: true, log: 'Verified WebGPU triangle and background' });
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
