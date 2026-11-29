// Compare two unscaled captures in the same eight-bit Display P3 color space.
// swift scripts/compare_ui_captures.swift original.png candidate.png [name x y width height] ...
import CoreGraphics
import Foundation
import ImageIO

struct InputError: LocalizedError {
    let message: String
    var errorDescription: String? { message }
}

struct Capture {
    let width: Int
    let height: Int
    let rgba: [UInt8]

    init(_ path: String) throws {
        let url = URL(fileURLWithPath: path) as CFURL
        guard let source = CGImageSourceCreateWithURL(url, nil),
              let image = CGImageSourceCreateImageAtIndex(source, 0, nil),
              let space = CGColorSpace(name: CGColorSpace.displayP3) else {
            throw InputError(message: "Unable to read image at " + path)
        }
        let w = image.width, h = image.height
        guard w > 0, h > 0, w <= Int.max / 4 / h else {
            throw InputError(message: "Invalid image dimensions")
        }
        var buffer = [UInt8](repeating: 0, count: w * h * 4)
        try buffer.withUnsafeMutableBytes { bytes in
            guard let context = CGContext(data: bytes.baseAddress, width: w, height: h,
                bitsPerComponent: 8, bytesPerRow: w * 4, space: space,
                bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else {
                throw InputError(message: "Could not decode image pixels")
            }
            context.draw(image, in: CGRect(x: 0, y: 0, width: w, height: h))
        }
        width = w
        height = h
        rgba = buffer
    }
}

struct Comparison: Encodable {
    let exact: Int
    let pixels: Int
    var percentExact: Double { Double(exact) * 100 / Double(pixels) }
    private enum CodingKeys: String, CodingKey { case exact, pixels, percentExact }
    func encode(to encoder: Encoder) throws {
        var values = encoder.container(keyedBy: CodingKeys.self)
        try values.encode(exact, forKey: .exact)
        try values.encode(pixels, forKey: .pixels)
        try values.encode(percentExact, forKey: .percentExact)
    }
}

func run(_ arguments: [String]) throws {
    guard arguments.count >= 2, (arguments.count - 2).isMultiple(of: 5) else {
        throw InputError(message: "Supply two images followed by optional regions: name x y width height (physical pixels)")
    }
    let original = try Capture(arguments[0]), candidate = try Capture(arguments[1])
    guard original.width == candidate.width, original.height == candidate.height else {
        throw InputError(message: "Captures have different dimensions")
    }
    let regions = arguments.count > 2 ? Array(arguments.dropFirst(2)) :
        ["image", "0", "0", String(original.width), String(original.height)]
    var results: [String: Comparison] = [:]
    for i in stride(from: 0, to: regions.count, by: 5) {
        let name = regions[i]
        guard results[name] == nil, let x = Int(regions[i+1]), let y = Int(regions[i+2]),
              let w = Int(regions[i+3]), let h = Int(regions[i+4]), x >= 0, y >= 0,
              w > 0, h > 0, x <= original.width - w, y <= original.height - h else {
            throw InputError(message: "Invalid or repeated region: " + name)
        }
        var exact = 0
        for row in y..<(y+h) {
            for col in x..<(x+w) {
                let p = (row * original.width + col) * 4
                if original.rgba[p] == candidate.rgba[p] && original.rgba[p+1] == candidate.rgba[p+1]
                    && original.rgba[p+2] == candidate.rgba[p+2] && original.rgba[p+3] == candidate.rgba[p+3] {
                    exact += 1
                }
            }
        }
        results[name] = Comparison(exact: exact, pixels: w * h)
    }
    let encoder = JSONEncoder()
    encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
    FileHandle.standardOutput.write(try encoder.encode(results))
    FileHandle.standardOutput.write(Data([10]))
}

do {
    try run(Array(CommandLine.arguments.dropFirst()))
} catch {
    FileHandle.standardError.write(Data((error.localizedDescription + "\n").utf8))
    exit(2)
}
