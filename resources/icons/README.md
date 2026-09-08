# App icon

`gmk104.svg` — the source (512x512 viewBox), the "Underglow Keycap"
concept: a cherry-profile keycap engraved "GMK 104" with a blue glow
from below (`#5b8cff`, the same accent color used in
`resources/qml/Theme.qml`), the glow silhouette shaped like an MX
switch stem cross.

## Rebuilding the `.icns` (macOS)

There's no system SVG renderer with filter support (blur/gradient) in
this environment, so rasterization goes through headless Chrome
instead of `sips` (which doesn't render this SVG at all) or
`qlmanage`:

```bash
"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" \
  --headless --disable-gpu --no-sandbox \
  --screenshot=/tmp/gmk_icon_1024.png \
  --window-size=1024,1024 --default-background-color=00000000 \
  --force-device-scale-factor=1 \
  "file://$(pwd)/resources/icons/gmk104.svg"

ICONSET=/tmp/gmk.iconset
rm -rf "$ICONSET" && mkdir -p "$ICONSET"
for spec in "16 icon_16x16.png" "32 icon_16x16@2x.png" "32 icon_32x32.png" \
            "64 icon_32x32@2x.png" "128 icon_128x128.png" "256 icon_128x128@2x.png" \
            "256 icon_256x256.png" "512 icon_256x256@2x.png" \
            "512 icon_512x512.png" "1024 icon_512x512@2x.png"; do
  size=$(echo "$spec" | cut -d' ' -f1); name=$(echo "$spec" | cut -d' ' -f2)
  sips -z "$size" "$size" /tmp/gmk_icon_1024.png --out "$ICONSET/$name" >/dev/null
done
iconutil -c icns "$ICONSET" -o resources/icons/gmk104.icns
```

The raster's corners are transparent (not filled — `rx=112` in the
SVG defines the shape itself) — this is deliberate: the file is built
directly via `iconutil`, not through the Xcode Asset Catalog/Icon
Composer, so macOS doesn't apply its automatic system mask (rounding +
highlight) — it has to be drawn into the SVG itself, which is already
done.

## Windows

`gmk104.ico` is built from `gmk104-1024.png` via Pillow
(`Image.save(..., sizes=[(16,16),(24,24),(32,32),(48,48),(64,64),(128,128),(256,256)])`)
— seven embedded sizes in one ICO. Wired into the executable via
`app/resources/win/app_icon.rc` + `target_sources()` in
`app/CMakeLists.txt` (the `WIN32` branch, mirroring
`MACOSX_BUNDLE_ICON_FILE` for APPLE) — compiled into a resource by
`windres`/`rc` at link time.

## Linux

The PNG for the `.desktop`/AppImage is the same `gmk104-1024.png`,
used as-is in the release CI (`.gitlab-ci.yml`, job `package:linux`).
