import Foundation
import AppKit
import Combine
import CryptoKit
import UniformTypeIdentifiers

// No external URL from a manifest, no automatic execution or installation.
private final class NoUpdateRedirect: NSObject, URLSessionTaskDelegate {
    func urlSession(_ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
                    newRequest request: URLRequest, completionHandler: @escaping (URLRequest?) -> Void) {
        completionHandler(nil)
    }
}
@MainActor final class StudioUpdates: ObservableObject {
    @Published private(set) var status = "Buscar actualizaciones"
    @Published private(set) var available: MacRelease?
    @Published private(set) var checking = false
    @Published var automatic: Bool {
        didSet { UserDefaults.standard.set(automatic,forKey:"LJEQ.AutoUpdates"); if automatic { nextCheck = 0 } }
    }
    private var nextCheck: TimeInterval = 0
    private var worker: Task<Void,Never>?
    private let base = URL(string:"https://raw.githubusercontent.com/LuisJose713/LJ-EQ/development/macos-native/downloads/macos/")!
    // Personal builds have no published release channel. Respect an existing
    // preference, and leave the network idle until the user enables checks.
    init() { automatic = UserDefaults.standard.object(forKey:"LJEQ.AutoUpdates") as? Bool ?? false }
    func tick() {
        guard automatic,!checking,ProcessInfo.processInfo.systemUptime >= nextCheck else { return }
        start()
    }
    // Called only while the app is visible and automatic checks are enabled.
    // Await the actual check before sleeping so retry deadlines are respected.
    func automaticLoop() async {
        while automatic && !Task.isCancelled {
            tick()
            if let worker { await worker.value }
            guard automatic, !Task.isCancelled else { return }
            let delay = min(21600.0,max(1.0,nextCheck-ProcessInfo.processInfo.systemUptime))
            do { try await Task.sleep(nanoseconds:UInt64(delay*1_000_000_000)) }
            catch { return }
        }
    }
    func start() {
        guard !checking else { return }
        checking = true; available = nil; status = "Buscando versión…"
        nextCheck = ProcessInfo.processInfo.systemUptime + 6*60*60
        worker = Task { @MainActor [weak self] in
            guard let self else { return }
            defer { self.checking = false; self.worker = nil }
            let config = URLSessionConfiguration.ephemeral
            config.timeoutIntervalForRequest = 4; config.timeoutIntervalForResource = 10
            config.requestCachePolicy = .reloadIgnoringLocalCacheData
            let session = URLSession(configuration:config,delegate:NoUpdateRedirect(),delegateQueue:nil)
            defer { session.invalidateAndCancel() }
            do {
                let manifest = self.base.appendingPathComponent("channel.txt")
                var request = URLRequest(url:manifest); request.setValue("no-cache",forHTTPHeaderField:"Cache-Control")
                let (bytes,response) = try await session.bytes(for:request)
                guard let http = response as? HTTPURLResponse,http.url == manifest else { self.status = "Canal no disponible"; return }
                if http.statusCode == 404 { self.status = "Aún no hay canal publicado para Mac"; return }
                guard http.statusCode == 200 else { self.status = "Canal no disponible"; return }
                var data = Data()
                for try await byte in bytes {
                    guard data.count < 2048 else { self.status = "Canal no válido"; return }
                    data.append(byte)
                }
                guard let release = MacRelease.parse(data),
                      let installed = Bundle.main.object(forInfoDictionaryKey:"CFBundleShortVersionString") as? String,
                      let local = MacRelease.parseVersion(installed) else { self.status = "Canal o versión no válidos"; return }
                if release.number == local { self.status = "Al día · v\(installed)"; return }
                if release.number.lexicographicallyPrecedes(local) { self.status = "Canal anterior · v\(release.version)"; return }
                let archive = self.base.appendingPathComponent(release.archive)
                var head = URLRequest(url:archive); head.httpMethod = "HEAD"
                let (_,answer) = try await session.bytes(for:head)
                guard let h = answer as? HTTPURLResponse,h.url == archive,h.statusCode == 200 else { self.status = "Versión sin paquete disponible"; return }
                if h.expectedContentLength >= 0 && UInt64(h.expectedContentLength) != release.byteCount {
                    self.status = "El tamaño del ZIP no coincide con el canal"; return
                }
                self.available = release; self.status = "Nueva versión · v\(release.version)"
            } catch {
                self.status = "Sin conexión · Reintentar"
                self.nextCheck = ProcessInfo.processInfo.systemUptime + 15*60
            }
        }
    }
    // Explicit verification of a downloaded archive. A matching hash proves
    // integrity against the HTTPS manifest, not Developer ID authenticity.
    private nonisolated static func matchesArchive(_ url: URL, size: UInt64, digest: String) throws -> Bool {
        let info = try url.resourceValues(forKeys:[.isRegularFileKey,.isSymbolicLinkKey,.fileSizeKey])
        guard info.isRegularFile == true, info.isSymbolicLink != true,
              let fileSize = info.fileSize, fileSize >= 0, UInt64(fileSize) == size,
              size <= MacRelease.maximumBytes else { return false }
        let handle = try FileHandle(forReadingFrom:url)
        defer { try? handle.close() }
        var hash = SHA256(), total: UInt64 = 0
        while let chunk = try handle.read(upToCount:1024*1024), !chunk.isEmpty {
            total += UInt64(chunk.count)
            guard total <= size else { return false }
            hash.update(data:chunk)
        }
        return total == size && hash.finalize().map { String(format:"%02x",$0) }.joined() == digest
    }
    func verifyDownloadedArchive() {
        guard !checking, let release = available else { return }
        let panel = NSOpenPanel()
        panel.allowedContentTypes = [.zip]; panel.allowsMultipleSelection = false
        guard panel.runModal() == .OK, let url = panel.url else { return }
        checking = true; status = "Verificando SHA-256…"
        let size = release.byteCount, digest = release.sha256
        worker = Task { @MainActor [weak self] in
            let valid = await Task.detached(priority:.utility) {
                (try? Self.matchesArchive(url,size:size,digest:digest)) == true
            }.value
            guard let self else { return }
            self.checking = false; self.worker = nil
            self.status = valid ? "SHA-256 correcto · verifica firma y Gatekeeper antes de instalar" : "ZIP inválido · no instalar"
        }
    }
    func openDownload() {
        guard let release = available else { return }
        NSWorkspace.shared.open(base.appendingPathComponent(release.archive))
    }
}
