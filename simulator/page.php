<?php
declare(strict_types=1);
require_once __DIR__ . '/../site/nav.php';

function renderSimulator(string $kind): void
{
    if (!in_array($kind, ['hub75', 'ws2812'], true)) {
        http_response_code(404);
        return;
    }
    $path = dirname(__DIR__) . '/data/index.html';
    $html = file_get_contents($path);
    if ($html === false) {
        http_response_code(500);
        return;
    }
    $title = $kind === 'hub75' ? 'HUB75 · 64×32 / 128×32' : 'WS2812B · 16×16 / 32×16';
    $html = str_replace('<title>Muzzle Motion · Controller</title>',
        '<title>Muzzle Motion · ' . $title . ' Simulator</title>', $html);
    $html = str_replace('Offline ESP32 face controller', 'Offline browser simulator · ' . $title, $html);
    $html = str_replace('</style>', '</style>' . siteNavStyle(), $html);
    $html = str_replace('<header class="hero">', siteNav($kind) . '<header class="hero">', $html);
    $html = str_replace('<nav class="tabs"', '<p class="warning">Browser-only approximation; it does not connect to a physical ESP32 or prove HUB75 wiring, '
        . 'refresh, scan mapping, power or Bluetooth operation.</p><nav class="tabs"', $html);
    $html = str_replace('One 16×16 (current)', $kind === 'hub75' ? 'One 64×32 panel' : 'One 16×16 panel', $html);
    $html = str_replace('Two chained 16×16 (32×16)', $kind === 'hub75' ? 'Two chained 64×32 panels (128×32)' : 'Two chained 16×16 (32×16)', $html);
    $html = str_replace("Two-panel mode expects a second 16×16 WS2812B chained to the first panel's DOUT. Use separate adequate 5 V power and common ground. Cropping only applies with one panel.",
        $kind === 'hub75'
            ? 'HUB75 preview assumes two 64×32 panels chained horizontally, standard 1/16 scan. A real panel may require different mapping and hardware. Cropping applies only with one panel.'
            : "Two-panel mode expects a second 16×16 WS2812B chained to the first panel's DOUT. Use separate adequate 5 V power and common ground. Cropping only applies with one panel.",
        $html);
    $html = str_replace('Device frames at up to 5 FPS; LED brightness is not simulated.',
        'Browser simulation; LED brightness, power, timing and panel mapping are not simulated.', $html);
    $html = str_replace('Live device pixels', 'Simulated browser pixels', $html);
    $html = str_replace("status('Connected')", "status('Simulating locally')", $html);
    $html = str_replace(
        'Enter your home network to serve this controller on your LAN. The ESP32 stops its hotspot after connecting. If the network fails or drops, it restores the password-protected recovery hotspot. Watch serial at 115200 for the new IP.',
        'This browser-only view has no Wi-Fi radio or real network connection. Network configuration is disabled.',
        $html);
    $html = str_replace(
        'Anyone on the same LAN who knows the device IP can control this unencrypted HTTP interface. Use a trusted private network; do not port-forward it. Wi‑Fi credentials stay in ESP32 NVS and are never returned by the API.',
        'Simulation state is stored only in this browser after Save. No Wi-Fi credentials should be entered.',
        $html);
    $html = str_replace(
        'Bluetooth music: pair your phone to <strong>MuzzleMotion-Audio</strong> while this mode is on. This receives music for visualization but does not play it. Your phone may stop using its own speaker unless its OS supports dual audio output.',
        'Bluetooth mode here shows synthetic sample bars; it cannot pair or play music.',
        $html);
    $html = str_replace(
        'For speaker playback, choose <strong>Phone mic</strong> and run the Android companion app from <code>android-mic/</code> on the same Wi‑Fi. It listens through the phone microphone and sends 16 frequency bands over your local network; it does not capture the internal media stream. Keep the app open while using it. Android audio routing may vary by device.',
        'Phone mic here accepts only simulator-injected bands or the optional computer-microphone button. The Android companion app sends to an ESP32, not to this browser page.',
        $html);
    $html = str_replace(
        'Analog mode needs a biased, 3.3 V-safe microphone output on GPIO34 (ADC1). Never connect raw microphones or 5 V signals directly.',
        'Analog mode here uses synthetic bars; there is no GPIO input in the browser.',
        $html);
    $html = str_replace('<section data-panel="network" role="tabpanel" hidden>',
        '<section data-panel="network" role="tabpanel" hidden><p class="warning">'
        . 'Simulation only: network controls cannot connect to Wi-Fi. '
        . 'Do not enter real credentials here. Passwords are never saved.</p>', $html);
    $script = '<script src="../protogen/studio/model.js"></script>'
        . '<script src="../protogen/simulator/sim-api.js" data-kind="' . $kind . '"></script>';
    header('Content-Type: text/html; charset=utf-8');
    header('Cache-Control: no-store');
    echo str_replace('<script>', $script . "\n<script>", $html);
}
