// User-directed Image Playground session. This helper receives prepared bytes and can return
// only a single flattened PNG selected in the system interface. No API keys or project paths.
import AppKit
import Foundation
import ImagePlayground

private struct Concept: Decodable {
    let prompt: String
    let reference: Data?
}

private enum Failure: Error { case invalidImage }

@MainActor
private func sendSelection(_ image: NSImage) throws {
    guard let raster = image.cgImage(forProposedRect: nil, context: nil, hints: nil),
          raster.width <= 4096, raster.height <= 4096 else { throw Failure.invalidImage }
    let bitmap = NSBitmapImageRep(cgImage: raster)
    guard let png = bitmap.representation(using: .png, properties: [:]), png.count <= 32 * 1024 * 1024
    else { throw Failure.invalidImage }
    try FileHandle.standardOutput.write(contentsOf: png)
}

@available(macOS 26.4, *)
@MainActor
private final class Drawing: NSObject, NSWindowDelegate, ImagePlaygroundViewController.Delegate {
    private var window: NSWindow?
    private let editor = ImagePlaygroundViewController()
    func prepare(_ request: Concept) throws {
        editor.allowedGenerationStyles = [.illustration, .animation, .sketch]
        editor.selectedGenerationStyle = .illustration
        var options = ImagePlaygroundOptions()
        options.personalization = .disabled
        editor.options = options
        if let bytes = request.reference {
            guard let image = NSImage(data: bytes) else { throw Failure.invalidImage }
            editor.sourceImage = image
        }
        editor.concepts = [.text(request.prompt)]
        editor.delegate = self
    }

    func show() {
        let panel = NSWindow(contentViewController: editor)
        window = panel
        panel.styleMask = [.closable, .titled, .resizable, .miniaturizable]
        panel.title = "Create a reference — Aureon.video"
        panel.isReleasedWhenClosed = false
        panel.delegate = self
        panel.setContentSize(NSSize(width: 880, height: 660))
        panel.center()
        panel.makeKeyAndOrderFront(nil)
        NSApp.activate()
    }

    #if AUREON_CHECK_ILLUSTRATOR
    func checkSelection() throws {
        guard !editor.allowedGenerationStyles.contains(.externalProvider),
              let source = editor.sourceImage else { throw Failure.invalidImage }
        try sendSelection(source)
    }
    #endif

    func imagePlaygroundViewController(_ controller: ImagePlaygroundViewController, didCreateImageAt url: URL) {
        guard url.isFileURL, let selected = NSImage(contentsOf: url) else { exit(3) }
        do {
            try sendSelection(selected)
            exit(0)
        } catch { exit(3) }
    }
    func imagePlaygroundViewControllerDidCancel(_ controller: ImagePlaygroundViewController) { exit(2) }
    func windowWillClose(_ notification: Notification) { exit(2) }
}

@main
private struct LocalIllustrator {
    @MainActor
    static func main() {
        guard #available(macOS 26.4, *) else { exit(77) }
        if CommandLine.arguments.dropFirst().first == "--available" {
            guard ImagePlaygroundViewController.isAvailable else { exit(77) }
            print("available")
            return
        }
        #if !AUREON_CHECK_ILLUSTRATOR
        guard ImagePlaygroundViewController.isAvailable else { exit(77) }
        #endif
        let data = FileHandle.standardInput.readDataToEndOfFile()
        guard data.count < 24 * 1024 * 1024,
              let request = try? JSONDecoder().decode(Concept.self, from: data),
              !request.prompt.isEmpty, request.prompt.utf8.count <= 14000 else { exit(3) }
        let app = NSApplication.shared
        app.setActivationPolicy(.accessory)
        do {
            let session = Drawing()
            try session.prepare(request)
            #if AUREON_CHECK_ILLUSTRATOR
            try session.checkSelection()
            #else
            session.show()
            withExtendedLifetime(session) { app.run() }
            #endif
        } catch { exit(3) }
    }
}
