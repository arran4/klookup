# KLookup icon sources

The open book and magnifying glass form an original KLookup identity. The blue /
turquoise tile and white book provide a consistent silhouette across light and
dark desktops. The monochrome variant uses KDE's `ColorScheme-Text` class and
`currentColor` so symbolic-icon consumers can recolor it.

All SVG sources and generated PNGs in this directory are dedicated to the public
domain under **CC0-1.0**. Created for KLookup in 2026. No third-party artwork,
trademarks, fonts or generated photo assets are included. License:
https://creativecommons.org/publicdomain/zero/1.0/legalcode

Edit `scalable/apps/org.kde.klookup.svg`, then regenerate each PNG using librsvg:

```sh
for size in 16 22 24 32 48 64 128 256; do
    mkdir -p "icons/${size}x${size}/apps"
    rsvg-convert -w "$size" -h "$size" \
        icons/scalable/apps/org.kde.klookup.svg \
        -o "icons/${size}x${size}/apps/org.kde.klookup.png"
done
```

CMake installs the set into hicolor. The app embeds the scalable primary and a
256px PNG fallback, so running from the build tree needs no theme installation.
The stable icon name is `org.kde.klookup` in windows, launcher, notifications
and KRunner. The tray instead uses the embedded symbolic variant recoloured
from the active Qt palette with a contrasting keyline. A tray host can use a
different colour scheme from the application; the keyline keeps the raster
icon visible on either light or dark panels. The installed symbolic SVG also
retains the KDE current-colour stylesheet for theme consumers. An embedded
256px raster mask generated from the same symbolic SVG is the source of the
tray pixmaps, including on Qt installations without the SVG icon engine.
This keeps the symbolic shape rather than flattening the launcher tile into
a monochrome square. The tray icon updates on palette changes.

Regenerate the embedded symbolic mask whenever its SVG source changes:

```sh
inkscape icons/symbolic/apps/org.kde.klookup-symbolic.svg \
    --export-width=256 --export-height=256 \
    --export-filename=icons/symbolic/apps/org.kde.klookup-symbolic.png
``` The desktop-file identity is the same on Wayland.

Actions use standard themed icons: `edit-find`, `internet-web-browser`,
`list-add` (load more), `window-new`, `document-open-recent`, `edit-clear`,
`window-close`, `configure`, and `dialog-password`. Existing KDE standard actions
keep their theme icons; future feature actions should use these names rather than
bundling replacement system artwork. No AppStream file currently exists.

Automated verification checks installed paths/dimensions and embedded-icon
rendering at small/HiDPI sizes. Final light/dark tray/taskbar appearance and
Wayland desktop identity should also be inspected in a Plasma session.

The generated Qt resource object targets explicitly enable position-independent
code because the static core and its resources are linked into provider modules.
This also supports address/undefined sanitizer builds without relocation errors.
