# 19. 3D Scenes

You learn: 3D layers, the 3D editor, ready-made environments, models, the camera and its lens, framing shots, a
reference picture to copy a shot from, and the limits.

**Example project:** [retro-3d](../../data/examples/retro-3d.mvp)

## What's in it

- **One animation event** (18 seconds) with a **3D layer**: a robot walking round a gem among trees, PS1 style for
  9 seconds and then N64, with a title over it.

## 1. Open the 3D editor

1. Click the event, then **Compose Animation...** in its effects.
2. Pick the layer **world** in the list and click **Edit 3D...**. The editor shows the world from its own view.
3. Right-drag to look round, wheel to go closer, **Home** to see everything. Tick **Look through the scene's camera**
   on the **Scene** tab to see what the video shows.

![The 3D editor: objects on the left, the view with its tools, the Object and Scene tabs, and the limits line](../screenshots/edit-3d.png)

## 2. Move things

1. Click the gem to pick it. **W**, **E** and **R** switch between moving, turning and sizing it with the handles.
2. Drag the time bar, then move the gem: with **Record keyframes** on, it gets a key there, so it moves in the video.
3. **Ctrl+Z** undoes. **Apply** keeps the changes; **Cancel** drops them.

## 3. A ready-made environment

1. On the **Scene** tab, click **Pictures...** beside **Environment**.
2. Pick **Sunset beach** and click OK. The whole world is replaced (Undo brings the robot back).

![Environment pictures: 61 worlds to start from](../screenshots/environments.png)

## 4. Add a model

1. Click **Add** (with *model* in the list beside it), or pick an object and click **Model...** on the **Object** tab.
2. The model pictures open: choose the **characters** folder and pick a person.
3. Their **Animation** list plays walk, sprint, sit, wave and more.

## 5. Frame a shot

1. Pick the person. On the **Scene** tab, set **Lens** to *35 mm* and click **Medium**: the scene's camera now shows
   them from the waist up.
2. Set **Lens** to *85 mm* and click **Close** for a head-and-shoulders shot.
3. With two people, pick the one to look at, choose the other in **Over the shoulder of**, and click **Left** or
   **Right**: the camera looks past their shoulder. Long lenses (85 mm and up) work best.

## 6. Copy a shot from a picture

1. Click **Reference...** above the view and choose a still or a video of the shot you want.
2. It's laid faded over the view (a video follows the time bar). The slider sets how much shows; **✕** takes it away.
3. Move the camera and the objects until they line up with it, then **Use this view for the scene's camera**.

## 7. The limits

The line under the view shows what the scene uses: **Objects** (up to 1,024), **Triangles** (up to 65,536; shadows
count twice) and **Size** (up to 4 MB). It turns yellow, orange and red as it nears each.

## Lip sync in 3D

A talking person needs a mouth that opens with their voice: a small dark box on their head, its height bound to the
voice (see [Animation Scenes](../animation-scenes.md#3d-ps1-and-n64-style)). Untick **Drawn mouth** on the person so
the mouth drawn on their face doesn't show as well.

## Next

- [An Animated Short with Lip Sync](17-animated-short.md)
- [Animation Scenes: 3D](../animation-scenes.md#3d-ps1-and-n64-style) in the guide.
