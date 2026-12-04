<?php
declare(strict_types=1);
require_once __DIR__ . '/nav.php';
header('Content-Type: text/html; charset=utf-8');
?><!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>Muzzle Motion · Local tools</title>
  <style>
    :root{color-scheme:dark;font:16px system-ui,sans-serif;background:#080d17;color:#e9f5ff}
    body{max-width:840px;margin:auto;padding:clamp(12px,3vw,28px)}
    h1{color:#67e8f9;margin:0 0 6px;letter-spacing:.06em}
    a{color:#67e8f9}
    main{display:grid;gap:14px}
    section{background:#1a2938;border:1px solid #345065;border-radius:16px;padding:18px}
    section p{line-height:1.5}
    .warning{border-left:3px solid #fbbf24;padding:10px 12px;background:#3b2b1a}
  </style>
  <?= siteNavStyle() ?>
</head>
<body>
  <?= siteNav('home') ?>
  <main>
    <header>
      <h1>MUZZLE MOTION</h1>
      <p>Local face editor, display simulators and ESP32 installer</p>
    </header>
    <section>
      <h2><a href="studio/">Face Studio</a></h2>
      <p>Full-screen polygon editor with LED/path previews, keyframe animation, project backup and standalone C++ export. Runs locally in your browser; it does not flash or control the ESP32.</p>
    </section>
    <section>
      <h2><a href="ws2812/">WS2812B simulator</a></h2>
      <p>Preview one 16×16 matrix or two chained 16×16 matrices (32×16). Try the full controller tools without an ESP32.</p>
    </section>
    <section>
      <h2><a href="hub75/">HUB75 simulator</a></h2>
      <p>Preview a 64×32 panel or two panels (128×32). Browser-only rendering does not validate a real panel's scan mapping or wiring.</p>
    </section>
    <section>
      <h2><a href="install.php">ESP32 USB installer</a></h2>
      <p>Choose the matching WS2812B or experimental HUB75 firmware and filesystem images after running <code>protogen/build-installer.bat</code>.</p>
      <p class="warning">HUB75 firmware has not been tested with a physical panel. Confirm scan type, pinout and a suitable power supply before flashing or connecting hardware.</p>
    </section>
  </main>
</body>
</html>
