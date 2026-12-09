import Foundation
struct MacRelease {
    let version: String
    let number: [Int]
    let notes: String
    let sha256: String
    let byteCount: UInt64
    static let maximumBytes: UInt64 = 512 * 1024 * 1024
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
        guard lines.count == 5, lines[0] == "LJEQ-MACOS-2", let v = parseVersion(lines[1]),
              lines[2].utf8.count == 64,
              lines[2].utf8.allSatisfy({ (48...57).contains($0) || (97...102).contains($0) }),
              !lines[3].isEmpty, lines[3].utf8.count <= 9,
              lines[3].utf8.allSatisfy({ (48...57).contains($0) }),
              lines[3].first != "0", let size = UInt64(lines[3]), size <= maximumBytes,
              !lines[4].isEmpty,lines[4].utf8.count <= 500,
              lines[4].unicodeScalars.allSatisfy({!CharacterSet.controlCharacters.contains($0)}) else { return nil }
        return MacRelease(version:lines[1],number:v,notes:lines[4],sha256:lines[2],byteCount:size)
    }
    var archive: String { "LJ-EQ-Studio-\(version)-macOS-arm64.zip" }
}
