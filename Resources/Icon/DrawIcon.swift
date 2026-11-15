// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 the SoundCompas contributors. See LICENSE.
// Renders the SoundCompas application / plug-in icon.
// Usage: swift DrawIcon.swift <output.png> [size]
//
// Concept: a black half-rack GS sound module seen from the front - amber dot-matrix LCD with the
// part number and the 16-part level bars, a VALUE jog dial and a power LED - floating on a dark
// glass tile with a warm backlight glow. Original artwork; no third-party logos or trademarks.
import AppKit
import CoreGraphics

let args = CommandLine.arguments
let outPath = args.count > 1 ? args[1] : "icon_1024.png"
let size = args.count > 2 ? Int(args[2]) ?? 1024 : 1024

func rgb(_ hex: UInt32, _ a: CGFloat = 1) -> CGColor {
    CGColor(red: CGFloat((hex >> 16) & 0xff) / 255, green: CGFloat((hex >> 8) & 0xff) / 255, blue: CGFloat(hex & 0xff) / 255, alpha: a)
}

let cs = CGColorSpaceCreateDeviceRGB()
guard let ctx = CGContext(data: nil, width: size, height: size, bitsPerComponent: 8, bytesPerRow: 0, space: cs,
                          bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { fatalError("no context") }
let scale = CGFloat(size) / 1024
ctx.scaleBy(x: scale, y: scale)
ctx.translateBy(x: 0, y: 1024)
ctx.scaleBy(x: 1, y: -1)           // top-left origin
ctx.setShouldAntialias(true)
ctx.interpolationQuality = .high

func rrect(_ r: CGRect, _ rad: CGFloat) -> CGPath { CGPath(roundedRect: r, cornerWidth: rad, cornerHeight: rad, transform: nil) }
func fill(_ p: CGPath, _ c: CGColor) { ctx.addPath(p); ctx.setFillColor(c); ctx.fillPath() }
func stroke(_ p: CGPath, _ c: CGColor, _ w: CGFloat) { ctx.addPath(p); ctx.setStrokeColor(c); ctx.setLineWidth(w); ctx.strokePath() }
func linear(_ p: CGPath, _ colors: [CGColor], _ locs: [CGFloat], from a: CGPoint, to b: CGPoint) {
    ctx.saveGState(); ctx.addPath(p); ctx.clip()
    let g = CGGradient(colorsSpace: cs, colors: colors as CFArray, locations: locs)!
    ctx.drawLinearGradient(g, start: a, end: b, options: [.drawsBeforeStartLocation, .drawsAfterEndLocation])
    ctx.restoreGState()
}
func radial(_ p: CGPath?, center: CGPoint, radius: CGFloat, _ colors: [CGColor], _ locs: [CGFloat]) {
    ctx.saveGState()
    if let p = p { ctx.addPath(p); ctx.clip() }
    let g = CGGradient(colorsSpace: cs, colors: colors as CFArray, locations: locs)!
    ctx.drawRadialGradient(g, startCenter: center, startRadius: 0, endCenter: center, endRadius: radius, options: [])
    ctx.restoreGState()
}
func shadow(_ blur: CGFloat, _ dy: CGFloat, _ c: CGColor) { ctx.setShadow(offset: CGSize(width: 0, height: -dy), blur: blur, color: c) }
func noShadow() { ctx.setShadow(offset: .zero, blur: 0, color: nil) }

// ---- tile (macOS grid: 824 x 824 body with 100 px margin) ----
let tileRect = CGRect(x: 100, y: 100, width: 824, height: 824)
let tile = rrect(tileRect, 186)
ctx.saveGState()
shadow(30, 18, rgb(0x000000, 0.55))
fill(tile, rgb(0x111214))
ctx.restoreGState()
linear(tile, [rgb(0x24262b), rgb(0x0e0f11), rgb(0x060607)], [0, 0.55, 1], from: CGPoint(x: 512, y: 100), to: CGPoint(x: 512, y: 924))
// warm backlight glow behind the module
radial(tile, center: CGPoint(x: 470, y: 560), radius: 470, [rgb(0xff9a1f, 0.30), rgb(0xff8a10, 0.10), rgb(0xff8a10, 0)], [0, 0.45, 1])
// glass sheen
ctx.saveGState(); ctx.addPath(tile); ctx.clip()
let sheen = CGMutablePath()
sheen.move(to: CGPoint(x: 100, y: 100)); sheen.addLine(to: CGPoint(x: 924, y: 100)); sheen.addLine(to: CGPoint(x: 924, y: 330))
sheen.addCurve(to: CGPoint(x: 100, y: 420), control1: CGPoint(x: 640, y: 380), control2: CGPoint(x: 360, y: 300))
sheen.closeSubpath()
linear(sheen, [rgb(0xffffff, 0.10), rgb(0xffffff, 0.0)], [0, 1], from: CGPoint(x: 512, y: 100), to: CGPoint(x: 512, y: 420))
ctx.restoreGState()
stroke(rrect(tileRect.insetBy(dx: 1.5, dy: 1.5), 185), rgb(0xffffff, 0.10), 3)

// ---- the module ----
let body = CGRect(x: 168, y: 352, width: 688, height: 330)
ctx.saveGState()
shadow(40, 26, rgb(0x000000, 0.85))
fill(rrect(body, 34), rgb(0x0b0c0e))
ctx.restoreGState()
linear(rrect(body, 34), [rgb(0x2f3136), rgb(0x16171a), rgb(0x0a0a0c)], [0, 0.35, 1], from: CGPoint(x: 512, y: body.minY), to: CGPoint(x: 512, y: body.maxY))
// brushed lines
ctx.saveGState(); ctx.addPath(rrect(body, 34)); ctx.clip()
var y = body.minY + 4
var seed: UInt32 = 8850
while y < body.maxY {
    seed = seed &* 1664525 &+ 1013904223
    let a = 0.015 + CGFloat(seed >> 24) / 255.0 * 0.03
    ctx.setFillColor(rgb(0xffffff, a)); ctx.fill(CGRect(x: body.minX, y: y, width: body.width, height: 1.2))
    y += 3
}
ctx.restoreGState()
stroke(rrect(body.insetBy(dx: 1.5, dy: 1.5), 33), rgb(0xffffff, 0.14), 2.5)
// top highlight
ctx.setFillColor(rgb(0xffffff, 0.22)); ctx.fill(CGRect(x: body.minX + 40, y: body.minY + 3, width: body.width - 80, height: 2))

// ---- LCD ----
let bezel = CGRect(x: 206, y: 392, width: 430, height: 250)
fill(rrect(bezel, 18), rgb(0x040405))
stroke(rrect(bezel.insetBy(dx: 1, dy: 1), 18), rgb(0x34363b), 2)
let lcd = bezel.insetBy(dx: 16, dy: 16)
linear(rrect(lcd, 6), [rgb(0x3a2106), rgb(0x1c0e02)], [0, 1], from: CGPoint(x: lcd.midX, y: lcd.minY), to: CGPoint(x: lcd.midX, y: lcd.maxY))
radial(rrect(lcd, 6), center: CGPoint(x: lcd.midX, y: lcd.midY), radius: 260, [rgb(0x5a3208, 0.9), rgb(0x2a1604, 0)], [0, 1])

let lit = rgb(0xffbb4d), ghost = rgb(0xffbb4d, 0.055)
func dot(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ on: Bool, h: CGFloat? = nil) {
    let r = CGRect(x: x, y: y, width: w, height: h ?? w)
    if on {
        ctx.saveGState(); shadow(min(w, h ?? w) * 1.4, 0, rgb(0xffa21f, 0.9))
        ctx.setFillColor(lit); ctx.fill(r); ctx.restoreGState()
    } else { ctx.setFillColor(ghost); ctx.fill(r) }
}
// "A01" in a 5x7 dot font
let glyphs: [Character: [UInt8]] = ["A": [0x7E, 0x11, 0x11, 0x11, 0x7E], "0": [0x3E, 0x51, 0x49, 0x45, 0x3E], "1": [0x00, 0x42, 0x7F, 0x40, 0x00]]
var gx = lcd.minX + 20
for ch in "A01" {
    let cols = glyphs[ch]!
    for c in 0..<5 { for r in 0..<7 { dot(gx + CGFloat(c) * 9.5, lcd.minY + 18 + CGFloat(r) * 9.5, 7.6, (cols[c] >> UInt8(r)) & 1 == 1) } }
    gx += 6 * 9.5
}
// instrument line: "PIANO" in small dots
let small: [[UInt8]] = [[0x7F, 0x09, 0x09, 0x09, 0x06], [0x00, 0x41, 0x7F, 0x41, 0x00], [0x7E, 0x11, 0x11, 0x11, 0x7E], [0x7F, 0x04, 0x08, 0x10, 0x7F], [0x3E, 0x41, 0x41, 0x41, 0x3E]]
for (i, cols) in small.enumerated() {
    for c in 0..<5 { for r in 0..<7 { dot(lcd.minX + 214 + CGFloat(i) * 33 + CGFloat(c) * 5.4, lcd.minY + 24 + CGFloat(r) * 5.4, 4.4, (cols[c] >> UInt8(r)) & 1 == 1) } }
}
// 16-part bar graph
let levels: [Int] = [9, 13, 7, 11, 5, 14, 10, 6, 12, 8, 15, 9, 4, 11, 7, 10]
let barX = lcd.minX + 20, barBase = lcd.maxY - 16, segH: CGFloat = 8.4
for i in 0..<16 {
    for s in 0..<15 {
        let x = barX + CGFloat(i) * 22.8
        dot(x, barBase - CGFloat(s + 1) * segH, 16.0, s < levels[i], h: 5.6)
    }
}
// separator line
ctx.setFillColor(rgb(0xffbb4d, 0.35)); ctx.fill(CGRect(x: lcd.minX + 14, y: lcd.minY + 72, width: lcd.width - 28, height: 2))
// glass on the LCD
ctx.saveGState(); ctx.addPath(rrect(lcd, 6)); ctx.clip()
let lg = CGMutablePath()
lg.move(to: CGPoint(x: lcd.minX, y: lcd.minY)); lg.addLine(to: CGPoint(x: lcd.minX + lcd.width * 0.6, y: lcd.minY))
lg.addLine(to: CGPoint(x: lcd.minX + lcd.width * 0.25, y: lcd.maxY)); lg.addLine(to: CGPoint(x: lcd.minX, y: lcd.maxY)); lg.closeSubpath()
linear(lg, [rgb(0xffffff, 0.12), rgb(0xffffff, 0.0)], [0, 1], from: CGPoint(x: lcd.minX, y: lcd.minY), to: CGPoint(x: lcd.minX + 200, y: lcd.maxY))
ctx.restoreGState()

// ---- VALUE jog dial ----
let jc = CGPoint(x: 748, y: 497), jr: CGFloat = 86
ctx.saveGState(); shadow(18, 8, rgb(0x000000, 0.9))
fill(CGPath(ellipseIn: CGRect(x: jc.x - jr - 6, y: jc.y - jr - 6, width: (jr + 6) * 2, height: (jr + 6) * 2), transform: nil), rgb(0x050506))
ctx.restoreGState()
let ring = CGPath(ellipseIn: CGRect(x: jc.x - jr, y: jc.y - jr, width: jr * 2, height: jr * 2), transform: nil)
linear(ring, [rgb(0x3a3d43), rgb(0x0d0e10)], [0, 1], from: CGPoint(x: jc.x, y: jc.y - jr), to: CGPoint(x: jc.x, y: jc.y + jr))
ctx.setStrokeColor(rgb(0x050506)); ctx.setLineWidth(3.2)
for i in 0..<40 {
    let a = CGFloat(i) / 40 * 2 * .pi
    ctx.move(to: CGPoint(x: jc.x + sin(a) * jr * 0.84, y: jc.y - cos(a) * jr * 0.84))
    ctx.addLine(to: CGPoint(x: jc.x + sin(a) * jr * 0.99, y: jc.y - cos(a) * jr * 0.99))
}
ctx.strokePath()
let capR = jr * 0.76
let cap = CGPath(ellipseIn: CGRect(x: jc.x - capR, y: jc.y - capR, width: capR * 2, height: capR * 2), transform: nil)
radial(cap, center: CGPoint(x: jc.x - capR * 0.35, y: jc.y - capR * 0.45), radius: capR * 1.7, [rgb(0x5d6169), rgb(0x1b1c20), rgb(0x0c0d0f)], [0, 0.6, 1])
for i in 1..<8 {
    let rr = capR * CGFloat(i) / 8
    stroke(CGPath(ellipseIn: CGRect(x: jc.x - rr, y: jc.y - rr, width: rr * 2, height: rr * 2), transform: nil), rgb(0xffffff, 0.035), 1.5)
}
stroke(cap, rgb(0x000000, 0.7), 2)
// finger dimple + amber index
let dc = CGPoint(x: jc.x + capR * 0.42, y: jc.y - capR * 0.42)
radial(CGPath(ellipseIn: CGRect(x: dc.x - 13, y: dc.y - 13, width: 26, height: 26), transform: nil), center: CGPoint(x: dc.x + 5, y: dc.y + 5), radius: 20,
       [rgb(0x2f3136), rgb(0x08090a)], [0, 1])
ctx.saveGState(); shadow(10, 0, rgb(0xffa21f, 0.9))
ctx.setStrokeColor(rgb(0xffbb4d)); ctx.setLineWidth(5); ctx.setLineCap(.round)
ctx.move(to: CGPoint(x: jc.x, y: jc.y - jr - 2)); ctx.addLine(to: CGPoint(x: jc.x, y: jc.y - jr + 14)); ctx.strokePath()
ctx.restoreGState()

// ---- small rubber keys and the power LED ----
for i in 0..<4 {
    let k = CGRect(x: 664 + CGFloat(i) * 42, y: 612, width: 32, height: 22)
    ctx.saveGState(); shadow(4, 2, rgb(0x000000, 0.8))
    linear(rrect(k, 6), [rgb(0x3b3e44), rgb(0x1a1c1f)], [0, 1], from: CGPoint(x: k.midX, y: k.minY), to: CGPoint(x: k.midX, y: k.maxY))
    ctx.restoreGState()
}
let led = CGPoint(x: 230, y: 662)
radial(nil, center: led, radius: 30, [rgb(0xff3b30, 0.65), rgb(0xff3b30, 0)], [0, 1])
fill(CGPath(ellipseIn: CGRect(x: led.x - 7, y: led.y - 7, width: 14, height: 14), transform: nil), rgb(0xff5a4a))
fill(CGPath(ellipseIn: CGRect(x: led.x - 3.5, y: led.y - 4.5, width: 5, height: 4), transform: nil), rgb(0xffffff, 0.8))

// ---- reflection of the module on the glass floor ----
ctx.saveGState(); ctx.addPath(tile); ctx.clip()
radial(nil, center: CGPoint(x: 470, y: body.maxY + 30), radius: 300, [rgb(0xffb547, 0.16), rgb(0xffb547, 0)], [0, 1])
ctx.restoreGState()

// ---- write ----
guard let img = ctx.makeImage() else { fatalError("no image") }
let rep = NSBitmapImageRep(cgImage: img)
guard let png = rep.representation(using: .png, properties: [:]) else { fatalError("png") }
try! png.write(to: URL(fileURLWithPath: outPath))
print("wrote \(outPath) (\(size)x\(size))")
