# 20. Plugins

You learn: turning plugins on, running one, plugin tabs, and where to start writing your own.

**Example project:** [cutting-to-the-beat](../../data/examples/cutting-to-the-beat.mvp)

## 1. Turn one on

1. **Tools > Plugins > Manage Plugins...**. Every plugin starts off.
2. Tick **Music Video in One Click** and click Close.

![Manage Plugins: tick a plugin to turn it on](../screenshots/plugins.png)

## 2. Run it

1. **Tools > Plugins > Music Video in One Click...**.
2. Set **Look** to *Restless* and **Cut every** to *2 beats*, then click OK.
3. A new track on top is cut on the song's beats, with a look rolled over it. Play it.
4. **Ctrl+Z** takes the whole thing away in one step. Run it again with another **Seed** for another cut.

## 3. A plugin tab

1. In **Manage Plugins**, tick **Beat Cutter**.
2. A **Beat Cutter** tab appears beside Editor, Live and Deliver, with its commands and what they report.
3. Untick it to take the tab away.

## 4. Your own

A plugin is a folder with `plugin.json` (its name and form) and a JavaScript file (what it does), using the same
commands as [AI Control](../ai-control.md). **Tools > Plugins > Open Plugins Folder** opens where yours go;
[Writing a plugin](../plugins.md#writing-a-plugin-a-first-one-step-by-step) walks through a first one.

## Next

- [Plugins](../plugins.md) in the guide: every bundled plugin and the reference.
