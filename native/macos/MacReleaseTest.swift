import Foundation
@main struct MacReleaseTest {
    static func main() {
        func parse(_ s:String)->MacRelease? { MacRelease.parse(Data(s.utf8)) }
        let good = parse("LJEQ-MACOS-1\n0.10.0\nNueva versión\n")!
        precondition(good.archive == "LJ-EQ-Studio-0.10.0-macOS-arm64.zip")
        precondition(MacRelease.parseVersion("0.9.9")!.lexicographicallyPrecedes(good.number))
        precondition(parse("LJEQ-MACOS-1\r\n0.6.5\r\nNotas\r\n") != nil)
        for bad in ["0.06.5","1.2","1.2.3.4","../1.2.3","-1.2.3","1.2.3 ","1.2.100000","1.2.٣","1..3"] {
            precondition(MacRelease.parseVersion(bad)==nil,bad)
        }
        for bad in ["LJEQ-WINDOWS-1\n1.2.3\nNotas", "LJEQ-MACOS-1\n1.2.3\n", "LJEQ-MACOS-1\n1.2.3\nNotas\nhttps://evil.test", "LJEQ-MACOS-1\n1.2.3\nNo\u{0000}tas", "LJEQ-MACOS-1\n1.2.3\n"+String(repeating:"a",count:501)] {
            precondition(parse(bad)==nil)
        }
        precondition(MacRelease.parse(Data(repeating:0xff,count:4)) == nil)
        precondition(MacRelease.parse(Data(repeating:65,count:2049)) == nil)
        print("PASS: valid versions, CRLF, platform separation, numeric order, unsafe fields, encoding and size bounds")
    }
}
