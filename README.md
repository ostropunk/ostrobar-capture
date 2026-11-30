# ostrobar-capture

A Hyprland plugin: layers with Hyprland's layer rule `no_screen_share` are **left out** of screen
captures, instead of drawn over with a black box. Made for [ostrobar](https://github.com/ostropunk/ostrobar)
(its bar and notifications out of your recordings and screen shares), but it works for any layer.

Screenshots, recordings and screen sharing (OBS, calls, browsers, grim, gpu-screen-recorder) all
get their picture from Hyprland. For a monitor, Hyprland copies what's on the screen and paints
black over the layers marked `no_screen_share`. With this plugin, while such a layer is on the
captured monitor, the frame for the capture is drawn anew without those layers: Hyprland's own
path for workspace captures, used for the whole monitor. You keep seeing them; the capture doesn't.

- Costs nothing while no capture runs, or no marked layer is on the captured monitor. While one
  is: one extra frame drawn per captured frame.
- Windows marked `no_screen_share` keep their black box, as without the plugin.
- Only captures that go through Hyprland: the portal (OBS, calls, browsers, `gpu-screen-recorder -w portal`)
  and screencopy (grim). `gpu-screen-recorder -w <monitor>` and `-w region` read the screen directly
  (KMS): Hyprland never sees them, so marked layers are in those recordings, plugin or not.
- A region of a monitor (`grim -g`, an area screenshot) stays Hyprland's own: the black box.
- It's built against the installed Hyprland's headers, so it's rebuilt after every Hyprland update.
  Loaded into a newer Hyprland before that, it says so in a short note and stays out; nothing breaks.

## With ostrobar

`./install.sh --capture` (or the install button in the capture card, and All settings → Captures)
builds it, adds its load line to `hyprland.lua`, and from then on the bar builds it again whenever
Hyprland was updated. ostrobar's `"captures": { "noBar": true, "noNotifications": true }` (the
switches "No bar in captures", "No notifications in captures") set the layer rules; this plugin makes
those layers drop out of captures instead of turning black.

## Use

```sh
make                                   # → ostrobar-capture.so
hyprctl plugin load "$PWD/ostrobar-capture.so"
```

```lua
-- which layers: e.g. ostrobar's bar (ostrobar sets this itself, from its settings)
hl.layer_rule({ name = "ostrobar-no-capture", match = { namespace = "^ostrobar$" }, no_screen_share = true })
```

Needs: Hyprland's headers (Arch: in the `hyprland` package), a C++ compiler, `make`, `pkg-config`.

## Licence

MIT, as ostrobar.
