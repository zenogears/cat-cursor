# Cat Cursor for Linux

Your mouse pointer, replaced by a little cat that runs after your mouse. Or a fox. Or a bunny.

![Characters running and talking](docs/demo.gif)

This is a Linux-only fork of [Cat Cursor](https://github.com/brocketdesign/cat-cursor) by brocketdesign. The characters, their moves, the shader, the sounds and most translations come from there. For a Mac or Windows PC, use the original.

*По-русски: курсор мыши превращается в кота, который бегает за мышью. Это форк только для Linux: сеанс X11 или KDE Plasma 6 на Wayland. Программа говорит по-русски, если система на русском.*

## Video

![A black cat runs to a file, opens its menu, drags a copy and plays with yarn](docs/concept.gif)

The first 16 seconds. [Download the whole video](https://github.com/zenogears/cat-cursor/raw/linux/docs/concept.mp4) (1:35, 5 MB, with sound); GitHub does not play it in the browser. It shows the "Cat cursor" concept, not this app. The original project names [the concept by bitan paul](https://x.com/bitan_builds/status/2136065279038029899) as its inspiration.

## Install

Build the package (see below), then:

```sh
sudo apt install ./build/cat-cursor_*.deb
```

Start **Cat Cursor** from the menu, or run `cat-cursor`. Its icon sits in the tray. `cat-cursor --background` starts it without the window, and Ctrl-Alt-Shift-C turns the cat on or off.

## What it needs

- **An X11 session, or KDE Plasma 6 on Wayland** (new, see below). Other Wayland desktops don't work: they don't let a program follow the mouse everywhere or hide its arrow. For Hyprland there is [somebody else's port](https://github.com/brocketdesign/cat-cursor/pull/10).
- **OpenGL 3.3.** Without a graphics card it works through Mesa, more slowly.
- A compositor is optional. With one, the cat has soft edges, a shadow and adjustable opacity. Without one (plain awesome, i3, openbox) its window is cut to the cat's outline.

The app never goes online. It listens for mouse buttons and scrolling everywhere, and notices *that* a key was pressed (to step aside while you type), never which one. If it crashes, X11 brings your arrow back by itself.

### KDE Plasma on Wayland

A small script inside KWin tells the cat where the mouse is, and a cursor theme with an empty arrow hides the arrow. The rest of the pointers come from your own theme. Nothing has to be rebuilt when Plasma is updated. What is different from X11:

- The cat can't see clicks, scrolling or typing in other windows, so it doesn't tap, pull, roll or step aside. The yarn can still be dragged.
- The dot also shows under text and hand pointers.
- X11 programs (through Xwayland) that were already running keep their own arrow. So may programs in a sandbox.
- If the cat crashes, a helper gives the arrow back. If the helper is killed too, the arrow returns when the cat starts again or at the next login.

It was tested with KWin 6.6 in a window and off screen, not yet in a complete Plasma session.

## What it does

![Every reaction](docs/reactions.png)

It taps where you click, pulls when you drag, rolls when you scroll, talks when the volume changes, purrs on a gentle shake and falls over on a hard one. Only the plain arrow is hidden: the text, hand and resize pointers stay.

![Batting yarn, stalking a wind-up mouse, swatting a feather, hugging a plush fish](docs/toys.png)

Left alone, it plays with a toy of your choice and then falls asleep.

![The built-in characters](docs/characters.png)

Change the colours, pattern, eyes, ears, tail and accessories, use any emoji or your own picture, or press **Surprise me**.

![The settings](docs/settings.png)

Not here yet: the six superheroes from the Mac version.

## Build it

```sh
sudo apt install build-essential debhelper pkgconf libcairo2-dev libegl-dev libgl-dev libopengl-dev \
  libx11-dev libxcursor-dev libxext-dev libxfixes-dev libxi-dev libxrandr-dev libwayland-dev \
  python3-gi python3-gi-cairo gir1.2-gtk-3.0
make deb        # the package, in build/
make run        # or start it from this folder
make test       # checks that need no screen
```

| File | What's in it |
|---|---|
| `app/cat-cursor` | Settings window, tray icon, saved settings (Python, GTK 3) |
| `src/main.cpp` | The engine: the loop that moves the cat, and its messages with the app |
| `src/desktop.h` | What the engine needs from a desktop |
| `src/x11.cpp` | Windows, mouse, pointer and desktop on X11 |
| `src/wayland.cpp` | The same for KDE Plasma on Wayland |
| `app/plasma` | Talks to KWin, hides the arrow and gives it back |
| `src/animation.h` | The moves and the toys |
| `src/rig.h`, `src/render.cpp`, `src/cat.frag.inc` | The bones and the GPU drawing |
| `src/follower.h` | Reactions to the mouse |
| `src/draw.cpp` | Speech bubble, hearts, toys, emoji characters |
| `Languages/` | One file per language, see [how to translate](Languages/README.md) |
| `tools/sound.py` | Makes every sound |

Settings and your own characters are in `~/.config/cat-cursor`. `styles.json` uses the Mac version's field names.

## License

The original project was published [without a license](https://github.com/brocketdesign/cat-cursor/issues/9), so its author keeps all rights to that part.
