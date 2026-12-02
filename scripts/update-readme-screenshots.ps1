param(
    # The films made in MVP: "<folder>/<name>/<name>.mvp". The README's pictures come from "Below the Tideline".
    [string]$Episodes = 'G:/MEDIA PROJECTS/MontageProjects/Projects/Generated'
)
$ErrorActionPreference = 'Stop'
# Run from the repository root after building MutantVideoProducer.exe. Writes docs/screenshots/readme
# (all but effects-gallery.jpg, the banner at the top, which is made separately: see docs/developer/screenshots.md).
$exe = Join-Path $PWD 'build/Release/bin/MutantVideoProducer.exe'
$work = 'creative-test/readme-screenshots'
$out = 'docs/screenshots/readme'
New-Item -ItemType Directory -Force $work, "$work/frames", $out | Out-Null
function Episode([string]$name) { "`"$Episodes/$name/$name.mvp`"" }
# (Start-Process joins its arguments with spaces: an argument with spaces in it needs quotes of its own)
function Capture([string[]]$CaptureArgs) {
    $p = Start-Process -FilePath $exe -ArgumentList $CaptureArgs -WindowStyle Hidden -PassThru
    $p.WaitForExit()
    if ($p.ExitCode) { throw "Screenshot failed: $CaptureArgs" }
}
$tide = Episode '35 Below the Tideline'

# The Editor, an event's effects with the scopes, an animation scene in its composer, the Mixer and Deliver.
Capture @('--screenshot', "$work/editor.png", $tide, '--seek', '470', '--tab', '0', '--theme', 'synthwave', '--delay', '10000')
Capture @('--screenshot', "$work/effects.png", $tide, '--seek', '250', '--fx-editor', '--event', '162', '--trigger', 'scopesToggle', '--theme', 'neon', '--delay', '10000')
# The animation composer's Director on the bundled example written as a script, a few seconds into playing it.
Capture @('--screenshot', "$work/animation.png", 'data/examples/animated-scene.mvp', '--fx-editor', '--event', '1', '--trigger', 'composeGraphicsButton', '--trigger', 'graphicsDirectorMode', '--trigger', 'directorPlay', '--grab', 'graphicsComposer', '--theme', 'synthwave', '--delay', '11000')
Capture @('--screenshot', "$work/mixer.png", $tide, '--seek', '470', '--mixer', '--theme', 'synthwave', '--delay', '8000')
Capture @('--screenshot', "$work/deliver.png", $tide, '--mode', '2', '--theme', 'arctic', '--delay', '9000')
# A plugin's form (Tools > Plugins).
Capture @('--screenshot', "$work/plugin.png", $tide, '--seek', '470', '--trigger', '"Music Video in One Click"', '--theme', 'synthwave', '--delay', '7000')
# The Effect Builder on one of the Analogue Circuit Emu effects.
Capture @('--screenshot', "$work/builder.png", $tide, '--seek', '440', '--trigger', 'effectBuilder', '--effect-file', '"data/effects/Analogue Circuit Emu/Kaleido Transmission.mvpfx"', '--graph-zoom', '1', '--grab', 'NodeEffectEditor', '--theme', 'nightcity', '--delay', '10000')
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
foreach ($theme in @('terminal', 'nightcity', 'arctic', 'studio')) {
    Capture @('--screenshot', "$work/theme-$theme.png", $tide, '--seek', '250', '--theme', $theme, '--delay', '9000')
}
# Six preview frames: the "made in MVP" strip, and (as a clip) the Live tab's input.
$seeks = @(20, 180, 250, 420, 440, 470)
for ($i = 0; $i -lt $seeks.Count; $i++) {
    Capture @('--screenshot', "$work/frames/p$($i + 1).png", $tide, '--seek', "$($seeks[$i])", '--grab', 'PreviewWidget', '--theme', 'synthwave', '--delay', '10000')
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
for k, t in enumerate(['terminal', 'nightcity', 'arctic', 'studio']):
    themes.paste(Image.open(f'{w}/theme-{t}.png').resize((800, 500)), ((k % 2) * 800, (k // 2) * 500))
themes.save(f'{o}/themes.png')
Image.open(f'{w}/editor.png').save(f'{o}/editor.png')
Image.open(f'{w}/effects.png').save(f'{o}/effects.png')
Image.open(f'{w}/animation_graphicsComposer.png').save(f'{o}/animation.png')
Image.open(f'{w}/mixer_mixer.png').save(f'{o}/mixer.png')
Image.open(f'{w}/deliver.png').save(f'{o}/deliver.png')
Image.open(f'{w}/plugin_win1.png').save(f'{o}/plugin.png')
Image.open(f'{w}/builder_NodeEffectEditor.png').save(f'{o}/effect-builder.png')
import os
if os.path.exists(f'{w}/vst3.png'):  # the two devices
    Image.open(f'{w}/vst3.png').crop((0, 696, 640, 890)).save(f'{o}/vst3.png')
"@
if ($LASTEXITCODE) { throw 'Picture sheets failed' }
& deps/ffmpeg/bin/ffmpeg.exe -y -v error -framerate 1/2 -i "$work/frames/c%d.png" -i data/examples/media/music.m4a -t 12 -vf 'fps=30,format=yuv420p' -c:v libx264 -c:a aac -shortest "$work/tideline-live.mp4"
if ($LASTEXITCODE) { throw 'Live input clip failed' }
# (--live-video uses only that clip: never this computer's screens or cameras; the example's sequence playing)
Capture @('--screenshot', "$work/live.png", 'data/examples/live-set.mvp', '--live-video', "$work/tideline-live.mp4", '--trigger', 'liveSequenceOn', '--theme', 'nightcity', '--delay', '8000')
python -c "from PIL import Image; Image.open('$work/live.png').convert('RGB').save('$out/live.jpg', quality=88, optimize=True)"
# The User Guide's pictures of the same windows.
Copy-Item "$out/editor.png" 'docs/screenshots/editor.png' -Force
Copy-Item "$out/effects.png" 'docs/screenshots/effects-scopes.png' -Force
Copy-Item "$work/live.png" 'docs/screenshots/live.png' -Force
