# Nabbshot

Screenshots and screen recordings for Windows: take one, draw on it, paste it. One small program, nothing to install, no account, and free.

![Drawing on a shot](assets/Nabbshot.png)

- **Draw on it** before it's even saved: arrows, text, numbers, blur, spotlight, a magnifier, an eraser
- **Record** an area, a window or the screen as a video or GIF, then trim it and squeeze it into 10 MB
- **Long pages** joined into one picture while you scroll
- **Copy text** and QR codes out of a picture, and hide e-mails, phone and card numbers in one press
- **Backdrops**, **pins** that stay on top, a **colour picker**, and **buttons of your own** that do several steps at once
- **Everything stays on your computer.** The one exception is translating the words in a shot, which is off until you turn it on

## Get it

1. Download `Nabbshot.exe` from the [newest release](https://github.com/N0lSES/Nabbshot/releases/latest) and open it. Keep it wherever you like. (Windows may warn about a program it hasn't seen: **More info → Run anyway**.)
2. It asks whether to use **Print Screen**, then sits by the clock.
3. Press **Print Screen**. The screen freezes: drag a box, or click a window.
4. Draw on it if you like, then **Copy** (Enter), **Save** (Ctrl+S) or **Pin** (F3).

To update, quit it (right-click it by the clock) and put the new one in its place. To remove it, turn off **Start with Windows** in its settings, quit it, and delete the file.

## Shortcuts

| Keys | What it does |
| --- | --- |
| Print Screen | Choose an area |
| Alt + Print Screen | The window you're in |
| Shift + Print Screen | The whole screen |
| Ctrl + Print Screen | The same area as last time |
| Ctrl + Shift + R | Record: starts and stops it (browsers use these keys too, so change them if you miss that) |

All of these can be changed in Settings, along with a scrolling capture, taking a colour, a timer, pinning the last shot, opening your shots, and up to six buttons of your own that do several steps with one press.

While choosing: **C** copies the colour under the pointer, the **wheel** picks a part of a window, and the **arrow keys** move by one pixel.

While drawing: **V** move, **P** pen, **L** line, **A** arrow, **R** box, **O** circle, **H** highlighter, **T** text, **N** numbers, **U** ruler, **B** blur, **X** pixelate, **E** eraser, **S** spotlight, **M** magnify, **K** cut out a strip. **W** copies text out of the picture, **I** hides private details, and **G** sets the shot on a backdrop. The wheel changes the thickness, **Ctrl+Z** undoes, and a right-click starts over.

## Long pages and recordings

**Scroll**, in the bar at the top, joins a page that's longer than the screen: scroll it yourself, or let Nabbshot do it.

**Record** makes a video or GIF of an area, a window or the screen, with PC sound and your microphone. Ctrl + Shift + R starts and stops it, rings show where you click, and shortcuts you press can be shown (never what you type). Afterwards you trim it, choose how big it may be, and copy or save it. Recordings go in `Videos\Nabbit\Nabbshots`, and the untrimmed one is kept for a day.

![Trimming a recording](assets/recording.png)

## After a shot

A small preview comes up in the corner. Drag it into a chat or a folder, or edit, save or pin it. Pinned shots stay on top of everything: drag to move, wheel to resize, Ctrl + wheel to see through.

Shots go in `Pictures\Nabbit\Nabbshots` as lossless WebP: exactly the same picture as a PNG, in about half the space. PNG and JPG are in Settings.

What you only copy or pin waits in `Temp Copies` in there for 30 minutes, in case you want it after all, and is then deleted.

**Your shots** (in the menu by the clock) has them all: favourites, collections, search by the words in them, and comparing two.

![Your shots](assets/shots.png)

## Translating

Turn it on in Settings, then press **W** on a shot and **Translate**. The words, never the picture, are sent to [MyMemory](https://mymemory.translated.net), a free service.

## With Nabbit

It works by itself. If you also have [Nabbit](https://github.com/N0lSES/Nabbit), a media toolbox, it can send shots and clips to your friends there, and open them in Nabbit's Trimmer and Converter.

## Needs

Windows 10 (2004 or later) or 11, 64-bit. Settings are in `%APPDATA%\Nabbit\Nabbshot`.

## Build

`cmake -B build -A x64`, then `cmake --build build --config Release` with Visual Studio 2022. GPL-3.0; see [NOTICES](NOTICES.md) for what it's built with.
