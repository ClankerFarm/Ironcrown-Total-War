import CryptoKit
import Foundation

struct GitHubReleaseInfo: Equatable, Identifiable {
    let id: Int
    let tagName: String
    let name: String
    let body: String
    let prerelease: Bool
    let publishedAt: String
    let htmlURL: URL
    let assetURL: URL
    let assetName: String
    let sha256SumsURL: URL?
    let version: SemVer
}

enum UpdateStatus: Equatable {
    case idle
    case checking
    case upToDate
    case noReleasesYet
    case updateAvailable(GitHubReleaseInfo)
    case downloading(String)
    case installing(String)
    case error(String)
}

private struct GHAssetDTO: Decodable {
    let name: String
    let browser_download_url: String
}

private struct GHReleaseDTO: Decodable {
    let id: Int
    let tag_name: String
    let name: String?
    let body: String?
    let draft: Bool
    let prerelease: Bool
    let published_at: String?
    let html_url: String
    let assets: [GHAssetDTO]
}

@MainActor
final class GitHubUpdater: ObservableObject {
    @Published var status: UpdateStatus = .idle
    @Published var currentVersion: String
    @Published var latestRelease: GitHubReleaseInfo?
    @Published var logLines: [String] = []

    init(currentVersion: String? = nil) {
        if let v = currentVersion {
            self.currentVersion = v
        } else if let plistVer = Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String {
            self.currentVersion = plistVer
        } else {
            self.currentVersion = AppConstants.defaultVersion
        }
    }

    private func appendLog(_ line: String) {
        logLines.append(line)
    }

    func checkForUpdates() async {
        status = .checking
        let apiURL = URL(string: "https://api.github.com/repos/\(AppConstants.repoSlug)/releases?per_page=20")!
        var req = URLRequest(url: apiURL)
        req.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        req.setValue("\(AppConstants.appName)/\(currentVersion)", forHTTPHeaderField: "User-Agent")
        req.timeoutInterval = 15

        do {
            let (data, resp) = try await URLSession.shared.data(for: req)
            if let http = resp as? HTTPURLResponse, http.statusCode == 404 {
                status = .noReleasesYet
                return
            }
            if let http = resp as? HTTPURLResponse, !(200...299).contains(http.statusCode) {
                status = .error("GitHub API returned HTTP \(http.statusCode)")
                return
            }

            let releases = try JSONDecoder().decode([GHReleaseDTO].self, from: data)
            let candidates: [GitHubReleaseInfo] = releases.compactMap { dto in
                guard !dto.draft,
                      let ver = SemVer(dto.tag_name),
                      let html = URL(string: dto.html_url) else {
                    return nil
                }
                let preferredAsset = dto.assets.first(where: {
                    $0.name.hasSuffix(".dmg") && $0.name.localizedCaseInsensitiveContains(AppConstants.appName)
                }) ?? dto.assets.first(where: { $0.name.hasSuffix(".dmg") })
                    ?? dto.assets.first(where: {
                        $0.name.hasSuffix(".zip") && $0.name.localizedCaseInsensitiveContains(AppConstants.appName)
                    })
                    ?? dto.assets.first(where: { $0.name.hasSuffix(".zip") })

                guard let preferredAsset, let assetURL = URL(string: preferredAsset.browser_download_url) else {
                    return nil
                }
                let sumsURL = dto.assets
                    .first(where: { $0.name == "SHA256SUMS.txt" })
                    .flatMap { URL(string: $0.browser_download_url) }

                return GitHubReleaseInfo(
                    id: dto.id,
                    tagName: dto.tag_name,
                    name: dto.name ?? dto.tag_name,
                    body: dto.body ?? "",
                    prerelease: dto.prerelease,
                    publishedAt: dto.published_at ?? "",
                    htmlURL: html,
                    assetURL: assetURL,
                    assetName: preferredAsset.name,
                    sha256SumsURL: sumsURL,
                    version: ver
                )
            }

            guard let best = candidates.max(by: { $0.version < $1.version }) else {
                latestRelease = nil
                status = .noReleasesYet
                return
            }
            latestRelease = best

            if let cur = SemVer(currentVersion), cur < best.version {
                status = .updateAvailable(best)
            } else {
                status = .upToDate
            }
        } catch {
            status = .error("Update check failed: \(error.localizedDescription)")
        }
    }

    func installAppUpdate(release: GitHubReleaseInfo) async {
        do {
            let newApp = try await downloadAndExtractApp(release: release)
            let targetApp = Bundle.main.bundleURL
            status = .installing("Installing \(AppConstants.appName) \(release.tagName) and relaunching…")
            try spawnSelfSwapAndExit(newApp: newApp, targetApp: targetApp)
        } catch {
            status = .error(error.localizedDescription)
        }
    }

    func downloadAndInstallSDK(
        forVersion version: String,
        onProgress: @escaping @MainActor (String, Double) -> Void
    ) async throws -> URL {
        onProgress("Checking GitHub Releases for Ironcrown SDK v\(version)…", 0.02)

        let apiURL = URL(string: "https://api.github.com/repos/\(AppConstants.repoSlug)/releases?per_page=20")!
        var req = URLRequest(url: apiURL)
        req.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        req.setValue("\(AppConstants.appName)/\(currentVersion)", forHTTPHeaderField: "User-Agent")
        req.timeoutInterval = 20

        let (data, resp) = try await URLSession.shared.data(for: req)
        if let http = resp as? HTTPURLResponse, !(200...299).contains(http.statusCode) {
            throw NSError(domain: "GitHubUpdater", code: http.statusCode, userInfo: [
                NSLocalizedDescriptionKey: "GitHub Releases returned HTTP \(http.statusCode) while looking for the SDK."
            ])
        }

        let releases = try JSONDecoder().decode([GHReleaseDTO].self, from: data)
        struct SDKCandidate {
            let version: SemVer
            let tagName: String
            let sdkAsset: GHAssetDTO
            let sumsAsset: GHAssetDTO?
        }

        let candidates: [SDKCandidate] = releases.compactMap { dto in
            guard !dto.draft,
                  let ver = SemVer(dto.tag_name),
                  let sdkAsset = dto.assets.first(where: {
                      $0.name.hasPrefix("Ironcrown-SDK-") && $0.name.hasSuffix(".tar.gz")
                  }) else {
                return nil
            }
            let sumsAsset = dto.assets.first(where: { $0.name == "SHA256SUMS.txt" })
            return SDKCandidate(version: ver, tagName: dto.tag_name, sdkAsset: sdkAsset, sumsAsset: sumsAsset)
        }

        let targetVer = SemVer(version)
        let chosen = candidates.first(where: {
            $0.tagName == "v\(version)" || $0.tagName == version || (targetVer != nil && $0.version == targetVer)
        }) ?? candidates.max(by: { $0.version < $1.version })

        guard let chosen, let sdkURL = URL(string: chosen.sdkAsset.browser_download_url) else {
            throw NSError(domain: "GitHubUpdater", code: 404, userInfo: [
                NSLocalizedDescriptionKey: "No Ironcrown-SDK-*.tar.gz asset was found on GitHub Releases for v\(version)."
            ])
        }

        onProgress("Downloading \(chosen.sdkAsset.name)…", 0.05)

        let fm = FileManager.default
        let workDir = fm.temporaryDirectory.appendingPathComponent("ironcrown-sdk-\(UUID().uuidString)", isDirectory: true)
        try fm.createDirectory(at: workDir, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: workDir) }

        var dlReq = URLRequest(url: sdkURL)
        dlReq.setValue("\(AppConstants.appName)/\(currentVersion)", forHTTPHeaderField: "User-Agent")
        let (tmpTarURL, dlResp) = try await URLSession.shared.download(for: dlReq)
        if let http = dlResp as? HTTPURLResponse, !(200...299).contains(http.statusCode) {
            throw NSError(domain: "GitHubUpdater", code: http.statusCode, userInfo: [
                NSLocalizedDescriptionKey: "SDK download failed (HTTP \(http.statusCode))."
            ])
        }

        let localTar = workDir.appendingPathComponent(chosen.sdkAsset.name)
        try fm.moveItem(at: tmpTarURL, to: localTar)

        if let sumsAsset = chosen.sumsAsset, let sumsURL = URL(string: sumsAsset.browser_download_url) {
            onProgress("Verifying SDK SHA-256 checksum…", 0.08)
            var sreq = URLRequest(url: sumsURL)
            sreq.setValue("\(AppConstants.appName)/\(currentVersion)", forHTTPHeaderField: "User-Agent")
            let (sumsData, sumsResp) = try await URLSession.shared.data(for: sreq)
            if let http = sumsResp as? HTTPURLResponse, (200...299).contains(http.statusCode),
               let sumsText = String(data: sumsData, encoding: .utf8),
               let expected = expectedSha256(in: sumsText, fileName: chosen.sdkAsset.name) {
                let actual = try sha256Hex(of: localTar)
                guard actual.lowercased() == expected.lowercased() else {
                    throw NSError(domain: "GitHubUpdater", code: 2, userInfo: [
                        NSLocalizedDescriptionKey: "SHA-256 mismatch for \(chosen.sdkAsset.name)."
                    ])
                }
            }
        }

        onProgress("Extracting \(chosen.sdkAsset.name)…", 0.10)
        let extractDir = workDir.appendingPathComponent("extracted", isDirectory: true)
        try fm.createDirectory(at: extractDir, withIntermediateDirectories: true)
        try await runProcess("/usr/bin/tar", ["-xzf", localTar.path, "-C", extractDir.path])

        let extractedSDK = extractDir.appendingPathComponent("sdk", isDirectory: true)
        guard fm.fileExists(atPath: extractedSDK.appendingPathComponent("sdk-manifest.json").path) else {
            throw NSError(domain: "GitHubUpdater", code: 3, userInfo: [
                NSLocalizedDescriptionKey: "Extracted SDK archive is missing sdk/sdk-manifest.json."
            ])
        }

        let destSDK = AppConstants.sdkDir(for: version)
        try fm.createDirectory(at: destSDK.deletingLastPathComponent(), withIntermediateDirectories: true)
        if fm.fileExists(atPath: destSDK.path) {
            try fm.removeItem(at: destSDK)
        }
        try fm.moveItem(at: extractedSDK, to: destSDK)
        onProgress("Ironcrown SDK v\(version) ready.", 0.12)
        return destSDK
    }

    private func downloadAndExtractApp(release: GitHubReleaseInfo) async throws -> URL {
        status = .downloading("Downloading \(release.assetName)…")
        appendLog("Downloading \(release.assetURL.absoluteString)")

        let fm = FileManager.default
        let workDir = fm.temporaryDirectory.appendingPathComponent("ironcrown-update-\(UUID().uuidString)", isDirectory: true)
        try fm.createDirectory(at: workDir, withIntermediateDirectories: true)

        var req = URLRequest(url: release.assetURL)
        req.setValue("\(AppConstants.appName)/\(currentVersion)", forHTTPHeaderField: "User-Agent")
        let (tmpURL, resp) = try await URLSession.shared.download(for: req)
        if let http = resp as? HTTPURLResponse, !(200...299).contains(http.statusCode) {
            throw NSError(domain: "GitHubUpdater", code: http.statusCode, userInfo: [
                NSLocalizedDescriptionKey: "Download failed (HTTP \(http.statusCode))"
            ])
        }

        let localAsset = workDir.appendingPathComponent(release.assetName)
        try fm.moveItem(at: tmpURL, to: localAsset)

        if let sumsURL = release.sha256SumsURL {
            status = .downloading("Verifying SHA-256 checksum…")
            var sreq = URLRequest(url: sumsURL)
            sreq.setValue("\(AppConstants.appName)/\(currentVersion)", forHTTPHeaderField: "User-Agent")
            let (sumsData, sumsResp) = try await URLSession.shared.data(for: sreq)
            if let http = sumsResp as? HTTPURLResponse, (200...299).contains(http.statusCode),
               let sumsText = String(data: sumsData, encoding: .utf8) {
                let actual = try sha256Hex(of: localAsset)
                if let expected = expectedSha256(in: sumsText, fileName: release.assetName) {
                    guard actual.lowercased() == expected.lowercased() else {
                        throw NSError(domain: "GitHubUpdater", code: 2, userInfo: [
                            NSLocalizedDescriptionKey: "SHA-256 mismatch for \(release.assetName)"
                        ])
                    }
                    appendLog("SHA-256 verified: \(actual)")
                }
            }
        }

        let extractDir = workDir.appendingPathComponent("extracted", isDirectory: true)
        try fm.createDirectory(at: extractDir, withIntermediateDirectories: true)

        if localAsset.pathExtension.lowercased() == "dmg" {
            status = .installing("Mounting \(release.assetName)…")
            let mountDir = workDir.appendingPathComponent("mount", isDirectory: true)
            try fm.createDirectory(at: mountDir, withIntermediateDirectories: true)
            try await runProcess("/usr/bin/hdiutil", [
                "attach", "-nobrowse", "-readonly", "-mountpoint", mountDir.path, localAsset.path
            ])
            var copyError: Error?
            do {
                let mountedApp = mountDir.appendingPathComponent("\(AppConstants.appName).app")
                let sourceApp: URL
                if fm.fileExists(atPath: mountedApp.path) {
                    sourceApp = mountedApp
                } else if let found = try fm.contentsOfDirectory(at: mountDir, includingPropertiesForKeys: nil)
                    .first(where: { $0.pathExtension == "app" }) {
                    sourceApp = found
                } else {
                    throw NSError(domain: "GitHubUpdater", code: 3, userInfo: [
                        NSLocalizedDescriptionKey: "Disk image did not contain \(AppConstants.appName).app"
                    ])
                }
                let copiedApp = extractDir.appendingPathComponent("\(AppConstants.appName).app")
                try await runProcess("/usr/bin/ditto", [sourceApp.path, copiedApp.path])
            } catch {
                copyError = error
            }
            try? await runProcess("/usr/bin/hdiutil", ["detach", mountDir.path, "-force"])
            if let copyError {
                throw copyError
            }
            return extractDir.appendingPathComponent("\(AppConstants.appName).app")
        }

        status = .installing("Extracting \(release.assetName)…")
        try await runProcess("/usr/bin/ditto", ["-xk", localAsset.path, extractDir.path])

        let expectedApp = extractDir.appendingPathComponent("\(AppConstants.appName).app")
        if fm.fileExists(atPath: expectedApp.path) {
            return expectedApp
        }
        if let found = try fm.contentsOfDirectory(at: extractDir, includingPropertiesForKeys: nil)
            .first(where: { $0.pathExtension == "app" }) {
            return found
        }
        throw NSError(domain: "GitHubUpdater", code: 3, userInfo: [
            NSLocalizedDescriptionKey: "Extracted archive did not contain \(AppConstants.appName).app"
        ])
    }

    private func sha256Hex(of fileURL: URL) throws -> String {
        let data = try Data(contentsOf: fileURL)
        let digest = SHA256.hash(data: data)
        return digest.map { String(format: "%02x", $0) }.joined()
    }

    private func expectedSha256(in sumsText: String, fileName: String) -> String? {
        for line in sumsText.split(separator: "\n") {
            let cols = line.split(whereSeparator: { $0 == " " || $0 == "\t" })
            if cols.count >= 2 && cols[1].hasSuffix(fileName) {
                return String(cols[0])
            }
        }
        return nil
    }

    private func runProcess(_ executable: String, _ args: [String]) async throws {
        try await withCheckedThrowingContinuation { (cont: CheckedContinuation<Void, Error>) in
            DispatchQueue.global(qos: .userInitiated).async { [weak self] in
                let proc = Process()
                proc.executableURL = URL(fileURLWithPath: executable)
                proc.arguments = args
                let pipe = Pipe()
                proc.standardOutput = pipe
                proc.standardError = pipe
                pipe.fileHandleForReading.readabilityHandler = { handle in
                    let d = handle.availableData
                    if !d.isEmpty, let s = String(data: d, encoding: .utf8) {
                        Task { @MainActor [weak self] in
                            for line in s.split(separator: "\n") {
                                self?.appendLog(String(line))
                            }
                        }
                    }
                }
                do {
                    try proc.run()
                    proc.waitUntilExit()
                    pipe.fileHandleForReading.readabilityHandler = nil
                    if proc.terminationStatus == 0 {
                        cont.resume()
                    } else {
                        cont.resume(throwing: NSError(
                            domain: "GitHubUpdater",
                            code: Int(proc.terminationStatus),
                            userInfo: [NSLocalizedDescriptionKey: "Process \(executable) exited with code \(proc.terminationStatus)"]
                        ))
                    }
                } catch {
                    pipe.fileHandleForReading.readabilityHandler = nil
                    cont.resume(throwing: error)
                }
            }
        }
    }

    private func spawnSelfSwapAndExit(newApp: URL, targetApp: URL) throws {
        let pid = ProcessInfo.processInfo.processIdentifier
        let scriptURL = FileManager.default.temporaryDirectory
            .appendingPathComponent("ironcrown-swap-\(UUID().uuidString).sh")
        let script = """
        #!/bin/bash
        while kill -0 \(pid) 2>/dev/null; do sleep 0.2; done
        rm -rf "\(targetApp.path)"
        mv "\(newApp.path)" "\(targetApp.path)"
        open "\(targetApp.path)"
        rm -f "\(scriptURL.path)"
        """
        try script.write(to: scriptURL, atomically: true, encoding: .utf8)
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/bin/bash")
        proc.arguments = [scriptURL.path]
        try proc.run()
        exit(0)
    }
}
