import Foundation
import AppKit
import Combine

// No external URL from a manifest, no automatic execution or installation.
private final class NoUpdateRedirect: NSObject, URLSessionTaskDelegate {
    func urlSession(_ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
                    newRequest request: URLRequest, completionHandler: @escaping (URLRequest?) -> Void) {
        completionHandler(nil)
    }
}
struct MacRelease {
    let version: String
    let number: [Int]
    let notes: String
    static func parseVersion(_ s: String) -> [Int]? {
        let fields = s.split(separator: ".",omittingEmptySubsequences:false)
        guard fields.count == 3 else { return nil }
        var result: [Int] = []
        for field in fields {
            guard (1...5).contains(field.utf8.count), field.utf8.allSatisfy({$0 >= 48 && $0 <= 57}),
                  field.count == 1 || field.first != "0", let value = Int(field) else { return nil }
            result.append(value)
        }
        return result
    }
    static func parse(_ data: Data) -> MacRelease? {
        guard data.count <= 2048, let s = String(data:data,encoding:.utf8) else { return nil }
        var lines = s.replacingOccurrences(of:"\r\n",with:"\n").components(separatedBy:"\n")
        if lines.last == "" { lines.removeLast() }
        guard lines.count == 3, lines[0] == "LJEQ-MACOS-1", let v = parseVersion(lines[1]),
              !lines[2].isEmpty,lines[2].utf8.count <= 500,
              lines[2].unicodeScalars.allSatisfy({!CharacterSet.controlCharacters.contains($0)}) else { return nil }
        return MacRelease(version:lines[1],number:v,notes:lines[2])
    }
    var archive: String { "LJ-EQ-Studio-\(version)-macOS-arm64.zip" }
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
    init() { automatic = UserDefaults.standard.object(forKey:"LJEQ.AutoUpdates") as? Bool ?? true }
    func tick() {
        guard automatic,!checking,ProcessInfo.processInfo.systemUptime >= nextCheck else { return }
        start()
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
                self.available = release; self.status = "Nueva versión · v\(release.version)"
            } catch { self.status = "Sin conexión · Reintentar" }
        }
    }
    func openDownload() {
        guard let release = available else { return }
        NSWorkspace.shared.open(base.appendingPathComponent(release.archive))
    }
}
