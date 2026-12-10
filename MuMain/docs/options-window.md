# Options Window and Config

Behaviour changes that landed in PR
[#335](https://github.com/sven-n/MuMain/pull/335) for the options window
and the `config.ini` it writes to.

For the camera architecture see [`camera-system.md`](camera-system.md).

The item explanation window supports arbitrary resized window widths, including
1366, 1920 and 2560 pixels. It uses the nearest smaller legacy layout, with a
minimum layout below 800 pixels, so opening item help at a nonstandard resolution
does not divide by zero.

Keyboard presses are retained until the next game frame. A quick tap of an
inventory, map, or other shortcut is recognized even when SDL receives the key
press and release between two rendered frames. Losing focus clears pending
presses so they do not fire after returning to the game.

Shop confirmation text wraps within the available lines without displaying
uninitialized trailing characters. Release builds hide internal shop packet
identifiers and script-version diagnostics.

---

## Typography settings, bindings and frame capture

The single 440 × 398 reference-pixel panel has four tabs: Display, Audio & interface,
Controller & haptics, and Button mapping. The last one is hidden on touch-only
targets. Sliders have separate readouts; changes preview immediately but one
continuous drag commits once on release, focus loss or closing the window.

**UI font size** selects compact, standard (default), or large. Four independent
roles share bundled Liberation Sans and regional Noto Sans CJK outlines; the
legacy MU Grid 16 atlas is used only when an outline is missing. At 1440p the
standard auxiliary / body / heading / banner line boxes are 23 / 26 / 29 / 38
device pixels. Text is rasterized at the destination size, including smaller fits
for bounded button labels. Cached widget fonts keep their identities when the
preset changes; chat, text boxes, descriptions and tooltips remeasure their lines.
See [font packaging and size tables](game-ui-pixel-font.zh-CN.md) and [native
frame comparisons](typography-framebuffer.zh-CN.md).
The default two-column F1 card is 264 × 119 reference pixels. Its three groups
cover all 25 shortcuts without covering the chat log. The arrows, wheel,
PageUp/PageDown and shoulder buttons change cards. Keys and actions are separate.
At 1440p in simplified Chinese the first card occupies about 52% of the classic
single column's area (computed from the original row layout and the bundled
glyph advances, not estimated from an unavailable field screenshot).

FPS presets are built from all SDL display modes of the monitor containing the window,
including dual-mode panels; the current refresh and hardware maximum need not be identical.
A 143.98 Hz device lists 144, not 165/180; a 240 Hz device lists both 180 and 240.
Moving monitors updates the choices and effective rate even with vsync off.
A temporarily unavailable fixed preference is retained for the return move.

In Button mapping, navigate with the D-pad or left stick, then confirm (or click)
a row and release the opening button. The next control is captured; a conflict
swaps the two actions. Escape, the Guide button, or a right click cancels.
Without a controller a badge picker lets you configure all 16 actions in advance.

Print Screen queues a request. Only a fully drawn login, character or game frame
consumes it, after immediate work has been submitted and before the SDL swap.
The log is written after the JPEG succeeds, so it is not part of its own screenshot.

Native 2560 × 1440 framebuffer examples on the plain acceptance background:
[display settings](images/options-display-1440p.png),
[button mapping](images/options-bindings-1440p.png),
and the [shortcut card](images/shortcut-card-1440p.png).

### Repeat the real-framebuffer checks

Build the native client with `-DENABLE_FRAMEBUFFER_CAPTURE_TESTS=ON`. On a Linux
host with Mesa EGL and Pillow, run from the checkout (substitute the client path):

```sh
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 \
  python3 MuMain/tests/ui/options_framebuffer_probe.py /path/to/build/src/Main --full
```

This launches the actual client for all 15 bundled locales at six resolutions
from 800 × 600 to 3840 × 2160, operates settings with pointer input and checks
each of ten rendered states against the client's JPEG, including every F1 shortcut
card. At zh-CN 1440p it also holds the pointer-speed and vibration sliders for
96 frames each, checking that stable label pixels and the configuration file
stay unchanged throughout a drag while the live value changes. It uses a plain clear color in place
of licensed scene models/textures. It is not a hardware-controller, window-manager
multi-monitor or full live-game test.

## What changed

The options window is now **the same window in every scene** (login,
character select, gameplay) - it shares one layout, one apply path, and one
backing config object. There is no separate per-scene options dialog.

What was added on top of that:

- **Resolution and windowed/fullscreen toggle apply without restarting.**
  Switch them at any time from the options window.
- **Volume and render-level sliders round to the nearest level** instead of
  truncating, so the slider endpoints actually reach 0 (mute) and the
  configured maximum.
- **Resolution combo-box clicks no longer leak through** to the checkboxes
  behind the dropdown.
- **Resolution changes go through SDL** (PR
  [#530](https://github.com/sven-n/MuMain/pull/530)), which makes the live
  apply actually work in windowed mode on Windows. Windowed resizes re-center
  the window on the display. Fullscreen picks the closest real display mode
  (or borderless desktop when nothing matches), and the combo and
  `config.ini` record the mode that actually resulted, not the one requested.

## What it stores in `config.ini`

Standalone clients write next to the executable as `config.ini`. The local
launcher instead keeps each player's settings in `Data/Keys/game-config.ini`,
so changing options does not invalidate the installation's file checks.
UTF-8 configuration files may include a byte-order mark on Linux and mobile
platforms. Their first section and Unicode values remain readable when another
setting is saved.

New configurations start fullscreen; existing saved window preferences are
preserved. On Windows, startup and live fullscreen changes both use borderless
fullscreen desktop mode rather than exclusive fullscreen. Entering the game,
switching to the desktop, and exiting therefore do not renegotiate the physical
display mode or trigger monitor brightness/picture-mode changes.

The options window writes to these sections:

- `[Window]` - width, height, windowed flag.
- `[Graphics]` - render levels. `[Render]` stores the frame-rate policy and vsync.
- `[Audio]` - volumes.
- `[UI]` - UI language (`Locale`) and pixel font size (`FontSize`: 0/1/2).
- `[Login]` - the remembered-credential keys (`RememberMe`,
  `SavePassword`, `EncryptedUsername`, `EncryptedPassword`); see
  "Remembering login credentials" below.
- `[CONNECTION SETTINGS]` - ConnectServer address, port, `AccountPortalUrl` (section name is case-sensitive and contains a space).
- `[Camera]` - orbital wheel-zoom radius (`Zoom`). **New in this PR**, the
  only key the camera rework added.

Missing keys fall back to compile-time defaults from
`../src/source/Data/GameConfig/GameConfigConstants.h`. If `config.ini` doesn't exist,
it's created the first time anything calls `Save()`.

## Remembering login credentials

The login screen has two separate checkboxes:

- **Remember Username** - fills in your account name next time. Safe to leave
  on; only the username is stored.
- **Remember Password** - also stores the password. Because a saved password
  lets anyone using the same computer log into your account, ticking it opens a
  confirmation dialog first; the box only stays ticked if you accept it. Leave
  this off on shared machines (e.g. an internet cafe).

Editing the account or password field clears any stored credentials and turns
Remember Password back off, so an out-of-date password is never left behind.

Stored credentials are obfuscated (not plaintext) and tied to the current
machine and user account, so copying `config.ini` to another machine does not
reveal them. This is protection against a casual reader of the file, not a
determined attacker - which is why saving the password is opt-in.
