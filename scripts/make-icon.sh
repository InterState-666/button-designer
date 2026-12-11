#!/bin/bash
# Rebuilds resources/app-icon/ButtonDesigner.icns from ButtonDesigner.svg.
# Run it after editing the SVG; the .icns is committed so normal builds need nothing extra.
# Uses only tools that ship with macOS 13+ (swift, iconutil).
set -euo pipefail
cd "$(dirname "$0")/../resources/app-icon"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
iconset="$work/ButtonDesigner.iconset"
mkdir "$iconset"

cat > "$work/render.swift" <<'SWIFT'
import AppKit
let args = CommandLine.arguments
guard let image = NSImage(contentsOfFile: args[1]) else { fatalError("cannot read \(args[1])") }
for spec in args.dropFirst(3) {           // "size:name" pairs
    let parts = spec.split(separator: ":")
    let px = Int(parts[0])!
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: px, pixelsHigh: px,
                               bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                               colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
    NSGraphicsContext.current?.imageInterpolation = .high
    image.draw(in: NSRect(x: 0, y: 0, width: px, height: px))
    NSGraphicsContext.restoreGraphicsState()
    try! rep.representation(using: .png, properties: [:])!
        .write(to: URL(fileURLWithPath: args[2] + "/" + parts[1]))
}
SWIFT

specs=()
for s in 16 32 128 256 512; do
    specs+=("$s:icon_${s}x${s}.png" "$((s * 2)):icon_${s}x${s}@2x.png")
done
swift "$work/render.swift" ButtonDesigner.svg "$iconset" "${specs[@]}"
iconutil -c icns "$iconset" -o ButtonDesigner.icns
cp "$iconset/icon_512x512@2x.png" ButtonDesigner.png
echo "Wrote resources/app-icon/ButtonDesigner.icns"
