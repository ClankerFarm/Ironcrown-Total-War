import AppKit
import Foundation

@MainActor
final class IroncrownViewModel: ObservableObject {
    @Published var settings: LauncherSettings {
        didSet {
            settings.save()
            refreshModCompatibility()
        }
    }
    @Published var activeModCompatibility: ModCompatibilityReport?
    @Published var isRunning: Bool = false
    @Published var launchError: String?
    /// How the picture-size fix went on the previous launch, from its log.
    let lastViewportFix = ViewportFixReport.load(from: AppConstants.latestLaunchLogURL)

    // Feral game install & default mod state
    @Published var gameInputPath: String {
        didSet {
            UserDefaults.standard.set(gameInputPath, forKey: "ironcrownFeral.gameInputPath")
            validation = FeralInstallValidation.validate(selectedPath: gameInputPath)
        }
    }
    @Published var modDirPath: String {
        didSet {
            UserDefaults.standard.set(modDirPath, forKey: "ironcrownFeral.modDirPath")
            refreshModConfigs()
            refreshModCompatibility()
        }
    }
    @Published var availableConfigs: [String] = []
    @Published var selectedCfg: String {
        didSet { UserDefaults.standard.set(selectedCfg, forKey: "ironcrownFeral.selectedCfg") }
    }
    @Published var useDefaultMod: Bool = false
    @Published var validation: FeralInstallValidation

    // Mod installer extraction state
    @Published var isExtractingMod: Bool = false
    @Published var modExtractProgress: Double = 0
    @Published var modExtractStatus: String = ""
    @Published var modExtractError: String?
    @Published private(set) var isUninstallingMod: Bool = false
    @Published var modUninstallMessage: String?

    // Diagnostic & cache state
    @Published var lastExportedDiagnosticURL: URL?
    @Published var diagnosticExportMessage: String?
    @Published var diagnosticExportError: String?
    @Published var cacheRebuildMessage: String?

    private var gameProcess: Process?
    private var extractProcess: Process?
    private var extractTask: Task<Void, Never>?
    private var lastAnalyzedModKey: String = ""
    private var compatAnalysisTask: Task<Void, Never>?

    @Published private(set) var isPreparingESTW = false
    @Published private(set) var estwPreparationError: String?

    init() {
        let loadedSettings = LauncherSettings.load()
        self.settings = loadedSettings

        let fm = FileManager.default
        let savedGame = UserDefaults.standard.string(forKey: "ironcrownFeral.gameInputPath") ?? ""
        let savedMod = UserDefaults.standard.string(forKey: "ironcrownFeral.modDirPath") ?? ""
        let savedCfg = UserDefaults.standard.string(forKey: "ironcrownFeral.selectedCfg") ?? ""

        var initialGame = savedGame
        if initialGame.isEmpty || !FeralInstallValidation.validate(selectedPath: initialGame).isValid {
            if let detected = Self.detectFeralInstallPath() {
                initialGame = detected
            }
        }

        let initialMod = (!savedMod.isEmpty && fm.fileExists(atPath: savedMod)) ? savedMod : ""

        self.gameInputPath = initialGame
        self.modDirPath = initialMod
        self.selectedCfg = savedCfg
        self.useDefaultMod = !initialMod.isEmpty
        self.validation = FeralInstallValidation.validate(selectedPath: initialGame)

        refreshModConfigs()

        if settings.launchMode == .mod,
           let custom = settings.customModDir, !custom.isEmpty,
           let exeURL = ModInstallerExtractor.detectInstaller(at: URL(fileURLWithPath: custom)),
           let cached = ModInstallerExtractor.findCachedExtraction(for: exeURL) {
            settings.customModDir = cached.path
            settings.customModCfg = ModDiscovery.discoverConfigs(in: cached.path).first ?? ""
        }
        refreshModCompatibility(force: true)
    }

    static func detectFeralInstallPath() -> String? {
        for cand in FeralInstallValidation.autoDetectCandidates(bundleURL: Bundle.main.bundleURL) {
            let check = FeralInstallValidation.validate(selectedPath: cand.path)
            if check.isValid {
                return check.resolvedInstallDir
            }
        }
        return nil
    }

    func autoDetectGameInstall() {
        if let detected = Self.detectFeralInstallPath() {
            gameInputPath = detected
        } else {
            launchError = "Couldn’t find Medieval II: Total War. Choose the game folder in Setup."
        }
    }

    func refreshModCompatibility(force: Bool = false) {
        let dir = (settings.launchMode == .mod) ? activeModDir : ""
        let overlay = (settings.launchMode == .mod) ? activeOverlayDir : nil
        let key = "\(settings.launchMode.rawValue)|\(dir)|\(overlay ?? "")"
        if !force && key == lastAnalyzedModKey { return }
        lastAnalyzedModKey = key
        compatAnalysisTask?.cancel()
        activeModCompatibility = nil

        guard !dir.isEmpty else {
            activeModCompatibility = nil
            return
        }
        var isDir: ObjCBool = false
        guard FileManager.default.fileExists(atPath: dir, isDirectory: &isDir), isDir.boolValue else {
            activeModCompatibility = nil
            return
        }

        compatAnalysisTask = Task { [weak self] in
            let report = await Task.detached(priority: .utility) {
                ModCompatibilityAnalyzer.analyze(modDir: dir, overlayDir: overlay)
            }.value
            guard !Task.isCancelled, let self else { return }
            if self.activeModDir == dir && self.activeOverlayDir == overlay && self.settings.launchMode == .mod {
                self.activeModCompatibility = report
            }
        }
    }

    var activeLaunchPlan: EffectiveLaunchPlan {
        EffectiveLaunchPlan.resolve(
            settings.makeLaunchInput(
                hasActiveMod: settings.launchMode == .mod && !activeModDir.isEmpty,
                modCompatibility: activeModCompatibility
            )
        )
    }

    var isEngineReady: Bool {
        validation.isValid
    }

    var bundledVersion: String {
        Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? AppConstants.defaultVersion
    }

    var bundledExtenderDylibURL: URL? {
        let fm = FileManager.default
        if let resDylib = Bundle.main.resourceURL?
            .appendingPathComponent("extender/libironcrown_feral.dylib"),
           fm.fileExists(atPath: resDylib.path) {
            return resDylib
        }
        var cur = Bundle.main.bundleURL.deletingLastPathComponent()
        for _ in 0..<5 {
            let distDylib = cur.appendingPathComponent(
                "dist/Ironcrown.app/Contents/Resources/extender/libironcrown_feral.dylib"
            )
            if fm.fileExists(atPath: distDylib.path) {
                return distDylib
            }
            cur = cur.deletingLastPathComponent()
        }
        return nil
    }

    var hasBundledExtender: Bool {
        bundledExtenderDylibURL != nil
    }

    var hasInnoextract: Bool {
        ModInstallerExtractor.findInnoextractBinary() != nil
    }

    var isSteamInstalled: Bool {
        let fm = FileManager.default
        let systemSteam = "/Applications/Steam.app"
        let userSteam = fm.homeDirectoryForCurrentUser.appendingPathComponent("Applications/Steam.app").path
        return fm.fileExists(atPath: systemSteam) || fm.fileExists(atPath: userSteam)
    }

    var isSteamRunning: Bool {
        NSWorkspace.shared.runningApplications.contains { app in
            app.bundleIdentifier == "com.valvesoftware.steam"
        }
    }

    var activeGameDir: String {
        validation.resolvedInstallDir
    }

    var activeModDir: String {
        guard settings.launchMode == .mod else { return "" }
        if let custom = settings.customModDir, !custom.isEmpty {
            return custom
        }
        return modDirPath
    }

    var activeModCfg: String {
        guard settings.launchMode == .mod else { return "" }
        if let custom = settings.customModCfg, !custom.isEmpty {
            return custom
        }
        if !activeModDir.isEmpty && settings.customModDir != nil {
            return ModDiscovery.discoverConfigs(in: activeModDir).first ?? ""
        }
        return selectedCfg
    }

    var activeModDisplayName: String {
        if settings.launchMode == .vanilla || activeModDir.isEmpty {
            return "Medieval II: Total War (Base Game)"
        }
        let folder = URL(fileURLWithPath: activeModDir).lastPathComponent
        if folder == "The_Elder_Scrolls" {
            return "The Elder Scrolls: Total War"
        }
        return folder.replacingOccurrences(of: "_", with: " ")
    }

    var availableConfigsForActiveMod: [String] {
        ModDiscovery.discoverConfigs(in: activeModDir)
    }

    var activeModIsUnextractedInstaller: Bool {
        guard settings.launchMode == .mod, !activeModDir.isEmpty else { return false }
        return ModInstallerExtractor.detectInstaller(at: URL(fileURLWithPath: activeModDir)) != nil
    }

    func refreshModConfigs() {
        availableConfigs = ModDiscovery.discoverConfigs(in: modDirPath)
        if availableConfigs.isEmpty {
            selectedCfg = ""
        } else if !availableConfigs.contains(selectedCfg) {
            selectedCfg = availableConfigs[0]
        }
    }

    private func defaultModsDirectory() -> URL? {
        let fm = FileManager.default
        var cur = Bundle.main.bundleURL.deletingLastPathComponent()
        for _ in 0..<6 {
            for rel in ["local-mods", "Mods"] {
                let candidate = cur.appendingPathComponent(rel, isDirectory: true)
                var isDir: ObjCBool = false
                if fm.fileExists(atPath: candidate.path, isDirectory: &isDir), isDir.boolValue {
                    return candidate
                }
            }
            let parent = cur.deletingLastPathComponent()
            if parent.path == cur.path { break }
            cur = parent
        }
        return nil
    }

    func pickGameSource() {
        let panel = NSOpenPanel()
        panel.title = "Select Feral Medieval II: Total War Folder or .app"
        panel.canChooseDirectories = true
        panel.canChooseFiles = true
        panel.allowsMultipleSelection = false
        if !gameInputPath.isEmpty {
            panel.directoryURL = URL(fileURLWithPath: gameInputPath, isDirectory: true)
        }
        if let url = panel.runModal() == .OK ? panel.url : nil {
            gameInputPath = url.path
        }
    }

    func pickModFolder() {
        let panel = NSOpenPanel()
        panel.title = "Select Mod Folder or Installer (.exe)"
        panel.canChooseDirectories = true
        panel.canChooseFiles = true
        panel.allowsMultipleSelection = false
        if let dir = defaultModsDirectory() {
            panel.directoryURL = dir
        }
        if let url = panel.runModal() == .OK ? panel.url : nil {
            handleSelectedModURL(url, forSetup: true)
        }
    }

    func chooseModFolder() {
        let panel = NSOpenPanel()
        panel.title = "Select Mod Folder or Installer (.exe)"
        panel.canChooseDirectories = true
        panel.canChooseFiles = true
        panel.allowsMultipleSelection = false
        if !activeModDir.isEmpty {
            panel.directoryURL = URL(fileURLWithPath: activeModDir).deletingLastPathComponent()
        } else if let dir = defaultModsDirectory() {
            panel.directoryURL = dir
        }
        if panel.runModal() == .OK, let url = panel.url {
            handleSelectedModURL(url, forSetup: false)
        }
    }

    func handleSelectedModURL(_ url: URL, forSetup: Bool, autoLaunchAfterExtract: Bool = false) {
        guard !isExtractingMod, !isUninstallingMod else { return }
        modExtractError = nil
        modUninstallMessage = nil

        if let exeURL = ModInstallerExtractor.detectInstaller(at: url) {
            if let cached = ModInstallerExtractor.findCachedExtraction(for: exeURL) {
                applyResolvedModDirectory(cached, forSetup: forSetup)
                if autoLaunchAfterExtract {
                    launchGame()
                }
                return
            }

            guard let destinationParent = confirmExtractionDestination(for: exeURL) else {
                modExtractStatus = "Mod extraction cancelled"
                return
            }

            isExtractingMod = true
            modExtractProgress = 0.01
            modExtractStatus = "Starting extraction for \(exeURL.lastPathComponent)…"

            extractTask = Task { [weak self] in
                guard let self else { return }
                defer {
                    self.extractTask = nil
                    self.extractProcess = nil
                    self.isExtractingMod = false
                }

                do {
                    let extractedURL = try await ModInstallerExtractor.extract(
                        exeURL: exeURL,
                        destinationParent: destinationParent,
                        onProcessStarted: { [weak self] proc in
                            Task { @MainActor [weak self] in
                                self?.extractProcess = proc
                            }
                        },
                        onProgress: { [weak self] pct, msg in
                            Task { @MainActor [weak self] in
                                self?.modExtractProgress = pct
                                self?.modExtractStatus = msg
                            }
                        }
                    )
                    self.applyResolvedModDirectory(extractedURL, forSetup: forSetup)
                    if autoLaunchAfterExtract {
                        self.isExtractingMod = false
                        self.launchGame()
                    }
                } catch is CancellationError {
                    self.modExtractStatus = "Mod extraction cancelled"
                } catch ModInstallerError.cancelled {
                    self.modExtractStatus = "Mod extraction cancelled"
                } catch {
                    self.modExtractError = error.localizedDescription
                }
            }
            return
        }

        var isDir: ObjCBool = false
        if FileManager.default.fileExists(atPath: url.path, isDirectory: &isDir), isDir.boolValue {
            applyResolvedModDirectory(url, forSetup: forSetup)
        } else {
            modExtractError = "Can’t open “\(url.lastPathComponent)”. Choose a mod folder or a supported .exe installer."
        }
    }

    /// Asks the user to confirm where an installer gets unpacked. Defaults to the installer's own
    /// folder; "Choose Another Folder…" lets them pick somewhere else, then asks again to confirm.
    /// Returns nil when the user cancels.
    private func confirmExtractionDestination(for exeURL: URL) -> URL? {
        var destination = ModInstallerExtractor.defaultDestination(for: exeURL)
        while true {
            let alert = NSAlert()
            alert.alertStyle = .informational
            alert.messageText = "Extract \(exeURL.lastPathComponent)?"
            alert.informativeText = """
            The mod will be unpacked into a new folder inside:

            \(destination.path)

            This only happens once; later launches reuse the extracted mod. The installer itself is not modified.
            """
            alert.addButton(withTitle: "Extract Here")
            alert.addButton(withTitle: "Choose Another Folder…")
            alert.addButton(withTitle: "Cancel")

            switch alert.runModal() {
            case .alertFirstButtonReturn:
                return destination
            case .alertSecondButtonReturn:
                let panel = NSOpenPanel()
                panel.title = "Choose Where to Extract \(exeURL.lastPathComponent)"
                panel.prompt = "Select Folder"
                panel.canChooseDirectories = true
                panel.canChooseFiles = false
                panel.canCreateDirectories = true
                panel.allowsMultipleSelection = false
                panel.directoryURL = destination
                if panel.runModal() == .OK, let url = panel.url {
                    destination = url
                }
            default:
                return nil
            }
        }
    }

    /// Set only when the active mod folder was extracted by this launcher (and has a file list).
    var activeModExtractionRecord: ExtractedModRecord? {
        guard !activeModDir.isEmpty else { return nil }
        return ModInstallerExtractor.extractionRecord(forModDir: URL(fileURLWithPath: activeModDir))
    }

    func uninstallActiveExtractedMod() {
        guard !isRunning, !isExtractingMod, !isUninstallingMod,
              let record = activeModExtractionRecord else { return }
        modExtractError = nil
        modUninstallMessage = nil
        let fileCount = (try? ModInstallerExtractor.loadManifest(record).files.count) ?? 0

        let alert = NSAlert()
        alert.alertStyle = .warning
        alert.messageText = "Uninstall \(record.modDir.lastPathComponent)?"
        alert.informativeText = """
        This removes the \(fileCount) files Ironcrown extracted into:

        \(record.modDir.path)

        Files you added there yourself are kept. The installer (\(record.receipt.installerFileName)) and your saves are not touched, so you can extract again later.
        """
        alert.addButton(withTitle: "Uninstall")
        alert.addButton(withTitle: "Cancel")
        if #available(macOS 11.0, *) {
            alert.buttons.first?.hasDestructiveAction = true
        }
        guard alert.runModal() == .alertFirstButtonReturn else { return }

        let modPath = record.modDir.standardizedFileURL.path
        let installerPath = record.receipt.installerPath
        isUninstallingMod = true
        Task { [weak self] in
            let outcome: Result<ModUninstallResult, Error> = await Task.detached {
                Result { try ModInstallerExtractor.uninstall(record) }
            }.value
            guard let self else { return }
            self.isUninstallingMod = false
            switch outcome {
            case .success(let result):
                self.pointSelectionAway(fromRemovedModPath: modPath, installerPath: installerPath)
                var msg = result.movedToTrash
                    ? "Uninstalled — the extracted folder was moved to the Trash."
                    : "Uninstalled — removed \(result.removedFiles) extracted files."
                if result.keptUserFiles > 0 {
                    msg += " Kept \(result.keptUserFiles) file(s) you added."
                }
                self.modUninstallMessage = msg
            case .failure(let error):
                self.modExtractError = "Uninstall failed: \(error.localizedDescription)"
            }
        }
    }

    /// After an uninstall, point any selection that used the removed folder back at its installer
    /// (so Play can offer to extract again), or clear it when the installer is gone.
    private func pointSelectionAway(fromRemovedModPath modPath: String, installerPath: String) {
        let installerExists = FileManager.default.fileExists(atPath: installerPath)
        func matches(_ path: String?) -> Bool {
            guard let path, !path.isEmpty else { return false }
            return URL(fileURLWithPath: path).standardizedFileURL.path == modPath
        }
        if matches(settings.customModDir) {
            settings.customModDir = installerExists ? installerPath : nil
            settings.customModCfg = nil
        }
        if matches(modDirPath) {
            if installerExists {
                modDirPath = installerPath
            } else {
                clearDefaultMod()
            }
        }
        refreshModCompatibility(force: true)
    }

    func extractActiveModInstaller() {
        guard settings.launchMode == .mod, !activeModDir.isEmpty else { return }
        handleSelectedModURL(URL(fileURLWithPath: activeModDir), forSetup: false, autoLaunchAfterExtract: false)
    }

    /// The Elder Scrolls Unofficial Patch folder is an add-on, not a standalone mod (its descr_engines
    /// etc. reference files that only the base mod has -> FatalError 361). When it is picked directly,
    /// run the base "The_Elder_Scrolls" mod with the patch as overlay (Elder Scrolls Edition = UP).
    private func redirectESTWPatchSelection(_ url: URL) -> URL {
        guard !ESTWPackage.isOriginal(url.path), ESTWAddOn.unofficialPatch.matches(url) else { return url }
        let parent = url.deletingLastPathComponent()
        let candidates = ["The_Elder_Scrolls", "The Elder Scrolls", "The_Elder_Scrolls_TW"]
            .map { parent.appendingPathComponent($0, isDirectory: true) }
        guard let base = candidates.first(where: { ESTWPackage.isOriginal($0.path) }) else { return url }
        settings.estwUnofficialPatch = url.path
        settings.estwEdition = .unofficialPatch
        return base
    }

    private func applyResolvedModDirectory(_ url: URL, forSetup: Bool) {
        estwPreparationError = nil
        let url = redirectESTWPatchSelection(url)
        if forSetup {
            modDirPath = url.path
            useDefaultMod = true
            settings.launchMode = .mod
            settings.customModDir = nil
            settings.customModCfg = nil
        } else {
            settings.launchMode = .mod
            settings.customModDir = url.path
            settings.customModCfg = ModDiscovery.discoverConfigs(in: url.path).first ?? ""
        }
    }

    func cancelModExtraction() {
        extractTask?.cancel()
        extractProcess?.terminate()
    }

    func clearDefaultMod() {
        useDefaultMod = false
        modDirPath = ""
        selectedCfg = ""
        if settings.customModDir == nil || settings.customModDir?.isEmpty == true {
            settings.launchMode = .vanilla
        }
    }

    func resetModToDefault() {
        estwPreparationError = nil
        settings.customModDir = nil
        settings.customModCfg = nil
    }

    private func dataResourceURL(_ filename: String) -> URL? {
        let fm = FileManager.default
        if let resData = Bundle.main.resourceURL?.appendingPathComponent("data/\(filename)"),
           fm.fileExists(atPath: resData.path) {
            return resData
        }
        var cur = Bundle.main.bundleURL.deletingLastPathComponent()
        for _ in 0..<5 {
            let repoData = cur.appendingPathComponent("data/\(filename)")
            if fm.fileExists(atPath: repoData.path) {
                return repoData
            }
            cur = cur.deletingLastPathComponent()
        }
        return nil
    }

    // MARK: - Elder Scrolls: Total War Add-Ons

    var activeModIsOriginalESTW: Bool { ESTWPackage.isOriginal(activeModDir) }

    var activeESTWEdition: ESTWEdition {
        let path = activeModDir
        guard !path.isEmpty else { return .original }
        if ESTWPackage.isEnhanced(URL(fileURLWithPath: path, isDirectory: true)) { return .enhanced }
        return activeModIsOriginalESTW ? settings.estwEdition : .original
    }

    var activeOverlayDir: String? {
        switch activeESTWEdition {
        case .original:
            return nil
        case .unofficialPatch:
            guard let patch = estwFolder(.unofficialPatch), ESTWAddOn.unofficialPatch.matches(patch) else {
                return nil
            }
            return patch.path
        case .enhanced:
            return estwFolder(.enhancedUpdate)?.path
        }
    }

    func estwFolder(_ addOn: ESTWAddOn) -> URL? {
        let selected: String?
        switch addOn {
        case .unofficialPatch: selected = settings.estwUnofficialPatch
        case .enhancedUpdate:
            if activeEnhancedUpdateMerged { return nil }
            selected = settings.estwEnhancedUpdate
        }
        if let selected {
            let url = URL(fileURLWithPath: selected, isDirectory: true)
            if addOn.matches(url) { return url }
        }
        guard addOn != .enhancedUpdate else { return nil }
        let nearby = nearbyESTWFolder(addOn)
        return addOn.matches(nearby) ? nearby : nil
    }

    private func nearbyESTWFolder(_ addOn: ESTWAddOn) -> URL {
        let parent = URL(fileURLWithPath: activeModDir, isDirectory: true)
            .deletingLastPathComponent()
        for name in addOn.nearbyFolderNames {
            let candidate = parent.appendingPathComponent(name, isDirectory: true)
            if addOn.matches(candidate) { return candidate }
        }
        return parent.appendingPathComponent(addOn.nearbyFolderNames[0], isDirectory: true)
    }

    func chooseESTWFolder(_ addOn: ESTWAddOn) {
        let panel = NSOpenPanel()
        panel.message = "Choose the extracted \(addOn.label) folder."
        panel.canChooseFiles = false
        panel.canChooseDirectories = true
        let nearby = nearbyESTWFolder(addOn)
        panel.directoryURL = estwFolder(addOn)
            ?? (addOn.matches(nearby) ? nearby : nearby.deletingLastPathComponent())
        guard panel.runModal() == .OK, let url = panel.url else { return }
        guard addOn.matches(url) else {
            estwPreparationError = "Choose the extracted \(addOn.label) folder containing its data folder."
            return
        }
        switch addOn {
        case .unofficialPatch: settings.estwUnofficialPatch = url.path
        case .enhancedUpdate: settings.estwEnhancedUpdate = url.path
        }
        estwPreparationError = nil
    }

    func selectESTWEdition(_ edition: ESTWEdition) {
        settings.estwEdition = edition
        estwPreparationError = nil
    }

    func removeESTWUpdate() {
        settings.estwEnhancedUpdate = nil
        estwPreparationError = nil
    }

    var activeEnhancedUpdateMerged: Bool {
        let path = URL(fileURLWithPath: activeModDir).standardizedFileURL.path
        return activeESTWEdition == .enhanced && settings.estwMergedEnhancedMods.contains(path)
    }

    func mergeESTWUpdate() {
        guard !isPreparingESTW, activeESTWEdition == .enhanced,
              let update = estwFolder(.enhancedUpdate) else { return }
        estwPreparationError = nil
        let mod = URL(fileURLWithPath: activeModDir, isDirectory: true)
        isPreparingESTW = true
        Task {
            defer { isPreparingESTW = false }
            do {
                try await Task.detached(priority: .userInitiated) {
                    try ESTWMerge.mergeEnhancedUpdate(update, into: mod)
                }.value
                settings.estwEnhancedUpdate = nil
                let path = mod.standardizedFileURL.path
                if !settings.estwMergedEnhancedMods.contains(path) {
                    settings.estwMergedEnhancedMods.append(path)
                }
            } catch {
                estwPreparationError = "Merge failed: \(error.localizedDescription)"
            }
        }
    }

    func prepareESTWExport() {
        guard !isPreparingESTW else { return }
        estwPreparationError = nil
        let activeMod = URL(fileURLWithPath: activeModDir, isDirectory: true)
        let package: ESTWPackage
        switch activeESTWEdition {
        case .original:
            return
        case .unofficialPatch:
            guard let patch = estwFolder(.unofficialPatch), ESTWAddOn.unofficialPatch.matches(patch) else {
                estwPreparationError = "Choose the extracted Unofficial Patch folder first."
                return
            }
            package = .unofficialPatch(original: activeMod, patch: patch)
        case .enhanced:
            package = .enhanced(mod: activeMod, update: estwFolder(.enhancedUpdate))
        }

        let panel = NSOpenPanel()
        panel.message = "Choose where Ironcrown should create the prepared mod folder."
        panel.prompt = "Prepare Here"
        panel.canChooseFiles = false
        panel.canChooseDirectories = true
        panel.canCreateDirectories = true
        panel.directoryURL = FileManager.default.urls(for: .downloadsDirectory, in: .userDomainMask).first
        guard panel.runModal() == .OK, let destination = panel.url else { return }

        let game = activeGameDir.isEmpty ? nil : URL(fileURLWithPath: activeGameDir, isDirectory: true)
        isPreparingESTW = true
        Task {
            defer { isPreparingESTW = false }
            do {
                let prepared = try await Task.detached(priority: .userInitiated) {
                    try package.prepare(in: destination, protecting: game)
                }.value
                NSWorkspace.shared.activateFileViewerSelecting([prepared])
            } catch {
                estwPreparationError = error.localizedDescription
            }
        }
    }

    // MARK: - Launch & Cache Management

    private func stageAndSaveKeys(for modDir: String) -> (stageKey: String, saveSlotKey: String) {
        let modFolderName = URL(fileURLWithPath: modDir).lastPathComponent
        let updatePath = activeOverlayDir
        let stageKey = "\(modFolderName)\(activeESTWEdition == .unofficialPatch ? "__UP" : (updatePath != nil ? "__Updated" : ""))"
        let saveSlotKey = (activeESTWEdition == .unofficialPatch) ? "The_Elder_Scrolls_UP" : modFolderName
        return (stageKey, saveSlotKey)
    }

    func rebuildActiveModCaches() {
        if settings.launchMode == .mod, !activeModDir.isEmpty {
            let keys = stageAndSaveKeys(for: activeModDir)
            let clearedPrimary = FeralModStager.clearModStageCache(stageKey: keys.stageKey)
            let clearedFallback = (keys.stageKey != keys.saveSlotKey)
                ? FeralModStager.clearModStageCache(stageKey: keys.saveSlotKey)
                : false
            if clearedPrimary || clearedFallback {
                cacheRebuildMessage = "The cache for \(activeModDisplayName) will rebuild the next time you play."
            } else {
                cacheRebuildMessage = "\(activeModDisplayName) will build a fresh cache the next time you play."
            }
        } else {
            let count = FeralModStager.clearAllStagedModCaches()
            cacheRebuildMessage = count > 0
                ? "Each mod’s cache will rebuild the next time you play it."
                : "There are no mod caches to rebuild."
        }
    }

    /// True while Play is preparing the launch (mod staging etc.); the UI stays responsive.
    @Published private(set) var isPreparingLaunch = false

    func launchGame() {
        guard !isRunning && !isPreparingLaunch && !isExtractingMod && !isPreparingESTW else { return }
        launchError = nil
        isPreparingLaunch = true
        Task { [weak self] in
            await self?.launchGameAsync()
            self?.isPreparingLaunch = false
        }
    }

    private func launchGameAsync() async {

        guard validation.isValid,
              let executableURL = validation.executableURL,
              let dataDirURL = validation.dataDirURL else {
            launchError = "Choose your Medieval II: Total War folder in Setup."
            return
        }

        if settings.launchMode == .mod && activeModDir.isEmpty {
            launchError = "Choose a mod or select Base Game in the Play tab."
            return
        }

        if settings.launchMode == .mod,
           let exeURL = ModInstallerExtractor.detectInstaller(at: URL(fileURLWithPath: activeModDir)) {
            if let cached = ModInstallerExtractor.findCachedExtraction(for: exeURL) {
                applyResolvedModDirectory(cached, forSetup: false)
            } else {
                handleSelectedModURL(exeURL, forSetup: false, autoLaunchAfterExtract: true)
                return
            }
        }

        if settings.launchMode == .mod, !activeModDir.isEmpty {
            let current = URL(fileURLWithPath: activeModDir, isDirectory: true)
            let redirected = redirectESTWPatchSelection(current)
            if redirected != current {
                applyResolvedModDirectory(redirected, forSetup: settings.customModDir == nil)
            }
        }

        let modDir = activeModDir
        let updatePath: String?
        switch activeESTWEdition {
        case .original:
            updatePath = nil
        case .unofficialPatch:
            guard let patch = estwFolder(.unofficialPatch), ESTWAddOn.unofficialPatch.matches(patch) else {
                launchError = "Choose the extracted Unofficial Patch folder first, or switch Elder Scrolls Edition back to Original."
                return
            }
            updatePath = patch.path
        case .enhanced:
            updatePath = estwFolder(.enhancedUpdate)?.path
        }

        let cachedCompat = (activeModCompatibility?.modDir == modDir && activeModCompatibility?.overlayDir == updatePath)
            ? activeModCompatibility
            : nil
        var launchCompat: ModCompatibilityReport? = nil
        if settings.launchMode == .mod && !modDir.isEmpty {
            if let cachedCompat {
                launchCompat = cachedCompat
            } else {
                launchCompat = await Task.detached(priority: .userInitiated) {
                    ModCompatibilityAnalyzer.analyze(modDir: modDir, overlayDir: updatePath)
                }.value
            }
        }

        let plan = EffectiveLaunchPlan.resolve(
            settings.makeLaunchInput(
                hasActiveMod: !modDir.isEmpty,
                modCompatibility: launchCompat
            ),
            savedFullscreen: settings.displayMode == .feralDefault ? FeralPreferencesStore.savedFullscreen() : nil
        )

        let campaignAIURL = plan.shouldStageAIOverrides
            ? (dataResourceURL("descr_campaign_ai_db_ex.xml") ?? dataResourceURL("descr_campaign_ai_db_improved.xml"))
            : nil
        let formationsAIURL = plan.shouldStageAIOverrides ? dataResourceURL("descr_formations_ai_improved.txt") : nil
        let pathfindingURL = plan.shouldStageAIOverrides ? dataResourceURL("descr_pathfinding_improved.txt") : nil
        let descrDifficultyURL = plan.m2exMode ? dataResourceURL("descr_difficulty.txt") : nil

        var vfsMappings: [FeralPreferencesStore.VFSFileMapping] = []
        var stagedModResult: StagedModResult?

        do {
            if !modDir.isEmpty {
                let keys = stageAndSaveKeys(for: modDir)
                // Staging copies/translates the whole mod (seconds after a mod change):
                // run it off the main thread so the launcher window never freezes.
                let cfgName: String? = activeModCfg.isEmpty ? nil : activeModCfg
                let skipIntro = settings.skipIntroMovies
                let unlimitedMen = settings.unlimitedReinforcements
                let m2exMode = plan.m2exMode
                let gameDataDir = validation.dataDirURL
                let staged = try await Task.detached(priority: .userInitiated) {
                    try FeralModStager.stageMod(
                        modDir: URL(fileURLWithPath: modDir, isDirectory: true),
                        cfgFileName: cfgName,
                        updateDir: updatePath.flatMap { $0.isEmpty ? nil : URL(fileURLWithPath: $0, isDirectory: true) },
                        stageKey: keys.stageKey,
                        saveSlotKey: keys.saveSlotKey,
                        skipIntroMovies: skipIntro,
                        unlimitedReinforcements: unlimitedMen,
                        campaignAIXML: campaignAIURL,
                        formationsAITxt: formationsAIURL,
                        pathfindingTxt: pathfindingURL,
                        gameDataDir: gameDataDir,
                        m2exMode: m2exMode
                    )
                }.value
                stagedModResult = staged
                FeralPreferencesStore.cleanModKeysDatIfPolluted(
                    vfsModName: staged.vfsModName,
                    gameAppResourcesURL: validation.appBundleURL?.appendingPathComponent("Contents/Resources", isDirectory: true),
                    modDir: URL(fileURLWithPath: modDir, isDirectory: true),
                    updateDir: updatePath.flatMap { $0.isEmpty ? nil : URL(fileURLWithPath: $0, isDirectory: true) }
                )
                vfsMappings.append(
                    FeralPreferencesStore.VFSFileMapping(
                        srcWindowsPath: "${DozeAppInstall}\\mods\\\(staged.vfsModName)",
                        dstPosixPath: staged.stageDir.path
                    )
                )
            } else if !plan.isStockBaseGame, (campaignAIURL != nil || formationsAIURL != nil || pathfindingURL != nil) {
                let aiMappings = try FeralModStager.stageVanillaAIOverrides(
                    campaignAIXML: campaignAIURL,
                    formationsAITxt: formationsAIURL,
                    pathfindingTxt: pathfindingURL
                )
                vfsMappings.append(contentsOf: aiMappings)
            }

            let args: [String]
            var vfsOverridePath: String? = nil
            var appliedFeralPrefs = false
            var env = ProcessInfo.processInfo.environment
            let scopedPrefixes = ["MFMTW_", "IRONCROWN_FERAL_", "DYLD_INSERT_LIBRARIES"]
            for key in env.keys where scopedPrefixes.contains(where: { key == $0 || key.hasPrefix($0) }) {
                env.removeValue(forKey: key)
            }

            let extenderURL = bundledExtenderDylibURL

            if plan.isStockBaseGame {
                FeralPreferencesStore.clearStaleIroncrownVFSOverrideIfPresent()
                if plan.shouldApplyFeralPreferences {
                    try FeralPreferencesStore.applyLaunchPreferences(
                        FeralLaunchPreferences(
                            skipFeralLauncher: settings.skipFeralLauncher,
                            fullscreen: plan.overrideDisplayFullscreen,
                            skipMovies: nil,
                            enableConsoleShell: nil,
                            vfsConfigOverrideFilename: nil,
                            gameSelected: nil,
                            resetKeysetToClassic: false,
                            enableEventMovies: false
                        )
                    )
                    appliedFeralPrefs = true
                }
                args = FeralPreferencesStore.buildLaunchArguments(
                    FeralPreferencesStore.LaunchArgumentsOptions(
                        skipFeralLauncher: settings.skipFeralLauncher,
                        vfsModName: nil,
                        translatedCfgRelativeVFSPath: nil,
                        hasVanillaAIOverrides: false,
                        skipIntroMovies: false,
                        unlimitedReinforcements: false,
                        extraArgs: settings.extraArgs
                    )
                )
            } else {
                args = FeralPreferencesStore.buildLaunchArguments(
                    FeralPreferencesStore.LaunchArgumentsOptions(
                        skipFeralLauncher: settings.skipFeralLauncher,
                        vfsModName: stagedModResult?.vfsModName,
                        translatedCfgRelativeVFSPath: stagedModResult?.translatedCfgRelativeVFSPath,
                        hasVanillaAIOverrides: stagedModResult == nil && !vfsMappings.isEmpty,
                        skipIntroMovies: settings.skipIntroMovies,
                        unlimitedReinforcements: plan.shouldPassUnlimitedMenArg,
                        extraArgs: settings.extraArgs
                    )
                )

                if !vfsMappings.isEmpty {
                    let baseVFS = validation.appBundleURL?.appendingPathComponent("Contents/Resources/vfs-config.xml")
                    try FeralPreferencesStore.writeVFSConfigOverride(
                        baseVFSConfigURL: baseVFS,
                        mappings: vfsMappings
                    )
                    vfsOverridePath = AppConstants.feralVFSOverrideURL.path
                } else if plan.shouldClearStaleVFSOverride {
                    FeralPreferencesStore.clearStaleIroncrownVFSOverrideIfPresent()
                }

                if plan.shouldApplyFeralPreferences || !vfsMappings.isEmpty {
                    try FeralPreferencesStore.applyLaunchPreferences(
                        FeralLaunchPreferences(
                            skipFeralLauncher: settings.skipFeralLauncher,
                            fullscreen: plan.overrideDisplayFullscreen,
                            skipMovies: settings.skipIntroMovies ? true : nil,
                            enableConsoleShell: plan.enableConsoleShell,
                            vfsConfigOverrideFilename: vfsMappings.isEmpty ? nil : AppConstants.feralVFSOverrideFileName,
                            gameSelected: nil,
                            resetKeysetToClassic: plan.resetKeysetToClassic,
                            enableEventMovies: plan.enableEventMovies
                        )
                    )
                    appliedFeralPrefs = true
                }
            }

            if plan.loadsExtenderLibrary {
                for (key, value) in plan.extenderEnvironment {
                    env[key] = value
                }
                if let extenderURL {
                    env["DYLD_INSERT_LIBRARIES"] = extenderURL.path
                }
            }
            if plan.needsExtender {
                if let campaignAIURL {
                    env["MFMTW_CAMPAIGN_AI_XML"] = campaignAIURL.path
                }
                if let formationsAIURL, let pathfindingURL {
                    env["MFMTW_FORMATIONS_AI_TXT"] = formationsAIURL.path
                    env["MFMTW_PATHFINDING_TXT"] = pathfindingURL.path
                }
                if let descrDifficultyURL {
                    env["MFMTW_DESCR_DIFFICULTY_TXT"] = descrDifficultyURL.path
                }
                if let stagedModResult {
                    env["MFMTW_MOD_DIR"] = stagedModResult.stageDir.path
                }
            }

            let scopedEnv = env.filter { key, _ in
                scopedPrefixes.contains { key == $0 || key.hasPrefix($0) }
            }

            let isoFmt = ISO8601DateFormatter()
            isoFmt.formatOptions = [.withInternetDateTime]
            let launchedAt = isoFmt.string(from: Date())
            let launchContext = LastLaunchContext(
                launchedAt: launchedAt,
                appVersion: bundledVersion,
                feralVersion: validation.feralVersion ?? "unknown",
                feralAppPath: validation.appBundleURL?.path ?? "",
                extenderDylibPath: (plan.loadsExtenderLibrary ? extenderURL?.path : nil) ?? "",
                launchMode: settings.launchMode.rawValue,
                gameDir: validation.resolvedInstallDir,
                modDir: modDir,
                modCfg: modDir.isEmpty ? "" : activeModCfg,
                vfsModName: stagedModResult?.vfsModName,
                stagedModPath: stagedModResult?.stageDir.path,
                translatedCfgPath: stagedModResult?.translatedCfgURL.path,
                vfsOverridePath: vfsOverridePath,
                bikWithoutMovCount: stagedModResult?.bikWithoutMovCount,
                m2exMode: plan.m2exMode,
                resolvedLaunchMode: plan.resolvedMode.rawValue,
                activeExtras: plan.activeExtras.map(\.rawValue),
                arguments: args,
                diagnosticLogging: settings.diagnosticLogging,
                displayMode: settings.displayMode.rawValue,
                environment: scopedEnv
            )
            launchContext.save()

            let logURL = AppConstants.latestLaunchLogURL
            try? FileManager.default.createDirectory(at: AppConstants.appSupportDir, withIntermediateDirectories: true)
            if FileManager.default.fileExists(atPath: logURL.path) {
                let prevURL = AppConstants.previousLaunchLogURL
                try? FileManager.default.removeItem(at: prevURL)
                try? FileManager.default.copyItem(at: logURL, to: prevURL)
            }
            let cacheLine: String
            if let stagedModResult {
                cacheLine = "Cache Stats: rebuilt=\(stagedModResult.rebuiltCaches) | omittedStringsBin=\(stagedModResult.omittedStringsBinCount) | preservedOrphans=\(stagedModResult.preservedOrphanStringsBinCount) | omittedMapRwm=\(stagedModResult.omittedMapRwmCount)"
            } else {
                cacheLine = "Cache Stats: vanilla launch"
            }
            let aiCampaignStatus = (stagedModResult?.appliedCampaignAI ?? (campaignAIURL != nil && !vfsMappings.isEmpty)) ? "ON" : "off"
            let aiBattleStatus = (stagedModResult?.appliedBattleAI ?? ((formationsAIURL != nil || pathfindingURL != nil) && !vfsMappings.isEmpty)) ? "ON" : "off"
            let bikNote = stagedModResult.map { String($0.bikWithoutMovCount) } ?? "0"
            let extrasList = plan.activeExtras.isEmpty ? "(none)" : plan.activeExtras.map(\.rawValue).joined(separator: ", ")

            let headerLines = [
                "=== Ironcrown Launch ===",
                "Timestamp (UTC): \(launchedAt)",
                "Launcher Version: \(bundledVersion) | Feral Version: \(validation.feralVersion ?? "unknown")",
                "Resolved Mode: \(plan.resolvedMode.rawValue) | M2EX Mode: \(plan.m2exMode ? "ON" : "off") | Active Extras: \(extrasList) | Extender: \((plan.loadsExtenderLibrary && extenderURL != nil) ? (plan.needsExtender ? "ON" : "viewport fix only") : "off")",
                "Target: \(settings.launchMode.rawValue) | Extended Limits: \(plan.extendedLimits ? "ON" : "off") | Diagnostic Logging: \(settings.diagnosticLogging ? "ON" : "off")",
                "Binary: \(executableURL.path)",
                "Data Dir: \(dataDirURL.path)",
                "Extender Dylib: \((plan.loadsExtenderLibrary ? extenderURL?.path : nil) ?? "(not loaded)")",
                plan.viewportFix ? ViewportFixReport.requestedHeader : "Viewport Fix: off",
                "Mod Dir: \(modDir.isEmpty ? "(none)" : modDir)",
                "Mod Cfg: \((modDir.isEmpty || activeModCfg.isEmpty) ? "(none)" : activeModCfg)",
                "VFS Mod Name: \(stagedModResult?.vfsModName ?? "(none)")",
                "Staged Mod Dir: \(stagedModResult?.stageDir.path ?? "(none)")",
                "Translated Cfg: \(stagedModResult?.translatedCfgURL.path ?? "(none)")",
                "VFS Override XML: \(vfsOverridePath ?? "(stock vfs-config.xml)")",
                "VFS Override Key: \(vfsOverridePath != nil ? "HKCU\\Software\\Original Developer\\Medieval II Total War\\Setup\\VFSConfigPrefsOverride" : "(none)")",
                "Display: \(settings.displayMode.rawValue) | Windowed cursor hooks: \(plan.extenderEnvironment["MFMTW_WINDOWED"] == "1" ? "on" : "off")",
                "Feral Prefs Updated: \(appliedFeralPrefs ? AppConstants.feralPreferencesDataURL.path : "(untouched)")",
                cacheLine,
                "AI Overrides: campaignAI=\(aiCampaignStatus) | battleAI=\(aiBattleStatus)",
                ".bik without .mov: \(bikNote)",
                "Args: \(args.joined(separator: " "))",
                "==============================",
                ""
            ].joined(separator: "\n")
            try? headerLines.write(to: logURL, atomically: true, encoding: .utf8)
            let logHandle = try? FileHandle(forWritingTo: logURL)
            _ = try? logHandle?.seekToEnd()

            let proc = Process()
            proc.executableURL = executableURL
            proc.currentDirectoryURL = dataDirURL
            proc.arguments = args
            proc.environment = env
            if let logHandle {
                proc.standardOutput = logHandle
                proc.standardError = logHandle
            }

            settings.save()
            isRunning = true
            gameProcess = proc

            do {
                try proc.run()
                try? logHandle?.close()
                NSApplication.shared.terminate(nil)
            } catch {
                try? logHandle?.close()
                gameProcess = nil
                isRunning = false
                launchError = "Failed to launch Feral binary: \(error.localizedDescription)"
            }
        } catch {
            launchError = "Failed to prepare Feral launch environment: \(error.localizedDescription)"
        }
    }

    // MARK: - Logs & Diagnostics

    func openAppSupportSubfolder(_ name: String?) {
        let url = name.map { AppConstants.appSupportDir.appendingPathComponent($0, isDirectory: true) }
            ?? AppConstants.appSupportDir
        try? FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
        NSWorkspace.shared.open(url)
    }

    func openLatestLog() {
        let logURL = AppConstants.latestLaunchLogURL
        if FileManager.default.fileExists(atPath: logURL.path) {
            NSWorkspace.shared.open(logURL)
        } else {
            openAppSupportSubfolder(nil)
        }
    }

    func exportDiagnosticLog() {
        diagnosticExportError = nil
        diagnosticExportMessage = "Exporting…"
        let version = bundledVersion
        let dylib = bundledExtenderDylibURL
        let settingsCopy = settings
        let validationCopy = validation
        let gameDir = activeGameDir
        let modDir = activeModDir
        let modCfg = activeModCfg
        // The export runs helper processes (up to seconds): keep it off the main thread.
        Task { [weak self] in
            let result: Result<URL, Error> = await Task.detached(priority: .userInitiated) {
                Result {
                    try DiagnosticReportExporter.exportReport(
                        bundledVersion: version,
                        extenderDylibURL: dylib,
                        settings: settingsCopy,
                        validation: validationCopy,
                        activeGameDir: gameDir,
                        activeModDir: modDir,
                        activeModCfg: modCfg
                    )
                }
            }.value
            guard let self else { return }
            switch result {
            case .success(let url):
                self.lastExportedDiagnosticURL = url
                self.diagnosticExportMessage = "Exported \(url.lastPathComponent)"
                NSWorkspace.shared.activateFileViewerSelecting([url])
            case .failure(let error):
                self.diagnosticExportMessage = nil
                self.diagnosticExportError = "Failed to export diagnostic log: \(error.localizedDescription)"
            }
        }
    }

    func revealExportedDiagnosticLog() {
        if let url = lastExportedDiagnosticURL, FileManager.default.fileExists(atPath: url.path) {
            NSWorkspace.shared.activateFileViewerSelecting([url])
        } else {
            openAppSupportSubfolder("diagnostics")
        }
    }

    func copyExportedDiagnosticPath() {
        guard let url = lastExportedDiagnosticURL else { return }
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(url.path, forType: .string)
    }
}
