// Independent of the editor, MLT, and FFmpeg. Run on macOS with swiftc -parse-as-library.
import AVFoundation
import Foundation

struct CheckFailure: Error, CustomStringConvertible {
    let description: String
    init(_ reason: String) { description = reason }
}

func check(_ condition: Bool, _ reason: String) throws {
    if !condition { throw CheckFailure(reason) }
}

func decode(_ asset: AVAsset, track: AVAssetTrack, settings: [String: Any],
            read: (CMSampleBuffer) throws -> Void) async throws {
    let reader = try AVAssetReader(asset: asset)
    let output = AVAssetReaderTrackOutput(track: track, outputSettings: settings)
    try check(reader.canAdd(output), "Cannot decode the requested stream")
    if #available(macOS 26, *) {
        let provider = reader.outputProvider(for: output)
        try reader.start()
        while let sample = try await provider.next() {
            try sample.withUnsafeSampleBuffer { try read($0) }
        }
    } else {
        reader.add(output)
        try check(reader.startReading(), "Cannot begin decoding")
        while let buffer = output.copyNextSampleBuffer() {
            try autoreleasepool { try read(buffer) }
        }
    }
    try check(reader.status == .completed, reader.error?.localizedDescription ?? "Decode interrupted")
}

func verifyImage(_ buffer: CMSampleBuffer, expected: Int) throws -> Int {
    guard let image = CMSampleBufferGetImageBuffer(buffer) else { throw CheckFailure("No picture") }
    try check(CVPixelBufferGetWidth(image) == 1280 && CVPixelBufferGetHeight(image) == 720,
              "Expected the original 1280 x 720 canvas")
    CVPixelBufferLockBaseAddress(image, .readOnly)
    defer { CVPixelBufferUnlockBaseAddress(image, .readOnly) }
    let row = CVPixelBufferGetBaseAddress(image)!.advanced(by: 674 * CVPixelBufferGetBytesPerRow(image))
        .assumingMemoryBound(to: UInt8.self)
    var number = 0
    for bit in 0..<8 {
        let green = row[(1084 + bit * 20) * 4 + 1]
        try check(green < 75 || green > 180, "Ambiguous frame marker at \(expected)")
        number = number * 2 + (green > 180 ? 1 : 0)
    }
    let reference = [[235, 166, 74], [58, 165, 161], [196, 96, 83]]
    for (i, rgb) in reference.enumerated() {
        for channel in 0..<3 {
            let actual = Int(row[(58 + i * 20) * 4 + 2 - channel])
            try check(abs(actual - rgb[channel]) <= 12,
                      "Color patch \(i) channel \(channel) at \(expected) was \(actual)")
        }
    }
    return number
}

// Read a sparse RGB grid for independent checks on non-numbered demonstration footage.
func samplesForScene(_ buffer: CMSampleBuffer) throws -> [Int] {
    guard let frame = CMSampleBufferGetImageBuffer(buffer) else { throw CheckFailure("No picture") }
    try check(CVPixelBufferGetWidth(frame) == 1280 && CVPixelBufferGetHeight(frame) == 720, "Expected 720p")
    CVPixelBufferLockBaseAddress(frame, .readOnly)
    defer { CVPixelBufferUnlockBaseAddress(frame, .readOnly) }
    var grid = [Int]()
    for y in stride(from: 9, to: 720, by: 23) {
        let row = CVPixelBufferGetBaseAddress(frame)!.advanced(by: y * CVPixelBufferGetBytesPerRow(frame))
            .assumingMemoryBound(to: UInt8.self)
        for x in stride(from: 7, to: 1280, by: 23) {
            for channel in 0..<3 { grid.append(Int(row[4*x + channel])) }
        }
    }
    return grid
}

func verifyVideo(_ asset: AVAsset, start: Int, length: Int, variable: Bool, scene: Bool) async throws {
    let tracks = try await asset.loadTracks(withMediaType: .video)
    try check(tracks.count == 1, "Expected one picture stream")
    let rate = try await tracks[0].load(.nominalFrameRate)
    try check(abs(rate - 24) < 0.0001, "Incorrect frame rate \(rate)")
    let settings = [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA]
    var frames = 0
    var mismatches = 0
    var previous = [Int]()
    var differences = [(size: Int, frame: Int)]()
    var moving = 0
    try await decode(asset, track: tracks[0], settings: settings) { buffer in
        let pts = CMSampleBufferGetPresentationTimeStamp(buffer)
        try check(CMTimeCompare(pts, CMTime(value: Int64(frames), timescale: 24)) == 0,
                  "Picture PTS mismatch at \(frames) = \(pts.seconds)")
        if scene {
            let current = try samplesForScene(buffer)
            if frames > 0 {
                let change = zip(current, previous).reduce(0) { $0 + abs($1.0 - $1.1) }
                differences.append((change, frames))
                if change > current.count / 20 { moving += 1 }
            }
            previous = current
            frames += 1
            return
        }
        let position = frames + start
        let held = variable && position < 120 && position % 3 == 1
        let expected = held ? position - 1 : position
        if try verifyImage(buffer, expected: expected) != expected { mismatches += 1 }
        frames += 1
    }
    try check(frames == length, "Expected \(length) frames, got \(frames)")
    if scene {
        let hardCuts = differences.sorted { $0.size > $1.size }.prefix(2).map { $0.frame }.sorted()
        try check(hardCuts == [96, 216], "Unexpected scene changes \(hardCuts)")
        try check(moving > 260, "Too few changing frames")
        print("Picture  \(frames) frames at 24 fps, correct timestamps and scene cuts \(hardCuts), \(moving) changing frame pairs")
        return
    }
    try check(mismatches == 0, "Frame ID mismatches = \(mismatches) of \(frames)")
    print("Picture  \(frames) frames at 24 fps, first \(start), last \(start + frames - 1), all frame IDs, PTS and RGB patches verified")
}

func verifyAudio(_ asset: AVAsset, start: Int, length: Int, scene: Bool, impact: Bool) async throws {
    let tracks = try await asset.loadTracks(withMediaType: .audio)
    try check(tracks.count == 1, "Expected one linked sound stream")
    let formats = try await tracks[0].load(.formatDescriptions)
    guard let format = formats.first, let audio = CMAudioFormatDescriptionGetStreamBasicDescription(format)
    else { throw CheckFailure("Missing audio format") }
    try check(audio.pointee.mSampleRate == 48000 && audio.pointee.mChannelsPerFrame == 2, "Expected stereo 48 kHz")
    let settings: [String: Any] = [AVFormatIDKey: kAudioFormatLinearPCM,
        AVLinearPCMBitDepthKey: 16, AVLinearPCMIsFloatKey: false, AVLinearPCMIsBigEndianKey: false,
        AVLinearPCMIsNonInterleaved: false]
    var samples = 0
    var ticks = [Int]()
    var loudest = 0, peakAt = 0
    try await decode(asset, track: tracks[0], settings: settings) { buffer in
        let pts = CMSampleBufferGetPresentationTimeStamp(buffer)
        try check(CMTimeCompare(pts, CMTime(value: Int64(samples), timescale: 48000)) == 0,
                  "Audio PTS mismatch at \(samples) = \(pts.seconds)")
        let count = CMSampleBufferGetNumSamples(buffer)
        var pcm = [Int16](repeating: 0, count: 2 * count)
        guard let block = CMSampleBufferGetDataBuffer(buffer) else { throw CheckFailure("No PCM bytes") }
        let status = pcm.withUnsafeMutableBytes {
            CMBlockBufferCopyDataBytes(block, atOffset: 0, dataLength: $0.count, destination: $0.baseAddress!)
        }
        try check(status == kCMBlockBufferNoErr, "Short PCM read")
        for index in 0..<count {
            let time = samples + index
            let withinSecond = (time + start * 2000) % 48000
            for channel in 0..<2 {
                let magnitude = abs(Int(pcm[2 * index + channel]))
                if scene {
                    if magnitude > loudest { loudest = magnitude; peakAt = time }
                    continue
                }
                if withinSecond == 0 {
                    try check(magnitude > 12000, "Missing tick at sample \(time), channel \(channel)")
                } else if withinSecond > 3600 {
                    try check(magnitude < 7500, "Unexpected peak at sample \(time), channel \(channel)")
                }
            }
            if withinSecond == 0 { ticks.append(time) }
        }
        samples += count
    }
    try check(samples == length * 2000, "Expected \(length * 2000) samples/channel, decoded \(samples)")
    if scene {
        try check(loudest > 1000, "Unexpected silence in mix")
        if impact { try check(abs(peakAt - 480000) < 240, "Impact outside a 5 ms window, peak at \(peakAt)") }
        print("Audio    stereo 48000 Hz, \(samples) samples/channel, all timestamps, strongest sample \(peakAt)")
        return
    }
    print("Audio    stereo 48000 Hz, \(samples) samples/channel, all PTS verified, tick samples \(ticks)")
}

@main struct Main {
    static func main() async {
        do {
            let args = CommandLine.arguments
            let mode = args.count == 5 ? args[4] : ""
            let scene = ["--rain","--winter"].contains(mode)
            guard (args.count == 4 || (args.count == 5 && (scene || mode == "--vfr"))), let start = Int(args[2]), let frames = Int(args[3]),
                  start >= 0, frames > 0, scene ? start == 0 && frames == 288 : start + frames <= 240
            else { throw CheckFailure("Usage: verify_movie MOVIE FIRST_SOURCE_FRAME FRAME_COUNT") }
            try check(FileManager.default.fileExists(atPath: args[1]), "Missing movie: \(args[1])")
            let asset = AVURLAsset(url: URL(fileURLWithPath: args[1]),
                                   options: [AVURLAssetPreferPreciseDurationAndTimingKey: true])
            try await verifyVideo(asset, start: start, length: frames, variable: mode == "--vfr", scene: scene)
            try await verifyAudio(asset, start: start, length: frames, scene: scene, impact: mode == "--rain")
            let duration = try await asset.load(.duration)
            try check(CMTimeCompare(duration, CMTime(value: Int64(frames), timescale: 24)) == 0,
                      "Incorrect movie duration \(duration.seconds)")
            print("Movie    \(duration.seconds) seconds verified by AVFoundation")
        } catch {
            print("FAIL  \(error)")
            exit(1)
        }
    }
}
