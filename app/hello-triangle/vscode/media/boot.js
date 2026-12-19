(() => {
    'use strict';

    const status = document.getElementById('status');
    const wasm = document.currentScript.dataset.wasm;
    const showError = message => {
        status.textContent = String(message);
        status.hidden = false;
    };
    window.addEventListener('error', event => showError(event.message || 'Could not load the triangle sample.'), true);
    window.addEventListener('unhandledrejection', event => showError(event.reason));

    if (!navigator.gpu) {
        showError('WebGPU is unavailable in this VS Code webview. Check the GPU and hardware acceleration settings.');
    }

    window.Module = {
        canvas: document.getElementById('canvas'),
        noInitialRun: !navigator.gpu,
        locateFile: (name, base) => name.endsWith('.wasm') ? wasm : base + name,
        onRuntimeInitialized: () => { status.hidden = !!navigator.gpu; },
        onAbort: showError,
        printErr: line => {
            console.error(line);
            if (line.startsWith('Exception:')) showError(line);
        }
    };
})();
