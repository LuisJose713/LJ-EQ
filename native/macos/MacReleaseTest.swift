import Foundation
@main struct MacReleaseTest {
    static func main() {
        func parse(_ s:String)->MacRelease? { MacRelease.parse(Data(s.utf8)) }
        let hash = String(repeating:"a",count:64)
        func manifest(_ version:String="0.10.0",_ digest:String?=nil,_ size:String="12345",_ notes:String="Nueva versión")->String {
            "LJEQ-MACOS-2\n\(version)\n\(digest ?? hash)\n\(size)\n\(notes)\n"
        }
        let good = parse(manifest())!
        precondition(good.archive == "LJ-EQ-Studio-0.10.0-macOS-arm64.zip" && good.sha256 == hash && good.byteCount == 12345)
        precondition(MacRelease.parseVersion("0.9.9")!.lexicographicallyPrecedes(good.number))
        precondition(parse(manifest().replacingOccurrences(of:"\n",with:"\r\n")) != nil)
        precondition(parse(manifest("1.0.0",nil,"536870912")) != nil)
        for bad in ["0.06.5","1.2","1.2.3.4","../1.2.3","-1.2.3","1.2.3 ","1.2.100000","1.2.٣","1..3"] {
            precondition(MacRelease.parseVersion(bad)==nil,bad)
        }
        for bad in ["","0","012","-1","1.0","536870913","99999999999999999","٣"] {
            precondition(parse(manifest("1.0.0",nil,bad)) == nil)
        }
        for bad in ["",String(repeating:"A",count:64),String(repeating:"z",count:64),String(repeating:"a",count:63),hash+"a"] {
            precondition(parse(manifest("1.0.0",bad)) == nil)
        }
        for bad in ["LJEQ-MACOS-1\n1.2.3\nNotas",manifest().replacingOccurrences(of:"MACOS",with:"WINDOWS"),manifest("1.0.0",nil,"12",""),manifest()+"https://evil.test",manifest("1.0.0",nil,"12","No\u{0000}tas"),manifest("1.0.0",nil,"12",String(repeating:"a",count:501))] {
            precondition(parse(bad)==nil)
        }
        precondition(MacRelease.parse(Data(repeating:0xff,count:4)) == nil)
        precondition(MacRelease.parse(Data(repeating:65,count:2049)) == nil)
        print("PASS: v2 manifest, version order, bounded size, SHA-256 syntax, platform separation and malformed inputs")
    }
}
