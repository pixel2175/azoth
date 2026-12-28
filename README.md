# Azoth

A Wayland compositor based on wlroots.

Windows are arranged in scrolling columns, similar to niri.

## Build

```sh
make
sudo make install
```

**Dependencies:**

- Meson
- Ninja
- wlroots 0.20
- Wayland
- wayland-protocols
- xkbcommon
- libinput
- xcb and xcb-icccm (for XWayland)
- ckdl (automatically downloaded by Meson if not installed)

## Configure

The configuration syntax follows niri's KDL-based approach. See `config.kdl` for all available settings and their default values.

## Credits

Derived from dwl, dwm, tinywl, and sway. See `licenses/` for the respective licenses.
