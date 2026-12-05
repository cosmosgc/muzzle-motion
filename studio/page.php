<?php
declare(strict_types=1);
require_once __DIR__ . '/../site/nav.php';
header('Content-Type: text/html; charset=utf-8');
header('Cache-Control: no-store');
?><!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>Muzzle Motion · Face Studio</title>
  <link rel="stylesheet" href="../protogen/studio/studio.css">
  <?= siteNavStyle() ?>
</head>
<body>
  <?= siteNav('studio') ?>
  <div class="app">
    <header class="topbar">
      <div><small>Offline design workspace · no device connection</small><h1>FACE STUDIO</h1></div>
      <div class="actions">
        <button id="undo" title="Undo (Ctrl+Z)">Undo</button>
        <button id="redo" title="Redo (Ctrl+Y)">Redo</button>
        <button id="saveProject">Download project JSON</button>
        <label class="file-button">Open project JSON <input id="openProject" type="file" accept=".json,application/json"></label>
        <button id="exportCode">Download C++ renderer (advanced)</button>
      </div>
    </header>
    <main class="workspace">
      <aside class="tools">
        <h2>Face layers</h2>
        <label><input id="eyesEnabled" type="checkbox" checked> Show eyes layer</label>
        <label><input id="mouthEnabled" type="checkbox" checked> Show mouth layer</label>
        <p class="muted">Eyes render above the mouth where they overlap. Each layer keeps its own shapes in every keyframe.</p>
        <label>Preset to mix <select id="preset">
          <option value="default">Default (current starter)</option>
          <option value="happy">Happy</option>
          <option value="neutral">Neutral</option>
          <option value="angry">Angry</option>
          <option value="sad">Sad</option>
          <option value="sleepy">Sleepy</option>
          <option value="surprised">Surprised</option>
          <option value="wink">Wink</option>
          <option value="heart">Heart</option>
        </select></label>
        <div class="buttons">
          <button id="loadEyes">Load eyes</button>
          <button id="loadMouth">Load mouth</button>
        </div>
        <button id="loadPreset">Replace whole face</button>
        <p class="muted">Mix eye and mouth presets without replacing the other layer. Replacing the whole face also resets the timeline. All actions can be undone. These are Studio interpretations, not exact device frames.</p>
        <h2>Shape tools</h2>
        <p>Drag a handle to reshape the active keyframe. Double-click an edge to add a point. Changes at a new time create a keyframe automatically.</p>
        <label>Active shape <select id="shape">
          <option value="leftEye">Left eye</option>
          <option value="rightEye">Right eye</option>
          <option value="mouth">Mouth / jaw</option>
        </select></label>
        <div class="buttons">
          <button id="mirrorEye">Mirror left → right</button>
          <button id="deletePoint">Delete selected point</button>
        </div>
        <p id="pointInfo" class="muted">Select a control point or double-click an edge.</p>
        <label>Eye color <input id="eyeColor" type="color"></label>
        <label>Jaw color <input id="mouthColor" type="color"></label>
        <label>Display profile <select id="profile">
          <option value="ws16">WS2812B · 16×16 compressed</option>
          <option value="ws32">WS2812B · 32×16 native</option>
          <option value="hub64">HUB75 experimental · 64×32</option>
          <option value="hub128">HUB75 experimental · 128×32</option>
        </select></label>
        <label><input id="grid" type="checkbox" checked> Show design grid</label>
        <label><input id="onion" type="checkbox"> Onion-skin adjacent keyframes</label>
        <p class="muted">Coordinates always use a 32×16 design space. The pixel preview samples it at the chosen display size; HUB75 is a software preview, not hardware validation.</p>
        <p id="deviceCompatibility" class="muted" role="status"></p>
      </aside>
      <section class="editor" aria-label="Editable face paths">
        <div class="section-heading"><h2>Vector paths</h2><span>32 × 16 design grid</span></div>
        <canvas id="pathCanvas" width="960" height="480" aria-label="Drag polygon control points to edit face geometry"></canvas>
        <p class="muted">Eyes and mouth are independent closed polygons. Hidden layers do not appear in the pixel preview or exported C++ renderer. Both layers currently share this timeline; per-layer loops and effects such as matrix rain are future work.</p>
      </section>
      <aside class="previews">
        <h2>Live LED preview</h2>
        <canvas id="ledCanvas" width="640" height="320" aria-label="Simulated LED pixel output"></canvas>
        <p id="pixelInfo" class="muted">Tap a pixel to see its coordinate and RGB value.</p>
        <h2>Pixel path</h2>
        <canvas id="contourCanvas" width="640" height="320" aria-label="Outline of lit LED cells"></canvas>
        <p id="pathInfo" class="muted">Amber contours follow the lit cells in the pixel preview.</p>
      </aside>
      <section class="timeline">
        <div class="section-heading"><h2>Animation timeline</h2><span id="clock">0 ms</span></div>
        <div class="play-controls">
          <button id="play" class="accent">Play</button>
          <button id="addFrame">Add keyframe here</button>
          <button id="deleteFrame">Delete keyframe</button>
          <label>Duration <input id="duration" type="number" min="200" max="12000" step="100"> ms</label>
          <label>FPS <input id="fps" type="number" min="5" max="60" step="1"></label>
          <label>Interpolation <select id="easing"><option value="smooth">Smooth</option><option value="linear">Linear</option></select></label>
          <label><input id="loop" type="checkbox" checked> Loop</label>
        </div>
        <input id="scrub" type="range" min="0" max="1799" step="1" value="0" aria-label="Animation playhead">
        <div id="keyframes" class="keyframes" aria-label="Animation keyframes"></div>
      </section>
    </main>
    <footer><span id="status" role="status">Ready. Drag points or press Play.</span><span>Download project JSON → device controller Studio tab → Validate &amp; upload → Show uploaded face. No auto-flash.</span></footer>
  </div>
  <script src="../protogen/studio/model.js"></script>
  <script src="../protogen/studio/app.js"></script>
</body>
</html>
