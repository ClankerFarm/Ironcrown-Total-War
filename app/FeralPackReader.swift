import Foundation

/// Minimal read-only reader for Feral / Medieval II `PACK` v3 archives with pure-Swift LZO1X-1 decompression.
enum FeralPackReader {
    struct Entry {
        let packURL: URL
        let archivePath: String
        let canonicalRelPath: String   // normalized lowercase e.g. "data/sounds/effect_evt/boiling_oil.evt"
        let dataOffset: UInt64
        let uncompressedSize: UInt32
        let compressedSize: UInt32
    }

    private struct PackIndex {
        let basePaths: Set<String>                 // canonicalRelPath present in base Medieval2Data/packs/
        let kingdomsEntries: [String: Entry]       // canonicalRelPath -> first Kingdoms pack Entry
    }

    private static let cacheLock = NSLock()
    private static var indexCache: [String: PackIndex] = [:]

    /// Resets the in-memory index cache (useful for unit tests).
    static func clearCache() {
        cacheLock.lock()
        indexCache.removeAll()
        cacheLock.unlock()
    }

    /// Parses all TOC entries from a single Feral `PACK` v3 archive.
    static func parsePackEntries(at packURL: URL) -> [Entry] {
        guard let fh = try? FileHandle(forReadingFrom: packURL) else { return [] }
        defer { try? fh.close() }

        guard let hdr = try? fh.read(upToCount: 20), hdr.count == 20 else { return [] }
        guard hdr[0] == 0x50, hdr[1] == 0x41, hdr[2] == 0x43, hdr[3] == 0x4B else { return [] } // "PACK"
        let ver = readU32(hdr, 4)
        guard ver == 0x00030000 || ver == 3 else { return [] }
        let count = Int(readU32(hdr, 8))
        let strTblSize = Int(readU32(hdr, 12))
        let hashCount = Int(readU32(hdr, 16))
        guard count > 0, count < 500_000, strTblSize > 0, strTblSize < 64_000_000 else { return [] }

        guard let offsData = try? fh.read(upToCount: count * 4), offsData.count == count * 4 else { return [] }
        let strTblOffset = UInt64(20) + UInt64(count) * 4 + UInt64(hashCount) * 4 + 16
        // Each TOC entry is 16 bytes of metadata (data offset, ?, uncompressed size, compressed size)
        // FOLLOWED by its NUL-terminated name; the offset table points at the metadata. The 16 bytes
        // just before the "string table" are therefore entry 0's metadata. (Until 2026-12-19 the
        // metadata was read from after the name, i.e. from the NEXT entry, so every extracted
        // Kingdoms file held its neighbour's bytes.)
        let tblStart = strTblOffset - 16
        do {
            try fh.seek(toOffset: tblStart)
        } catch {
            return []
        }
        let tblSize = strTblSize + 16
        guard let strTbl = try? fh.read(upToCount: tblSize), strTbl.count == tblSize else { return [] }

        var results: [Entry] = []
        results.reserveCapacity(count)
        for i in 0..<count {
            let metaOff = Int(readU32(offsData, i * 4))
            let eo = metaOff + 16
            guard metaOff >= 0, eo < tblSize else { continue }
            var nul = eo
            while nul < tblSize && strTbl[nul] != 0 {
                nul += 1
            }
            guard nul < tblSize, nul > eo else { continue }
            let rawName = String(bytes: strTbl[eo..<nul], encoding: .isoLatin1) ?? ""
            let dataOff = UInt64(readU32(strTbl, metaOff))
            let usz = readU32(strTbl, metaOff + 8)
            let csz = readU32(strTbl, metaOff + 12)
            let canon = canonicalizeArchivePath(rawName)
            results.append(
                Entry(
                    packURL: packURL,
                    archivePath: rawName,
                    canonicalRelPath: canon,
                    dataOffset: dataOff,
                    uncompressedSize: usz,
                    compressedSize: csz
                )
            )
        }
        return results
    }

    /// Reads and decompresses a single `Entry`.
    static func extractData(for entry: Entry) -> Data? {
        guard let fh = try? FileHandle(forReadingFrom: entry.packURL) else { return nil }
        defer { try? fh.close() }
        do {
            try fh.seek(toOffset: entry.dataOffset)
            let csz = Int(entry.compressedSize)
            let usz = Int(entry.uncompressedSize)
            guard let raw = try fh.read(upToCount: csz), raw.count == csz else { return nil }
            if csz == usz {
                return raw
            }
            return lzo1xDecompress(raw, expectedSize: usz)
        } catch {
            return nil
        }
    }

    /// LZO1X-1 decompressor (returns `nil` on bounds error or size mismatch). Entries larger than
    /// 64 KiB are stored as several LZO streams back to back; they are decoded in sequence.
    static func lzo1xDecompress(_ src: Data, expectedSize: Int) -> Data? {
        let bytes = [UInt8](src)
        guard !bytes.isEmpty, expectedSize >= 0 else { return expectedSize == 0 ? Data() : nil }
        var out = [UInt8]()
        out.reserveCapacity(expectedSize)
        var ip = 0
        while out.count < expectedSize && ip < bytes.count {
            guard let next = lzo1xStream(bytes, start: ip, out: &out), next > ip else { return nil }
            ip = next
        }
        guard out.count == expectedSize else { return nil }
        return Data(out)
    }

    /// Decodes one LZO1X stream starting at `start`, appending to `out`. Returns the input
    /// position after the stream's end marker, or nil on a malformed stream.
    private static func lzo1xStream(_ src: [UInt8], start: Int, out: inout [UInt8]) -> Int? {
        let n = src.count
        var ip = start

        @inline(__always)
        func copyMatch(_ startPos: Int, _ len: Int) -> Bool {
            guard startPos >= 0, startPos < out.count, len > 0 else { return false }
            var p = startPos
            for _ in 0..<len {
                out.append(out[p])
                p += 1
            }
            return true
        }

        enum State {
            case top
            case firstLiteralRun
            case match(Int)
            case matchNext(Int)
        }

        var state: State = .top
        if src[start] > 17 {
            let t = Int(src[start]) - 17
            ip = start + 1
            guard ip + t <= n else { return nil }
            if t > 0 {
                out.append(contentsOf: src[ip..<(ip + t)])
                ip += t
            }
            if t < 4 {
                guard ip < n else { return nil }
                let op = Int(src[ip])
                ip += 1
                state = .match(op)
            } else {
                state = .firstLiteralRun
            }
        }

        var done = false
        while !done {
            switch state {
            case .top:
                guard ip < n else { done = true; break }
                var t = Int(src[ip])
                ip += 1
                if t >= 16 {
                    state = .match(t)
                    continue
                }
                if t == 0 {
                    while ip < n && src[ip] == 0 {
                        t += 255
                        ip += 1
                    }
                    guard ip < n else { return nil }
                    t += 15 + Int(src[ip])
                    ip += 1
                }
                let litLen = t + 3
                guard ip + litLen <= n else { return nil }
                out.append(contentsOf: src[ip..<(ip + litLen)])
                ip += litLen
                state = .firstLiteralRun

            case .firstLiteralRun:
                guard ip < n else { return nil }
                let t = Int(src[ip])
                ip += 1
                if t >= 16 {
                    state = .match(t)
                    continue
                }
                guard ip < n else { return nil }
                let mPos = out.count - 1 - 0x0800 - (t >> 2) - (Int(src[ip]) << 2)
                ip += 1
                guard copyMatch(mPos, 3) else { return nil }
                let trail = Int(src[ip - 2] & 3)
                if trail == 0 {
                    state = .top
                } else {
                    state = .matchNext(trail)
                }

            case .match(var t):
                if t >= 64 {
                    guard ip < n else { return nil }
                    let mPos = out.count - 1 - ((t >> 2) & 7) - (Int(src[ip]) << 3)
                    ip += 1
                    let len = (t >> 5) - 1 + 2
                    guard copyMatch(mPos, len) else { return nil }
                } else if t >= 32 {
                    t &= 31
                    if t == 0 {
                        while ip < n && src[ip] == 0 {
                            t += 255
                            ip += 1
                        }
                        guard ip < n else { return nil }
                        t += 31 + Int(src[ip])
                        ip += 1
                    }
                    guard ip + 1 < n else { return nil }
                    let dist = (Int(src[ip]) | (Int(src[ip + 1]) << 8)) >> 2
                    ip += 2
                    let mPos = out.count - 1 - dist
                    guard copyMatch(mPos, t + 2) else { return nil }
                } else if t >= 16 {
                    var mPos = out.count - ((t & 8) << 11)
                    t &= 7
                    if t == 0 {
                        while ip < n && src[ip] == 0 {
                            t += 255
                            ip += 1
                        }
                        guard ip < n else { return nil }
                        t += 7 + Int(src[ip])
                        ip += 1
                    }
                    guard ip + 1 < n else { return nil }
                    let dist = (Int(src[ip]) | (Int(src[ip + 1]) << 8)) >> 2
                    ip += 2
                    mPos -= dist
                    if mPos == out.count {
                        done = true
                        break
                    }
                    mPos -= 0x4000
                    guard copyMatch(mPos, t + 2) else { return nil }
                } else {
                    guard ip < n else { return nil }
                    let mPos = out.count - 1 - (t >> 2) - (Int(src[ip]) << 2)
                    ip += 1
                    guard copyMatch(mPos, 2) else { return nil }
                }
                let trail = Int(src[ip - 2] & 3)
                if trail == 0 {
                    state = .top
                } else {
                    state = .matchNext(trail)
                }

            case .matchNext(let trail):
                guard ip + trail < n else { return nil }
                out.append(contentsOf: src[ip..<(ip + trail)])
                ip += trail
                let nextOp = Int(src[ip])
                ip += 1
                state = .match(nextOp)
            }
        }

        return ip
    }

    /// Extracts missing Kingdoms shared assets (`boiling_oil.evt`, `oil_*.texture`, `descr_boiling_oil.txt`,
    /// `descr_hero_abilities.xml`, and any missing `.mesh`/`.texture` referenced by `battle_models.modeldb`)
    /// into `stageDir` safely (copy-on-write materializing any symlinked directories first).
    @discardableResult
    static func extractMissingKingdomsAssets(
        into stageDir: URL,
        gameDataDir: URL?
    ) -> Int {
        guard let gameDataDir else { return 0 }
        let idx = getOrBuildIndex(gameDataDir: gameDataDir)
        guard !idx.kingdomsEntries.isEmpty else { return 0 }

        var candidateRelPaths: [String] = [
            "data/sounds/effect_evt/boiling_oil.evt",
            "data/battlefield/fire/oil_1.texture",
            "data/battlefield/fire/oil_2.texture",
            "data/battlefield/fire/oil_3.texture",
            "data/battlefield/fire/oil_4.texture",
            "data/battlefield/fire/oil_impact.texture",
            "data/battlefield/fire/oil_spray.texture",
            "data/descr_boiling_oil.txt",
            "data/descr_hero_abilities.xml"
        ]

        var seenCandidates = Set(candidateRelPaths)
        if let modelDbURL = resolveCaseInsensitiveURL(base: stageDir, relComponents: ["data", "unit_models", "battle_models.modeldb"]),
           let raw = try? Data(contentsOf: modelDbURL),
           let text = String(data: raw, encoding: .utf8) ?? String(data: raw, encoding: .isoLatin1) {
            for rel in extractModelDbAssetPaths(from: text) {
                let fullRel = "data/\(rel)".lowercased()
                if seenCandidates.insert(fullRel).inserted {
                    candidateRelPaths.append(fullRel)
                }
            }
        }

        // Windows Kingdoms 1.5 keeps the campaign-pack-only assets (barrel_*.evt, flamethrower_*.evt,
        // hive_*.evt, ...) in its shared data, so Windows mods reference them freely. Feral only mounts
        // them for the matching Kingdoms campaign, so a mod that references one (e.g. Tsardoms'
        // descr_event_effects.txt -> sounds/Effect_EVT/barrel_fly.evt) dies with FatalError 361 when a
        // battle loads. Pull every Kingdoms-only file referenced from the mod's top-level data text files.
        for rel in referencedKingdomsOnlyPaths(stageDir: stageDir, kingdomsEntries: idx.kingdomsEntries)
            where seenCandidates.insert(rel).inserted {
            candidateRelPaths.append(rel)
        }

        var extracted = 0
        for rel in candidateRelPaths {
            guard let entry = idx.kingdomsEntries[rel] else { continue }
            let comps = rel.split(separator: "/").map(String.init)
            if resolveCaseInsensitiveURL(base: stageDir, relComponents: comps) != nil {
                continue
            }
            // Do not redundantly duplicate files already present in base game data or base packs,
            // EXCEPT core Kingdoms oil/hero runtime assets when absent from base!
            if resolveCaseInsensitiveURL(base: gameDataDir, relComponents: comps) != nil {
                continue
            }
            if idx.basePaths.contains(rel) {
                continue
            }
            guard let payload = extractData(for: entry) else { continue }
            do {
                let targetURL = try materializeParentDirs(base: stageDir, relComponents: comps)
                try payload.write(to: targetURL, options: .atomic)
                extracted += 1
            } catch {
                continue
            }
        }
        return extracted
    }

    /// Path-like tokens in the stage's top-level `data/*.txt|*.xml` files that exist only in the Kingdoms
    /// campaign packs. Tokens may be written relative to `data/` or with a leading `data/`, with either
    /// slash style and any case.
    static func referencedKingdomsOnlyPaths(stageDir: URL, kingdomsEntries: [String: Entry]) -> [String] {
        guard !kingdomsEntries.isEmpty else { return [] }
        let dataDir = stageDir.appendingPathComponent("data", isDirectory: true)
        let files = referenceSourceFiles(dataDir: dataDir)
        guard !files.isEmpty else { return [] }
        guard let regex = try? NSRegularExpression(
            pattern: #"[A-Za-z0-9_\-./\\]+\.(?:evt|texture|tga|dds|cas|mesh|wav|spr|anim)\b"#,
            options: [.caseInsensitive]) else { return [] }
        var out: [String] = []
        var seen = Set<String>()
        for url in files.sorted(by: { $0.lastPathComponent < $1.lastPathComponent }) {
            let ext = url.pathExtension.lowercased()
            guard ext == "txt" || ext == "xml" || ext == "modeldb" else { continue }
            let resolved = url.resolvingSymlinksInPath()
            let size = (try? resolved.resourceValues(forKeys: [.fileSizeKey]).fileSize) ?? 0
            guard size > 0, size < 32 * 1024 * 1024, let raw = try? Data(contentsOf: resolved) else { continue }
            let text = String(decoding: raw, as: UTF8.self)
            let ns = text as NSString
            for m in regex.matches(in: text, range: NSRange(location: 0, length: ns.length)) {
                var tok = ns.substring(with: m.range).replacingOccurrences(of: "\\", with: "/").lowercased()
                while tok.hasPrefix("./") || tok.hasPrefix("/") { tok.removeFirst(tok.hasPrefix("./") ? 2 : 1) }
                var rel = tok.hasPrefix("data/") ? tok : "data/" + tok
                // Descr files name battlefield textures as .tga; the packs store them as .texture
                // (e.g. greek fire's greek_burning_smoke / smoke6_greek).
                if kingdomsEntries[rel] == nil, rel.hasSuffix(".tga") {
                    let stem = String(rel.dropLast(4))
                    if let alt = [stem + ".texture", rel + ".dds"].first(where: { kingdomsEntries[$0] != nil }) {
                        rel = alt
                    }
                }
                guard kingdomsEntries[rel] != nil, seen.insert(rel).inserted else { continue }
                out.append(rel)
            }
        }
        return out
    }

    /// Data files whose asset references are written relative to `data/`: top-level `data/*`,
    /// `data/unit_models/*.modeldb` and everything under `data/world/maps/` (campaign descr files,
    /// descr_faction_movies.xml, ...). Symlinked folders in the stage are followed.
    static func referenceSourceFiles(dataDir: URL) -> [URL] {
        let fm = FileManager.default
        var out: [URL] = []
        func list(_ dir: URL) -> [URL] {
            (try? fm.contentsOfDirectory(at: dir.resolvingSymlinksInPath(), includingPropertiesForKeys: nil)) ?? []
        }
        func isDir(_ u: URL) -> Bool {
            var d: ObjCBool = false
            return fm.fileExists(atPath: u.resolvingSymlinksInPath().path, isDirectory: &d) && d.boolValue
        }
        for u in list(dataDir) where !isDir(u) { out.append(u) }
        if let um = resolveCaseInsensitiveURL(base: dataDir, relComponents: ["unit_models"]) {
            for u in list(um) where u.pathExtension.lowercased() == "modeldb" { out.append(u) }
        }
        if let maps = resolveCaseInsensitiveURL(base: dataDir, relComponents: ["world", "maps"]) {
            var stack: [(URL, Int)] = [(maps, 0)]
            while let (dir, depth) = stack.popLast() {
                for u in list(dir) {
                    if isDir(u) {
                        if depth < 4 { stack.append((u, depth + 1)) }
                    } else {
                        out.append(u)
                    }
                }
            }
        }
        return out.sorted { $0.path < $1.path }
    }

    /// `evt_file` references in the stage's descr_event_effects.txt that exist nowhere (mod, base
    /// data/packs, Kingdoms packs) get a valid empty event file, so loading a battle cannot stop with
    /// FatalError 361 ("Unable to open ... .evt"). Returns how many stubs were written.
    @discardableResult
    static func stubMissingEventFiles(stageDir: URL, gameDataDir: URL?) -> Int {
        guard let gameDataDir else { return 0 }
        let comps = ["data", "descr_event_effects.txt"]
        guard let fx = resolveCaseInsensitiveURL(base: stageDir, relComponents: comps),
              let raw = try? Data(contentsOf: fx.resolvingSymlinksInPath()) else { return 0 }
        let idx = getOrBuildIndex(gameDataDir: gameDataDir)
        let text = String(decoding: raw, as: UTF8.self)
        var written = 0
        var seen = Set<String>()
        for line in text.components(separatedBy: .newlines) {
            let t = line.trimmingCharacters(in: .whitespaces)
            guard t.lowercased().hasPrefix("evt_file") else { continue }
            var tok = t.dropFirst("evt_file".count).trimmingCharacters(in: .whitespaces)
            if let semi = tok.firstIndex(of: ";") { tok = String(tok[..<semi]).trimmingCharacters(in: .whitespaces) }
            var rel = tok.replacingOccurrences(of: "\\", with: "/").lowercased()
            while rel.hasPrefix("/") { rel.removeFirst() }
            if !rel.hasPrefix("data/") { rel = "data/" + rel }
            guard rel.hasSuffix(".evt"), seen.insert(rel).inserted else { continue }
            let parts = rel.split(separator: "/").map(String.init)
            if resolveCaseInsensitiveURL(base: stageDir, relComponents: parts) != nil { continue }
            if resolveCaseInsensitiveURL(base: gameDataDir, relComponents: parts) != nil { continue }
            if idx.basePaths.contains(rel) || idx.kingdomsEntries[rel] != nil { continue }
            let stub = ";; Ironcrown: placeholder for a missing event file (no sound events)\n"
            if let target = try? materializeParentDirs(base: stageDir, relComponents: parts),
               (try? stub.data(using: .utf8)!.write(to: target, options: .atomic)) != nil {
                written += 1
            }
        }
        return written
    }

    /// Extracts all `.mesh` and `.texture` relative paths (`unit_models/...`) from a `battle_models.modeldb` text.
    static func extractModelDbAssetPaths(from text: String) -> [String] {
        let lines = text.components(separatedBy: .newlines)
        var out: [String] = []
        out.reserveCapacity(1024)
        var seen = Set<String>()
        for rawLine in lines {
            let trimmed = rawLine.trimmingCharacters(in: .whitespacesAndNewlines)
            guard !trimmed.isEmpty else { continue }
            guard let firstSpace = trimmed.firstIndex(where: { $0.isWhitespace }) else { continue }
            guard let strLen = Int(trimmed[..<firstSpace]), strLen > 0 else { continue }
            let afterSpaceIdx = trimmed.index(after: firstSpace)
            guard afterSpaceIdx < trimmed.endIndex else { continue }
            let tail = String(trimmed[afterSpaceIdx...])
            guard tail.utf8.count >= strLen else { continue }
            // Read up to strLen ASCII/Latin-1 bytes so paths containing spaces (e.g. "Final mordor_mordor_diff.texture") stay intact.
            let prefixBytes = Array(tail.utf8.prefix(strLen))
            let assetStr = (String(bytes: prefixBytes, encoding: .isoLatin1) ?? String(decoding: prefixBytes, as: UTF8.self))
                .replacingOccurrences(of: "\\", with: "/")
            let lower = assetStr.lowercased()
            guard lower.hasPrefix("unit_models/"),
                  lower.hasSuffix(".mesh") || lower.hasSuffix(".texture") else {
                continue
            }
            if seen.insert(lower).inserted {
                out.append(assetStr)
            }
        }
        return out
    }

    // MARK: - Helpers

    /// True when `relPath` (e.g. "data/siege_engines/catapult.modelReferencePoints") exists in the
    /// base game: loose under Medieval2Data, inside a base pack, or inside a Kingdoms campaign pack.
    static func baseGameContains(relPath: String, gameDataDir: URL) -> Bool {
        let canonical = canonicalizeArchivePath(relPath)
        let comps = canonical.split(separator: "/").map(String.init)
        if resolveCaseInsensitiveURL(base: gameDataDir, relComponents: comps) != nil {
            return true
        }
        let index = getOrBuildIndex(gameDataDir: gameDataDir)
        return index.basePaths.contains(canonical) || index.kingdomsEntries[canonical] != nil
    }

    private static func getOrBuildIndex(gameDataDir: URL) -> PackIndex {
        let cacheKey = gameDataDir.standardizedFileURL.path
        cacheLock.lock()
        if let existing = indexCache[cacheKey] {
            cacheLock.unlock()
            return existing
        }
        cacheLock.unlock()

        let fm = FileManager.default
        var basePaths = Set<String>()
        let basePacksDir = gameDataDir.appendingPathComponent("packs", isDirectory: true)
        if let baseFiles = try? fm.contentsOfDirectory(at: basePacksDir, includingPropertiesForKeys: nil) {
            for url in baseFiles.sorted(by: { $0.lastPathComponent < $1.lastPathComponent })
                where url.pathExtension.lowercased() == "pack" {
                for e in parsePackEntries(at: url) {
                    basePaths.insert(e.canonicalRelPath)
                }
            }
        }

        var kingdomsEntries: [String: Entry] = [:]
        let modsDir = gameDataDir.appendingPathComponent("mods", isDirectory: true)
        for campaign in ["crusades", "british_isles", "teutonic", "americas"] {
            let packsDir = modsDir
                .appendingPathComponent(campaign, isDirectory: true)
                .appendingPathComponent("packs", isDirectory: true)
            guard let packFiles = try? fm.contentsOfDirectory(at: packsDir, includingPropertiesForKeys: nil) else {
                continue
            }
            for url in packFiles.sorted(by: { $0.lastPathComponent < $1.lastPathComponent })
                where url.pathExtension.lowercased() == "pack" {
                for e in parsePackEntries(at: url) {
                    if kingdomsEntries[e.canonicalRelPath] == nil {
                        kingdomsEntries[e.canonicalRelPath] = e
                    }
                }
            }
        }

        let built = PackIndex(basePaths: basePaths, kingdomsEntries: kingdomsEntries)
        cacheLock.lock()
        indexCache[cacheKey] = built
        cacheLock.unlock()
        return built
    }

    private static func canonicalizeArchivePath(_ raw: String) -> String {
        var norm = raw
            .replacingOccurrences(of: "\\", with: "/")
            .precomposedStringWithCanonicalMapping
            .lowercased()
            .trimmingCharacters(in: CharacterSet(charactersIn: "/"))
        if norm.hasPrefix("mods/") {
            let dropMods = norm.dropFirst("mods/".count)
            if let slash = dropMods.firstIndex(of: "/") {
                norm = String(dropMods[dropMods.index(after: slash)...])
            }
        }
        return norm
    }

    private static func resolveCaseInsensitiveURL(base: URL, relComponents: [String]) -> URL? {
        let fm = FileManager.default
        var cur = base
        for (idx, comp) in relComponents.enumerated() {
            let direct = cur.appendingPathComponent(comp)
            if fm.fileExists(atPath: direct.path) {
                cur = direct
                continue
            }
            let target = comp.lowercased()
            guard let entries = try? fm.contentsOfDirectory(at: cur, includingPropertiesForKeys: nil),
                  let match = entries.first(where: { $0.lastPathComponent.precomposedStringWithCanonicalMapping.lowercased() == target }) else {
                return nil
            }
            cur = match
            if idx + 1 < relComponents.count {
                var isDir: ObjCBool = false
                guard fm.fileExists(atPath: cur.path, isDirectory: &isDir), isDir.boolValue else {
                    return nil
                }
            }
        }
        return cur
    }

    /// Walks `relComponents` inside `base`, copy-on-write replacing any symlinked directory
    /// with a real directory containing symlinks to its original children so writes never
    /// cross into the user's original mod folder.
    private static func materializeParentDirs(base: URL, relComponents: [String]) throws -> URL {
        let fm = FileManager.default
        var cur = base
        for i in 0..<(relComponents.count - 1) {
            let comp = relComponents[i]
            let existing = findChildCaseInsensitive(in: cur, named: comp)
            let nextURL = existing ?? cur.appendingPathComponent(comp, isDirectory: true)
            if (try? fm.destinationOfSymbolicLink(atPath: nextURL.path)) != nil {
                let targetPath = try fm.destinationOfSymbolicLink(atPath: nextURL.path)
                let resolvedTarget = URL(fileURLWithPath: targetPath, relativeTo: cur).standardizedFileURL
                let children = (try? fm.contentsOfDirectory(at: resolvedTarget, includingPropertiesForKeys: nil)) ?? []
                try fm.removeItem(at: nextURL)
                try fm.createDirectory(at: nextURL, withIntermediateDirectories: true)
                for child in children {
                    if child.lastPathComponent == ".DS_Store" { continue }
                    let linkDst = nextURL.appendingPathComponent(child.lastPathComponent)
                    try? fm.createSymbolicLink(atPath: linkDst.path, withDestinationPath: child.path)
                }
            } else if !fm.fileExists(atPath: nextURL.path) {
                try fm.createDirectory(at: nextURL, withIntermediateDirectories: true)
            }
            cur = nextURL
        }
        let leaf = relComponents[relComponents.count - 1]
        if let existingLeaf = findChildCaseInsensitive(in: cur, named: leaf) {
            return existingLeaf
        }
        return cur.appendingPathComponent(leaf, isDirectory: false)
    }

    private static func findChildCaseInsensitive(in dir: URL, named target: String) -> URL? {
        let lower = target.precomposedStringWithCanonicalMapping.lowercased()
        guard let entries = try? FileManager.default.contentsOfDirectory(at: dir, includingPropertiesForKeys: nil) else {
            return nil
        }
        return entries.first { $0.lastPathComponent.precomposedStringWithCanonicalMapping.lowercased() == lower }
    }

    @inline(__always)
    private static func readU32(_ data: Data, _ offset: Int) -> UInt32 {
        UInt32(data[offset])
            | (UInt32(data[offset + 1]) << 8)
            | (UInt32(data[offset + 2]) << 16)
            | (UInt32(data[offset + 3]) << 24)
    }
}
