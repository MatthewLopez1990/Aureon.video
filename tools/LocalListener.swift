// On-device transcription. Reads one local WAV file and prints words with their times.
// Sound never leaves the Mac. A missing language model is downloaded from Apple only after
// the filmmaker agrees in the app, which then passes --download.
import AVFoundation
import Foundation
import Speech

private enum ListenerError: Error { case unavailable, language, download, invalid }

private struct Heard: Encodable {
    let language: String
    let words: [Entry]
    struct Entry: Encodable {
        let start: Double
        let end: Double
        let text: String
        func encode(to encoder: Encoder) throws {
            var row = encoder.unkeyedContainer()
            try row.encode(start)
            try row.encode(end)
            try row.encode(text)
        }
    }
}

@available(macOS 26, *)
private func locale(for identifier: String) async throws -> Locale {
    guard SpeechTranscriber.isAvailable else { throw ListenerError.unavailable }
    let wanted = identifier.isEmpty ? Locale.current : Locale(identifier: identifier)
    if let match = await SpeechTranscriber.supportedLocale(equivalentTo: wanted) { return match }
    throw ListenerError.language
}

@available(macOS 26, *)
private func prepare(_ transcriber: SpeechTranscriber, _ locale: Locale, download: Bool) async throws {
    let wanted = locale.identifier(.bcp47)
    let installed = await SpeechTranscriber.installedLocales
    if installed.contains(where: { $0.identifier(.bcp47) == wanted }) { return }
    guard download else { throw ListenerError.download }
    if let request = try await AssetInventory.assetInstallationRequest(supporting: [transcriber]) {
        try await request.downloadAndInstall()
    }
}

@available(macOS 26, *)
private func collect(_ transcriber: SpeechTranscriber, length: Double) async throws -> [Heard.Entry] {
    var words: [Heard.Entry] = []
    for try await result in transcriber.results {
        for run in result.text.runs {
            guard let time = run.audioTimeRange, time.start.isNumeric, time.end.isNumeric else { continue }
            let text = String(result.text[run.range].characters).trimmingCharacters(in: .whitespacesAndNewlines)
            if !text.isEmpty, time.end > time.start {
                words.append(.init(start: time.start.seconds, end: time.end.seconds, text: text))
            }
        }
        // The app reads progress from standard error. No spoken words are logged.
        if length > 0 {
            let percent = min(99, Int(100 * result.range.end.seconds / length))
            FileHandle.standardError.write(Data("\(percent)\n".utf8))
        }
    }
    return words
}

@available(macOS 26, *)
private func listen(to path: String, language: String, download: Bool) async throws -> Heard {
    let locale = try await locale(for: language)
    let transcriber = SpeechTranscriber(locale: locale, transcriptionOptions: [], reportingOptions: [],
                                        attributeOptions: [.audioTimeRange])
    try await prepare(transcriber, locale, download: download)
    let file = try AVAudioFile(forReading: URL(fileURLWithPath: path))
    let length = Double(file.length) / file.processingFormat.sampleRate
    async let words = collect(transcriber, length: length)
    let analyzer = SpeechAnalyzer(modules: [transcriber])
    if let last = try await analyzer.analyzeSequence(from: file) {
        try await analyzer.finalizeAndFinish(through: last)
    } else {
        await analyzer.cancelAndFinishNow()
    }
    return Heard(language: locale.identifier(.bcp47), words: try await words)
}

@main
private struct Main {
    static func main() async {
        do {
            guard #available(macOS 26, *) else { throw ListenerError.unavailable }
            var arguments = Array(CommandLine.arguments.dropFirst())
            if arguments.first == "--available" {
                _ = try await locale(for: arguments.dropFirst().first ?? "")
                print("available")
                return
            }
            let download = arguments.contains("--download")
            arguments.removeAll { $0 == "--download" }
            guard let path = arguments.first, path.hasPrefix("/") else { throw ListenerError.invalid }
            let result = try await listen(to: path, language: arguments.count > 1 ? arguments[1] : "",
                                          download: download)
            FileHandle.standardOutput.write(try JSONEncoder().encode(result))
        } catch ListenerError.unavailable {
            exit(77)
        } catch ListenerError.download {
            exit(78)
        } catch ListenerError.language {
            exit(79)
        } catch {
            exit(3)
        }
    }
}
