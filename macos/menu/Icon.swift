// Build the Finder icon at all standard macOS scales without any downloaded assets.
import AppKit
let folder = URL(fileURLWithPath: CommandLine.arguments[1])
let mint = NSColor(srgbRed: 0.28, green: 1, blue: 0.80, alpha: 1)
let blue = NSColor(srgbRed: 0.08, green: 0.69, blue: 1, alpha: 1)
for base in [16, 32, 128, 256, 512] {
    for scale in [1, 2] {
        let n = base * scale
        let image = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: n, pixelsHigh: n,
            bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
            colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
        NSGraphicsContext.saveGraphicsState()
        let context = NSGraphicsContext(bitmapImageRep: image)!
        NSGraphicsContext.current = context
        context.cgContext.scaleBy(x: CGFloat(n)/1024, y: CGFloat(n)/1024)
        func rect(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat, _ r: CGFloat) -> NSBezierPath {
            NSBezierPath(roundedRect: NSRect(x:x,y:y,width:w,height:h), xRadius:r, yRadius:r)
        }
        let tile = rect(96, 96, 832, 832, 190)
        NSGradient(starting:NSColor(srgbRed:0.055,green:0.10,blue:0.21,alpha:1),
                   ending:NSColor(srgbRed:0.09,green:0.23,blue:0.35,alpha:1))!.draw(in: tile, angle: 65)
        let screen = rect(220, 324, 584, 420, 80)
        screen.lineWidth = 47
        NSColor.white.setStroke()
        screen.stroke()
        NSColor.white.setFill()
        rect(396, 221, 232, 43, 21).fill()
        for (i, height) in [78,161,284,119,207,87,48].enumerated() {
            let color = mint.blended(withFraction: CGFloat(i)/6, of: blue)!
            color.setFill()
            rect(CGFloat(297+i*64), 534-CGFloat(height)*0.5, 46, CGFloat(height), 23).fill()
        }
        NSGraphicsContext.restoreGraphicsState()
        let name = "icon_\(base)x\(base)" + (scale == 2 ? "@2x" : "") + ".png"
        try image.representation(using:.png, properties:[:])!.write(to: folder.appendingPathComponent(name))
    }
}
