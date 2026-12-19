'use strict';

const vscode = require('vscode');
const { randomBytes } = require('node:crypto');

function activate(context) {
    const media = vscode.Uri.joinPath(context.extensionUri, 'media');
    let panel;

    function showTriangle() {
        if (panel) {
            panel.reveal();
            return;
        }

        panel = vscode.window.createWebviewPanel('fungl.triangle', 'fungl · Hello Triangle', vscode.ViewColumn.Active, {
            enableScripts: true,
            localResourceRoots: [media]
        });
        panel.onDidDispose(() => { panel = undefined; });

        const view = panel.webview;
        const resource = name => view.asWebviewUri(vscode.Uri.joinPath(media, name));
        const nonce = randomBytes(16).toString('hex');
        view.html = `<!doctype html>
<html lang="en">
<head>
    <meta charset="utf-8">
    <meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'nonce-${nonce}' 'wasm-unsafe-eval'; connect-src ${view.cspSource}; style-src 'nonce-${nonce}'">
    <style nonce="${nonce}">
        body { margin: 0; padding: 0; overflow: hidden; background: #090d1b; }
        canvas { display: block; width: 100vw; height: 100vh; }
        #status { position: absolute; inset: 0; padding: 1rem; color: #f1f3ff; white-space: pre-wrap; }
    </style>
</head>
<body>
    <canvas id="canvas" aria-label="A triangle with red, blue and turquoise corners"></canvas>
    <div id="status" role="status">Starting WebGPU…</div>
    <script nonce="${nonce}" src="${resource('boot.js')}" data-wasm="${resource('hello-triangle.wasm')}"></script>
    <script nonce="${nonce}" src="${resource('hello-triangle.js')}"></script>
</body>
</html>`;
    }

    context.subscriptions.push(vscode.commands.registerCommand('fungl.showTriangle', showTriangle));
    if (context.extensionMode === vscode.ExtensionMode.Development) {
        showTriangle();
    }
}

module.exports = { activate };
