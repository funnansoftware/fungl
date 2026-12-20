'use strict';

const vscode = require('vscode');
const { randomBytes } = require('node:crypto');

exports.run = async () => {
    const media = vscode.Uri.joinPath(vscode.Uri.file(__dirname), 'media');
    const panel = vscode.window.createWebviewPanel('fungl.test', 'fungl WebGPU test', vscode.ViewColumn.Active, {
        enableScripts: true,
        localResourceRoots: [media]
    });

    const view = panel.webview;
    const resource = name => view.asWebviewUri(vscode.Uri.joinPath(media, name));
    const nonce = randomBytes(16).toString('hex');
    let timer;

    try {
        await new Promise((resolve, reject) => {
            timer = setTimeout(() => reject(new Error('WebGPU test timed out')), 40000);
            panel.onDidDispose(() => reject(new Error('Test tab closed early')));
            view.onDidReceiveMessage(message => {
                if (message.log) console.log(message.log);
                if (message.error) reject(new Error(message.error));
                if (message.passed) resolve();
            });

            view.html = `<!doctype html>
                <meta charset="utf-8">
                <meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'nonce-${nonce}' 'wasm-unsafe-eval'; connect-src ${view.cspSource}; style-src 'nonce-${nonce}'">
                <style nonce="${nonce}">
                    body { padding: 0; margin: 0; overflow: hidden; }
                    canvas { display: block; width: 640px; height: 400px; }
                </style>
                <canvas id="canvas"></canvas>
                <script nonce="${nonce}" src="${resource('boot.js')}" data-wasm="${resource('fungl-tests.wasm')}"></script>
                <script nonce="${nonce}" src="${resource('fungl-tests.js')}"></script>`;
        });
    } finally {
        clearTimeout(timer);
        panel.dispose();
    }
};
