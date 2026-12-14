'use strict';

const http = require('http');
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const PORT = Number(process.env.PORT) || 3000;
const HOST = '0.0.0.0';
const BUILDER_HTML = path.join(__dirname, 'builder', 'build', 'xdjrx-mod-builder.html');
const BUILD_SCRIPT = path.join(__dirname, 'builder', 'build.py');

function ensureBuilt() {
  if (!fs.existsSync(BUILDER_HTML)) {
    execFileSync('python3', [BUILD_SCRIPT], { stdio: 'inherit' });
  }
}

ensureBuilt();

const server = http.createServer((req, res) => {
  const urlPath = (req.url || '/').split('?')[0];

  if (req.method !== 'GET' && req.method !== 'HEAD') {
    res.writeHead(405, { 'Content-Type': 'text/plain; charset=utf-8' });
    res.end('Method Not Allowed');
    return;
  }

  if (urlPath === '/' || urlPath === '/index.html' || urlPath === '/xdjrx-mod-builder.html' || urlPath === '/download/xdjrx-mod-builder.html') {
    try {
      ensureBuilt();
      const body = fs.readFileSync(BUILDER_HTML);
      const headers = {
        'Content-Type': 'text/html; charset=utf-8',
        'Content-Length': body.length,
        'Cache-Control': 'no-store',
      };
      if (urlPath === '/download/xdjrx-mod-builder.html') {
        headers['Content-Disposition'] = 'attachment; filename="xdjrx-mod-builder.html"';
      }
      res.writeHead(200, headers);
      if (req.method === 'HEAD') {
        res.end();
      } else {
        res.end(body);
      }
    } catch (err) {
      console.error('Failed to serve builder page:', err);
      res.writeHead(500, { 'Content-Type': 'text/plain; charset=utf-8' });
      res.end('Failed to load XDJRX-MOD builder');
    }
    return;
  }

  if (urlPath === '/health') {
    res.writeHead(200, { 'Content-Type': 'application/json; charset=utf-8' });
    res.end(JSON.stringify({ ok: true }));
    return;
  }

  res.writeHead(404, { 'Content-Type': 'text/plain; charset=utf-8' });
  res.end('Not Found');
});

server.listen(PORT, HOST, () => {
  console.log(`XDJRX-MOD builder server listening on http://${HOST}:${PORT}`);
});
