# hypr-app-brightness

A Hyprland plugin that shows Chromium and Electron apps as bright as the rest of the desktop on an HDR monitor, with HDR still on in them.

On an HDR monitor, Hyprland draws ordinary windows at the brightness you set in `sdr_max_luminance`. Apps that manage color themselves, such as Chromium browsers and Electron apps, ask Hyprland how bright white is, and it always answers 203 nits. If your desktop is set to 500, those apps look dim beside everything else. This plugin answers with your `sdr_max_luminance`.

It also makes screenshots match the screen. Without it, windows that use HDR come out washed out in them, and translucent parts such as the bar come out lighter.

With it you no longer need `--disable-features=WaylandWpColorManagerV1`, the usual way around this, which also turns HDR video off.

## Install

With hyprpm:

```sh
hyprpm add https://github.com/davidbasilefilho/hypr-app-brightness
hyprpm enable hypr-app-brightness
```

Or build it yourself, with Hyprland's headers installed:

```sh
make
```

and load it from `hyprland.lua`, outside any `hl.on` handler:

```lua
hl.plugin.load("/path/to/hypr-app-brightness.so")
```

Build it again after each Hyprland update. A build made for another version refuses to load.

Apps that were already open pick up the change when you open them again.

## Good to know

- HDR video in these apps gets brighter too, since its white follows the desktop's. The closer `sdr_max_luminance` is to what your monitor can reach, the less room is left for highlights.
- Nothing changes in what you see from games that don't ask for this value, or from the rest of the desktop.
- In a screenshot, anything brighter than your desktop's white, such as HDR highlights, becomes white.
- Tested on Hyprland 0.57.2.

## Development

[mise](https://mise.jdx.dev) installs the tools and [hk](https://hk.jdx.dev) runs them before each commit.

```sh
mise install
mise run hooks
```

`mise run build`, `lint` and `fmt` run each step on its own.

## License

[Apache 2.0](LICENSE)
