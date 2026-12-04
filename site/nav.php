<?php
declare(strict_types=1);

// Only the PHP-served local site uses this component; the ESP32's dashboard
// remains a standalone HTML file with its own controller tabs.
function siteNavStyle(): string
{
    return <<<'HTML'
<style>
.site-nav{display:flex;flex-wrap:wrap;align-items:center;gap:8px;margin:0 0 18px;padding:9px;background:#142331;border:1px solid #345065;border-radius:12px}
.site-nav a{color:#b8f5fc;text-decoration:none;border-radius:8px;padding:9px 12px;font-weight:600}
.site-nav a:hover,.site-nav a:focus-visible{background:#304256;outline:2px solid #67e8f9}
.site-nav a[aria-current="page"]{background:#087e91;color:#fff}
</style>
HTML;
}

function siteNav(string $active): string
{
    $script = (string) ($_SERVER['SCRIPT_NAME'] ?? '/Protogen/index.php');
    $base = preg_replace(
        '~/(?:protogen/installer/install|(?:hub75|ws2812|studio)/index|index|install)\.php$~',
        '',
        $script
    );
    $base = $base === $script ? dirname($script) : $base;
    $base = rtrim(str_replace('\\', '/', $base), '/') . '/';
    $links = [
        'home' => ['index.php', 'Home'],
        'ws2812' => ['ws2812/', 'WS2812B simulator'],
        'hub75' => ['hub75/', 'HUB75 simulator'],
        'studio' => ['studio/', 'Face Studio'],
        'installer' => ['install.php', 'ESP32 installer'],
    ];
    $html = '<nav class="site-nav" aria-label="Project navigation">';
    foreach ($links as $key => [$path, $label]) {
        $href = htmlspecialchars($base . $path, ENT_QUOTES, 'UTF-8');
        $current = $active === $key ? ' aria-current="page"' : '';
        $html .= '<a href="' . $href . '"' . $current . '>' . $label . '</a>';
    }
    return $html . '</nav>';
}
