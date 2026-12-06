param(
    # The README's demo project: Blender open movies cut to music on a tempo map, with PiPs (see docs/developer/screenshots.md).
    [Parameter(Mandatory = $true)][string]$Demo
)
$ErrorActionPreference = 'Stop'
# Run from the repository root after building MutantVideoProducer.exe and mvp_selftest.exe. Writes docs/screenshots/readme
# (all but gallery.jpg, the banner at the top, which is made separately: see docs/developer/screenshots.md).
$exe = Join-Path $PWD 'build/Release/bin/MutantVideoProducer.exe'
$work = 'creative-test/readme-screenshots'
$out = 'docs/screenshots/readme'
New-Item -ItemType Directory -Force $work, "$work/frames", $out | Out-Null
$demoArg = "`"$Demo`""
# (Start-Process joins its arguments with spaces: an argument with spaces in it needs quotes of its own)
function Capture([string[]]$CaptureArgs) {
    $p = Start-Process -FilePath $exe -ArgumentList $CaptureArgs -WindowStyle Hidden -PassThru
    $p.WaitForExit()
    if ($p.ExitCode) { throw "Screenshot failed: $CaptureArgs" }
}
$pipList = @('--tab', '3', '--trigger', 'pipBrowserButton')
# The demo: the Editor at the 2x2 swap, the Swap's settings, a strobing shot's effects with the scopes, Deliver,
# the Beat Cutter and Jam Box plugin tabs (--mode 3 and 5) and four themes.
Capture (@('--screenshot', "$work/editor.png", $demoArg, '--seek', '17.21') + $pipList + @('--theme', 'synthwave', '--delay', '10000'))
Capture (@('--screenshot', "$work/pip.png", $demoArg, '--seek', '17.21') + $pipList + @('--fx-editor', '--event', '160', '--theme', 'synthwave', '--delay', '10000'))
Capture @('--screenshot', "$work/effects.png", $demoArg, '--seek', '17.6', '--fx-editor', '--event', '150', '--trigger', 'scopesToggle', '--theme', 'neon', '--delay', '10000')
Capture @('--screenshot', "$work/deliver.png", $demoArg, '--mode', '2', '--theme', 'arctic', '--delay', '9000')
Capture @('--screenshot', "$work/tab3.png", $demoArg, '--mode', '3', '--theme', 'nightcity', '--delay', '9000')
Capture @('--screenshot', "$work/tab5.png", $demoArg, '--mode', '5', '--theme', 'nightcity', '--delay', '9000')
foreach ($theme in @('ninetyfive', 'teletext', 'terminal', 'studio')) {
    Capture (@('--screenshot', "$work/theme-$theme.png", $demoArg, '--seek', '30.87') + $pipList + @('--theme', $theme, '--delay', '9000'))
}
# Six preview frames: the strip under the banner, and (as a clip) the Live tab's input.
$seeks = @(5.63, 17.21, 30.87, 43.7, 48.66, 51.69)
for ($i = 0; $i -lt $seeks.Count; $i++) {
    Capture @('--screenshot', "$work/frames/p$($i + 1).png", $demoArg, '--seek', "$($seeks[$i])", '--grab', 'PreviewWidget', '--theme', 'synthwave', '--delay', '10000')
}
# The animation composer's Director on the bundled example written as a script, a few seconds into playing it.
Capture @('--screenshot', "$work/animation.png", 'data/examples/animated-scene.mvp', '--fx-editor', '--event', '1', '--trigger', 'composeGraphicsButton', '--trigger', 'graphicsDirectorMode', '--trigger', 'directorPlay', '--grab', 'graphicsComposer', '--theme', 'synthwave', '--delay', '11000')
Capture @('--screenshot', "$work/mixer.png", 'data/examples/audio-mixing.mvp', '--mixer', '--theme', 'synthwave', '--delay', '8000')
# The Effect Builder on one of the Analogue Circuit Emu effects (its example clip: the demo's first film).
Capture @('--screenshot', "$work/builder.png", $demoArg, '--seek', '30.87', '--trigger', 'effectBuilder', '--effect-file', '"data/effects/Analogue Circuit Emu/Kaleido Transmission.mvpfx"', '--graph-zoom', '1', '--grab', 'NodeEffectEditor', '--theme', 'nightcity', '--delay', '10000')
# VST3 devices: the audio-mixing example with two installed VST3 plugins on its Music event (skipped without them).
python -c @"
import json, os, glob
dirs = [r'C:/Program Files/Common Files/VST3', os.path.join(os.environ['LOCALAPPDATA'], 'Programs/Common/VST3')]
found = sorted(p.replace('\\', '/') for d in dirs for p in glob.glob(d + '/*.vst3'))
found = [p for p in found if 'WaveShell' not in p][:2]
p = json.load(open('data/examples/audio-mixing.mvp', encoding='utf-8'))
for m in p['media']:
    m['path'] = os.path.abspath('data/examples/' + m['relativePath']).replace('\\', '/')
music = [t for t in p['tracks'] if t['name'] == 'Music'][0]
music['clips'][0]['effects'] = [{'enabled': True, 'id': 900 + i, 'type': 'a_vst3', 'params': {'plugin': {'text': f}}} for i, f in enumerate(found)]
json.dump(p, open('$work/vst3.mvp', 'w', encoding='utf-8'))
print(len(found))
"@ | Set-Variable plugins
if ([int]$plugins -ge 2) {
    Capture @('--screenshot', "$work/vst3.png", "$work/vst3.mvp", '--fx-editor', '--event', '6', '--theme', 'synthwave', '--delay', '8000')
}
python -c @"
from PIL import Image
w, o = '$work', '$out'
for i in range(1, 7):
    im = Image.open(f'{w}/frames/p{i}_PreviewWidget.png'); fw, fh = im.size; pw = int(fh * 16 / 9); x = (fw - pw) // 2
    im.crop((x, 0, x + pw, fh)).resize((1280, 720)).convert('RGB').save(f'{w}/frames/c{i}.png')
sheet = Image.new('RGB', (640 * 3 + 16, 360 * 2 + 8), (18, 18, 24))
for k in range(6):
    sheet.paste(Image.open(f'{w}/frames/c{k + 1}.png').resize((640, 360)), ((k % 3) * 648, (k // 3) * 368))
sheet.save(f'{o}/made-in-mvp.jpg', quality=88, optimize=True)
themes = Image.new('RGB', (1600, 1000))
for k, t in enumerate(['ninetyfive', 'teletext', 'terminal', 'studio']):
    themes.paste(Image.open(f'{w}/theme-{t}.png').resize((800, 500)), ((k % 2) * 800, (k // 2) * 500))
themes.save(f'{o}/themes.png')
for a, b in [('editor', 'editor'), ('pip', 'pip'), ('effects', 'effects'), ('deliver', 'deliver'), ('tab3', 'beat-cutter'),
             ('tab5', 'jam-box'), ('animation_graphicsComposer', 'animation'), ('mixer_mixer', 'mixer'),
             ('builder_NodeEffectEditor', 'effect-builder')]:
    Image.open(f'{w}/{a}.png').save(f'{o}/{b}.png')
import os
if os.path.exists(f'{w}/vst3.png'):  # the two devices
    Image.open(f'{w}/vst3.png').crop((0, 696, 900, 890)).save(f'{o}/vst3.png')
"@
if ($LASTEXITCODE) { throw 'Picture sheets failed' }
& deps/ffmpeg/bin/ffmpeg.exe -y -v error -framerate 1/2 -i "$work/frames/c%d.png" -i data/examples/media/music.m4a -t 12 -vf 'fps=30,format=yuv420p' -c:v libx264 -c:a aac -shortest "$work/demo-live.mp4"
if ($LASTEXITCODE) { throw 'Live input clip failed' }
# (--live-video uses only that clip: never this computer's screens or cameras; the example's sequence playing)
Capture @('--screenshot', "$work/live.png", 'data/examples/live-set.mvp', '--live-video', "$work/demo-live.mp4", '--trigger', 'liveSequenceOn', '--theme', 'nightcity', '--delay', '8000')
python -c "from PIL import Image; Image.open('$work/live.png').convert('RGB').save('$out/live.jpg', quality=88, optimize=True)"
# The User Guide's pictures of the same windows.
Copy-Item "$out/editor.png" 'docs/screenshots/editor.png' -Force
Copy-Item "$out/effects.png" 'docs/screenshots/effects-scopes.png' -Force
Copy-Item "$work/live.png" 'docs/screenshots/live.png' -Force
