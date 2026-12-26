import AppKit
import SwiftUI

struct IroncrownView: View {
    @ObservedObject var vm: IroncrownViewModel
    @ObservedObject var updater: GitHubUpdater
    @State private var selectedTab: Int = 0
    @State private var showMergeConfirm: Bool = false
    @State private var showMigrationNotice: Bool = false
    @State private var selectedReleaseID: Int? = nil

    var body: some View {
        VStack(spacing: 0) {
            headerBar
            Divider()
            TabView(selection: $selectedTab) {
                generalTab
                    .tabItem { Label("Play", systemImage: "play.circle") }
                    .tag(0)
                extraTab
                    .tabItem { Label("Features", systemImage: "wand.and.stars") }
                    .tag(1)
                advancedTab
                    .tabItem { Label("Advanced", systemImage: "gearshape.2") }
                    .tag(2)
                setupTab
                    .tabItem { Label("Setup", systemImage: "folder.badge.gearshape") }
                    .tag(3)
                updatesTab
                    .tabItem { Label("Updates", systemImage: "arrow.down.circle") }
                    .tag(4)
            }
            .padding(18)

            if let err = vm.launchError {
                Divider()
                HStack(spacing: 10) {
                    Label(err, systemImage: "exclamationmark.triangle.fill")
                        .foregroundStyle(.red)
                        .font(.callout)
                    Spacer()
                    Button("Open Log") { vm.openLatestLog() }
                        .controlSize(.small)
                    Button("Crashes") { vm.openAppSupportSubfolder("crashes") }
                        .controlSize(.small)
                }
                .padding(.horizontal, 18)
                .padding(.vertical, 10)
                .background(Color.red.opacity(0.08))
            }
        }
        .onAppear {
            if !vm.settings.hasSeenFeralMigrationNotice {
                showMigrationNotice = true
            }
            if !vm.isEngineReady {
                selectedTab = 3
            }
            if updater.status == .idle {
                Task { await updater.checkForUpdates(includePrereleases: vm.settings.enableBetaUpdates) }
            }
        }
        .onChange(of: vm.settings.enableBetaUpdates) { _, newValue in
            Task { await updater.checkForUpdates(includePrereleases: newValue) }
        }
        .onChange(of: updater.availableReleases) { _, releases in
            if selectedReleaseID == nil || !releases.contains(where: { $0.id == selectedReleaseID }) {
                selectedReleaseID = releases.first?.id
            }
        }
        .sheet(isPresented: $showMigrationNotice) {
            migrationNoticeSheet
        }
    }

    private var headerBar: some View {
        HStack(spacing: 12) {
            Image(systemName: "crown.fill")
                .font(.system(size: 26))
                .foregroundStyle(.orange)
            Text(AppConstants.appName)
                .font(.title2.bold())
            Text("v\(updater.currentVersion)")
                .font(.callout)
                .foregroundStyle(.secondary)
            if case .updateAvailable(let rel) = updater.status {
                Button {
                    selectedTab = 4
                } label: {
                    Label("Update \(rel.tagName)", systemImage: "arrow.down.circle.fill")
                        .font(.caption.weight(.semibold))
                }
                .buttonStyle(.borderedProminent)
                .tint(.green)
                .controlSize(.small)
            }
            Spacer()
            Label(vm.settings.launchMode == .mod && !vm.activeModDir.isEmpty ? vm.activeModDisplayName : "Base Game",
                  systemImage: vm.settings.launchMode == .mod && !vm.activeModDir.isEmpty ? "puzzlepiece.extension" : "shield")
                .foregroundStyle(.secondary)
                .lineLimit(1)
                .truncationMode(.middle)
                .frame(maxWidth: 220, alignment: .trailing)
                .help(vm.activeModDir.isEmpty ? "Medieval II: Total War" : vm.activeModDir)
            Button {
                if !vm.activeESTWEdition.launchesNatively { selectedTab = 0 }
                vm.launchGame()
            } label: {
                if !vm.activeESTWEdition.launchesNatively {
                    Label(vm.isPreparingESTW ? "Preparing…" : "Prepare Mod Folder…", systemImage: "folder.badge.plus")
                } else {
                    Label(vm.isPreparingLaunch ? "Preparing…" : (vm.isRunning ? "Launching…" : "Play"), systemImage: "play.fill")
                        .frame(minWidth: 90)
                }
            }
            .buttonStyle(.borderedProminent)
            .controlSize(.large)
            .disabled((vm.activeESTWEdition.launchesNatively && !vm.isEngineReady)
                      || vm.isRunning || vm.isPreparingLaunch || vm.isExtractingMod || vm.isPreparingESTW)
        }
        .padding(.horizontal, 20)
        .padding(.vertical, 14)
        .background(.bar)
    }


    /// One feature switch with a short plain-language explanation under it.
    private func feature(_ title: String, _ detail: String, isOn: Binding<Bool>) -> some View {
        VStack(alignment: .leading, spacing: 3) {
            Toggle(title, isOn: isOn)
            if !detail.isEmpty {
                Text(detail)
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
                    .padding(.leading, 20)
            }
        }
    }

    private func section<Content: View>(_ title: String, @ViewBuilder content: () -> Content) -> some View {
        GroupBox {
            VStack(alignment: .leading, spacing: 12) {
                content()
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(6)
        } label: {
            Text(title).font(.headline)
        }
    }

    private func pickerRow<Content: View>(_ label: String, @ViewBuilder content: () -> Content) -> some View {
        HStack {
            Text(label)
                .font(.callout)
                .frame(width: 90, alignment: .leading)
            content()
                .labelsHidden()
                .controlSize(.small)
                .frame(maxWidth: 220, alignment: .leading)
            Spacer()
        }
        .padding(.leading, 20)
    }

    /// Drop-down for the settings. Shows the current choice even when a `Picker` would leave it blank
    /// because the stored value is not among the options.
    private func selectionMenu<Element, Value: Hashable>(
        _ title: String,
        selection: Binding<Value>,
        options: [Element],
        value: KeyPath<Element, Value>,
        label: (Element) -> String
    ) -> some View {
        let entries = options.map { (value: $0[keyPath: value], label: label($0)) }
        let selectedLabel = entries.first { $0.value == selection.wrappedValue }?.label ?? "Select\u{2026}"
        return Menu {
            ForEach(entries, id: \.value) { entry in
                Button {
                    selection.wrappedValue = entry.value
                } label: {
                    if entry.value == selection.wrappedValue {
                        Label(entry.label, systemImage: "checkmark")
                    } else {
                        Text(entry.label)
                    }
                }
            }
        } label: {
            Text(selectedLabel)
                .lineLimit(1)
        }
        .accessibilityLabel(Text(title))
        .accessibilityValue(Text(selectedLabel))
    }

    // MARK: - Play tab

    private var generalTab: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                settingsGroup("What to Play") {
                    HStack(spacing: 12) {
                        Text("Launch mode")
                            .font(.body)
                        Spacer(minLength: 12)
                        Picker("Launch mode", selection: $vm.settings.launchMode) {
                            ForEach(LaunchModeOption.allCases) { mode in
                                Text(mode.label).tag(mode)
                            }
                        }
                        .pickerStyle(.segmented)
                        .labelsHidden()
                        .frame(maxWidth: 280, alignment: .trailing)
                    }
                    HStack(spacing: 8) {
                        Text("Game install")
                            .foregroundStyle(.secondary)
                            .frame(width: 80, alignment: .leading)
                        Text(vm.activeGameDir.isEmpty ? "Choose your game folder in Setup" : vm.activeGameDir)
                            .font(.caption.monospaced())
                            .lineLimit(1)
                            .truncationMode(.middle)
                            .help(vm.activeGameDir)
                        if vm.settings.launchMode == .vanilla && !vm.modDirPath.isEmpty {
                            Spacer(minLength: 0)
                            Button("Use Mod") { vm.settings.launchMode = .mod }
                                .help(URL(fileURLWithPath: vm.settings.customModDir ?? vm.modDirPath).lastPathComponent)
                        }
                    }
                    if vm.settings.launchMode == .mod {
                        HStack(spacing: 8) {
                            Text("Mod")
                                .foregroundStyle(.secondary)
                                .frame(width: 80, alignment: .leading)
                            Text(vm.activeModDir.isEmpty ? "No mod selected" : vm.activeModDir)
                                .font(.caption.monospaced())
                                .foregroundStyle(vm.activeModDir.isEmpty ? .orange : .primary)
                                .lineLimit(1)
                                .truncationMode(.middle)
                                .help(vm.activeModDir)
                            Spacer(minLength: 0)
                            Button("Choose Mod…") { vm.chooseModFolder() }
                                .controlSize(.small)
                                .help("Choose a mod folder or a Windows .exe installer.")
                                .disabled(vm.isExtractingMod)
                            if vm.settings.customModDir != nil {
                                Button("Reset") { vm.resetModToDefault() }
                                    .controlSize(.small)
                                    .disabled(vm.isExtractingMod)
                            }
                        }
                        if vm.activeModIsUnextractedInstaller && !vm.isExtractingMod {
                            HStack(spacing: 8) {
                                Label("Choose where to extract this mod when you press Play.", systemImage: "shippingbox.fill")
                                    .font(.caption)
                                    .foregroundStyle(.orange)
                                Spacer()
                                Button("Extract Now") { vm.extractActiveModInstaller() }
                                    .controlSize(.small)
                            }
                        }
                        if vm.isExtractingMod {
                            VStack(alignment: .leading, spacing: 4) {
                                HStack {
                                    ProgressView(value: vm.modExtractProgress)
                                    Button("Cancel", role: .destructive) { vm.cancelModExtraction() }
                                        .controlSize(.small)
                                }
                                Text(vm.modExtractStatus)
                                    .font(.caption)
                                    .foregroundStyle(.secondary)
                            }
                        }
                        if !vm.isExtractingMod, vm.activeModExtractionRecord != nil {
                            HStack(spacing: 8) {
                                Label("Mod extracted", systemImage: "checkmark.seal.fill")
                                    .font(.caption)
                                    .foregroundStyle(.secondary)
                                Spacer()
                                if vm.isUninstallingMod {
                                    ProgressView().controlSize(.small)
                                }
                                Button("Uninstall Extracted Files…", role: .destructive) {
                                    vm.uninstallActiveExtractedMod()
                                }
                                .controlSize(.small)
                                .disabled(vm.isRunning || vm.isUninstallingMod)
                            }
                        }
                        if let uninstallMsg = vm.modUninstallMessage {
                            Label(uninstallMsg, systemImage: "trash")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                        }
                        if let extractErr = vm.modExtractError {
                            Label(extractErr, systemImage: "exclamationmark.triangle.fill")
                                .foregroundStyle(.red)
                                .font(.caption)
                        }
                        if vm.activeESTWEdition.launchesNatively && !vm.availableConfigsForActiveMod.isEmpty {
                            HStack(spacing: 8) {
                                Text("Settings file")
                                    .foregroundStyle(.secondary)
                                    .frame(width: 80, alignment: .leading)
                                selectionMenu(
                                    "Settings file",
                                    selection: Binding(
                                        get: { vm.activeModCfg },
                                        set: { vm.settings.customModCfg = $0 }
                                    ),
                                    options: vm.availableConfigsForActiveMod, value: \.self, label: { $0 })
                                .labelsHidden()
                                .frame(maxWidth: 280, alignment: .leading)
                            }
                        }
                        if vm.activeModIsOriginalESTW || vm.activeESTWEdition == .enhanced {
                            Divider()
                            estwAddOns
                        }
                        if let report = vm.activeModCompatibility {
                            modCompatibilityStatus(report)
                        }
                        if !vm.activeLaunchPlan.warnings.isEmpty {
                            VStack(alignment: .leading, spacing: 4) {
                                ForEach(vm.activeLaunchPlan.warnings, id: \.self) { warning in
                                    Label(warning, systemImage: "exclamationmark.triangle.fill")
                                        .font(.caption)
                                        .foregroundStyle(.orange)
                                        .fixedSize(horizontal: false, vertical: true)
                                }
                            }
                        }
                    }
                }
                .disabled(vm.isPreparingESTW)

                settingsGroup("Display") {
                    HStack(spacing: 12) {
                        Text("Window mode")
                            .font(.body)
                        Spacer(minLength: 12)
                        Picker("Window mode", selection: $vm.settings.displayMode) {
                            ForEach(DisplayModeOption.allCases) { opt in
                                Text(opt.label).tag(opt)
                            }
                        }
                        .pickerStyle(.segmented)
                        .labelsHidden()
                        .frame(maxWidth: 280, alignment: .trailing)
                    }
                    if let warning = vm.lastViewportFix.warning {
                        Label(warning, systemImage: "exclamationmark.triangle.fill")
                            .font(.caption)
                            .foregroundStyle(.orange)
                            .fixedSize(horizontal: false, vertical: true)
                    }
                    settingsSwitchRow("Skip opening videos", "Skips the logos and intro film before the main menu.",
                                      isOn: $vm.settings.skipIntroMovies)
                        .help("Starts faster and avoids movie playback problems on macOS.")
                    settingsSwitchRow("Skip the Feral launcher", "Starts the game directly, without the original launcher window.",
                                      isOn: $vm.settings.skipFeralLauncher)
                    settingsSwitchRow("Show frame rate", isOn: $vm.settings.showFpsOverlay)
                    HStack(alignment: .center, spacing: 12) {
                        Text("Frame rate limit")
                            .font(.body)
                        Spacer(minLength: 12)
                        selectionMenu("Frame rate limit", selection: $vm.settings.fpsLimit,
                                      options: [FpsLimitOption.off, .fps120, .fps60, .fps30],
                                      value: \.self, label: \.label)
                        .labelsHidden()
                        .controlSize(.small)
                        .frame(maxWidth: 160, alignment: .trailing)
                        .help("Limit the frame rate to reduce power use and heat.")
                    }
                }

                settingsGroup("Graphics") {
                    settingsSwitchRow(
                        "Enhanced graphics",
                        "Sharper shadows and textures, richer light and contrast, and detailed units at longer distances.",
                        isOn: $vm.settings.enhancedGraphics
                    )
                    settingsSwitchRow(
                        "Battlefield blood pools",
                        "Leaves blood on the ground where men and horses fall.",
                        isOn: $vm.settings.bloodPools
                    )
                }
            }
            .padding(.horizontal, 6)
            .padding(.vertical, 4)
            .controlSize(.small)
        }
    }

    private var estwAddOns: some View {
        VStack(alignment: .leading, spacing: 8) {
            if vm.activeModIsOriginalESTW {
                HStack {
                    Text("Elder Scrolls Edition")
                    selectionMenu(
                        "Elder Scrolls Edition",
                        selection: Binding(
                            get: { vm.settings.estwEdition },
                            set: { vm.selectESTWEdition($0) }
                        ),
                        options: [ESTWEdition.original, .unofficialPatch], value: \.self, label: \.label)
                }
                .frame(maxWidth: 400, alignment: .leading)
            }

            switch vm.activeESTWEdition {
            case .original:
                EmptyView()
            case .unofficialPatch:
                estwFolderRow(.unofficialPatch)
                Text("Some patch features require Windows.")
                    .font(.caption)
                    .foregroundStyle(.secondary)
            case .enhanced:
                if vm.activeEnhancedUpdateMerged {
                    Text("Update v2.02 is already installed.")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                } else {
                    estwFolderRow(.enhancedUpdate)
                }
            }

            if vm.isPreparingESTW {
                ProgressView("Preparing mod folder…")
                    .controlSize(.small)
            }
            if let error = vm.estwPreparationError {
                Text(error)
                    .font(.caption)
                    .foregroundStyle(.red)
            }
        }
    }

    private func estwFolderRow(_ addOn: ESTWAddOn) -> some View {
        let folder = vm.estwFolder(addOn)
        return HStack {
            Text(addOn.label)
            Text(folder?.lastPathComponent ?? (addOn == .enhancedUpdate ? "Optional" : "Choose a folder"))
                .font(.caption.monospaced())
                .foregroundStyle(.secondary)
                .lineLimit(1)
                .truncationMode(.middle)
                .help(folder?.path ?? "")
            Spacer()
            if addOn == .enhancedUpdate && folder != nil {
                Button("Merge into Mod…") { showMergeConfirm = true }
                    .controlSize(.small)
                    .confirmationDialog(
                        "Merge the v2.02 update into Tamriel Enhanced?",
                        isPresented: $showMergeConfirm
                    ) {
                        Button("Merge") { vm.mergeESTWUpdate() }
                        Button("Cancel", role: .cancel) {}
                    } message: {
                        Text("Merging replaces matching files in “\(URL(fileURLWithPath: vm.activeModDir).lastPathComponent)” and moves the update folder to the Trash.")
                    }
                Button("Remove") { vm.removeESTWUpdate() }
                    .controlSize(.small)
            }
            Button("Choose Folder…") { vm.chooseESTWFolder(addOn) }
                .accessibilityLabel("Choose \(addOn.label) folder")
                .controlSize(.small)
        }
    }

    // MARK: - Features tab

    private var extraTab: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                Text("Changes apply the next time you launch the game.")
                    .font(.callout)
                    .foregroundStyle(.secondary)
                Group {
                    section("Campaign Map") {
                        feature("Automatic garrisons",
                                "Settlements raise defenders and replace one lost unit per turn.",
                                isOn: $vm.settings.autoGarrisons)
                        pickerRow("Applies to:") {
                            selectionMenu("Automatic garrison scope", selection: $vm.settings.garrisonScope,
                                          options: GarrisonScopeOption.allCases, value: \.self, label: \.label)
                        }
                        .disabled(!vm.settings.autoGarrisons)
                        feature("Replenish units over time",
                                "Units regain troops each turn while stationed in settlements.",
                                isOn: $vm.settings.replenishEnabled)
                            .help("Overrides the mod’s replenishment settings.")
                        pickerRow("Speed:") {
                            selectionMenu("Replenish speed", selection: $vm.settings.replenish,
                                          options: ReplenishOption.allCases, value: \.self, label: \.label)
                        }
                        .disabled(!vm.settings.replenishEnabled)
                        pickerRow("Applies to:") {
                            selectionMenu("Replenish scope", selection: $vm.settings.replenishScope,
                                          options: GarrisonScopeOption.allCases, value: \.self, label: \.label)
                        }
                        .disabled(!vm.settings.replenishEnabled)
                        feature("Keep regions you control visible",
                                "Removes fog of war across regions whose settlements you control.",
                                isOn: $vm.settings.ownedTerritoryVision)
                        feature("Disable adoption offers",
                                "Stops the pop-ups asking you to adopt a man into your family. Your family then grows only through births and marriages.",
                                isOn: $vm.settings.disableAdoptionOffers)
                        feature("Group army cards",
                                "Faction leader first, then heir and other generals by unit strength. Matching troops stay together, with melee infantry before ranged infantry and cavalry.",
                                isOn: $vm.settings.groupArmyCards)
                        feature("Unit health bars",
                                "See how many soldiers each unit has left.",
                                isOn: $vm.settings.unitHealthBars)
                    }

                    section("Battles") {
                        feature("Units run by default",
                                "Hold Control while right-clicking to walk.",
                                isOn: $vm.settings.runByDefault)
                        feature("Redraw grouped formations",
                                "Right-drag to draw a new line and change its width without ungrouping your units.",
                                isOn: $vm.settings.reshapeGroups)
                        feature("Steady destination markers",
                                "Hold Space to see where your units are heading.",
                                isOn: $vm.settings.clearFormationMarkers)
                        feature("Skip battle cutscenes",
                                "Keeps the camera with you during sieges and generals’ deaths.",
                                isOn: $vm.settings.disableBattleCutscenes)
                        feature("Always allow battle deployment",
                                "Gives you a pre-battle deployment phase to arrange formations, even when ambushed or surprise-attacked.",
                                isOn: $vm.settings.alwaysAllowDeployment)
                        feature("Tactical zoom (N key)",
                                "Press N in battle for a smooth in-place optical zoom (like later Total War games) without moving your camera or hiding the HUD. Press N again or Escape to zoom back out.",
                                isOn: $vm.settings.tacticalZoom)
                        feature("Hide battle HUD (K key)",
                                "Press K in battle to hide or show the entire battle interface.",
                                isOn: $vm.settings.hideBattleHud)
                        feature("AI control toggle in battle (Command+U)",
                                "Press Command+U during battle to hand control of your army to the battle AI, and press it again to take control back.",
                                isOn: $vm.settings.battleAiControl)
                        feature("AI always attacks in open battles",
                                "Enemy armies come at you instead of holding their ground, hiding or withdrawing, even when you started the battle. Armies in cities, castles and forts still defend, and so do besiegers when you sally out.",
                                isOn: $vm.settings.aiAlwaysAttacks)
                        feature("Remove reinforcement limit",
                                "Allows all reinforcing armies to enter the battlefield at once.",
                                isOn: $vm.settings.unlimitedReinforcements)
                        feature("Skip heavy fog in battles",
                                "Replaces dense fog with other weather for the season and climate. Rain, snow, and light mist stay unchanged.",
                                isOn: $vm.settings.noHeavyFog)
                        feature("Unit kill and prisoner counts",
                                "Shows live kills and captured prisoners on battle unit cards.",
                                isOn: $vm.settings.unitKillCounts)
                    }

                    section("Camera and Controls") {
                        feature("WASD moves the camera",
                                "Hold Command or Control to use the usual shortcuts on these keys.",
                                isOn: $vm.settings.wasdCamera)
                        feature("Free battle camera",
                                "Removes wall, gate, and building camera collisions so your camera can move freely anywhere.",
                                isOn: $vm.settings.freeBattleCamera)
                        feature("Free look (middle mouse button)",
                                "Hold the middle mouse button and move the mouse to turn and tilt the camera, in battle and on the campaign map. The pointer is hidden until you let go, and the view stays where you leave it. Double-click the button to return to the normal view.",
                                isOn: $vm.settings.freeLook)
                        feature("Fixed battle camera angle",
                                "Keeps the battle camera at the same tilt at every zoom level. Off, it looks down more steeply as you zoom out, as in the original game.",
                                isOn: $vm.settings.fixedCameraAngle)
                    }

                    section("Console") {
                        feature("Console and extra commands",
                                "Press the apostrophe key in game. Type extra_help to see the commands.",
                                isOn: $vm.settings.expandedConsole)
                    }
                }
            }
            .padding(.vertical, 4)
        }
    }

    // MARK: - Advanced tab

    @State private var showArguments = false

    private func settingsSwitchRow(_ title: String, _ subtitle: String? = nil, isOn: Binding<Bool>) -> some View {
        HStack(alignment: .center, spacing: 12) {
            VStack(alignment: .leading, spacing: 2) {
                Text(title)
                    .font(.body)
                if let subtitle, !subtitle.isEmpty {
                    Text(subtitle)
                        .font(.caption)
                        .foregroundStyle(.secondary)
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
            Spacer(minLength: 12)
            Toggle(title, isOn: isOn)
                .labelsHidden()
                .toggleStyle(.switch)
                .controlSize(.small)
        }
        .contentShape(Rectangle())
    }

    private var advancedTab: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                settingsGroup("Launch") {
                    HStack(alignment: .center, spacing: 12) {
                        VStack(alignment: .leading, spacing: 2) {
                            Text("M2EX Mode")
                                .font(.body.weight(.semibold))
                            Text("Adds game fixes and support for larger mods. Takes effect on your next launch.")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                                .fixedSize(horizontal: false, vertical: true)
                        }
                        Spacer(minLength: 12)
                        Toggle("M2EX Mode", isOn: $vm.settings.m2exMode)
                            .labelsHidden()
                            .toggleStyle(.switch)
                            .controlSize(.small)
                    }
                    // Sub-option of M2EX Mode (same pattern as "Applies to:" under garrisons).
                    HStack(spacing: 8) {
                        Text("Turn formations with")
                            .font(.callout)
                        selectionMenu("Turn formations with", selection: $vm.settings.dragRotateWithOption,
                                      options: [false, true], value: \.self,
                                      label: { $0 ? "\u{2325} Option" : "\u{2303} Control" })
                        .labelsHidden()
                        .controlSize(.small)
                        .frame(maxWidth: 160, alignment: .leading)
                        Spacer()
                    }
                    .padding(.leading, 20)
                    .help("Command-drag moves a formation. Hold this key and drag to turn it; use the other key to multi-select units.")
                    .disabled(!vm.settings.m2exMode)
                    .opacity(vm.settings.m2exMode ? 1.0 : 0.55)
                }
                settingsGroup("Troubleshooting") {
                    settingsSwitchRow(
                        "Detailed logging",
                        "Turn on before retrying a problem. Then export the log.",
                        isOn: $vm.settings.diagnosticLogging
                    )
                    Divider().opacity(0.55)
                    settingsSwitchRow(
                        "Show session timer",
                        "Shows elapsed session time in the top-right corner while playing.",
                        isOn: $vm.settings.showSessionTimer
                    )
                    Divider().opacity(0.55)
                    logTools
                    Divider().opacity(0.55)
                    HStack(alignment: .center, spacing: 12) {
                        VStack(alignment: .leading, spacing: 2) {
                            Text("Mod cache")
                                .font(.body)
                            Text("Refreshes the mod cache on your next launch. Keeps your saves.")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                        }
                        Spacer(minLength: 12)
                        Button("Rebuild Cache") { vm.rebuildActiveModCaches() }
                            .controlSize(.small)
                            .disabled(vm.isRunning || vm.isPreparingLaunch || vm.isPreparingESTW || vm.isExtractingMod)
                    }
                    if let message = vm.cacheRebuildMessage {
                        Text(message).font(.caption).foregroundStyle(.secondary)
                    }
                    Divider().opacity(0.55)
                    DisclosureGroup(isExpanded: $showArguments) {
                        TextField("Extra launch arguments", text: $vm.settings.extraArgs)
                            .textFieldStyle(.roundedBorder)
                            .controlSize(.small)
                            .padding(.top, 6)
                    } label: {
                        HStack(spacing: 6) {
                            Text("Extra launch arguments")
                                .font(.body)
                            if !showArguments && !vm.settings.extraArgs.isEmpty {
                                Text("Active")
                                    .font(.caption2.weight(.medium))
                                    .foregroundStyle(.secondary)
                                    .padding(.horizontal, 6)
                                    .padding(.vertical, 2)
                                    .background(Color.primary.opacity(0.08), in: Capsule())
                            }
                        }
                    }
                }
            }
            .padding(.horizontal, 6)
            .padding(.vertical, 4)
        }
    }

    private func settingsGroup<Content: View>(_ title: String,
                                               @ViewBuilder content: () -> Content) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title)
                .font(.subheadline.weight(.semibold))
                .foregroundStyle(.secondary)
                .padding(.leading, 4)
                .accessibilityAddTraits(.isHeader)
            VStack(alignment: .leading, spacing: 10) {
                content()
            }
            .padding(.horizontal, 14)
            .padding(.vertical, 10)
            .background(
                RoundedRectangle(cornerRadius: 10, style: .continuous)
                    .fill(Color(nsColor: .controlBackgroundColor).opacity(0.65))
            )
            .overlay(
                RoundedRectangle(cornerRadius: 10, style: .continuous)
                    .strokeBorder(Color.primary.opacity(0.08), lineWidth: 1)
            )
        }
    }

    @ViewBuilder private var logTools: some View {
        HStack(alignment: .center, spacing: 8) {
            Text("Diagnostic logs")
                .font(.body)
            Spacer()
            Button("Open Latest") { vm.openLatestLog() }
                .controlSize(.small)
            Button("Export Log") { vm.exportDiagnosticLog() }
                .controlSize(.small)
            Menu {
                Button("Diagnostics") { vm.openAppSupportSubfolder("diagnostics") }
                Button("Crash Reports") { vm.openAppSupportSubfolder("crashes") }
                Button("Staged Mods") { vm.openAppSupportSubfolder("staged-mods") }
                Button("Application Support") { vm.openAppSupportSubfolder(nil) }
            } label: {
                Label("Folders", systemImage: "folder")
            }
            .controlSize(.small)
            .fixedSize()
        }
        if let message = vm.diagnosticExportMessage {
            HStack {
                Text(message).lineLimit(1).truncationMode(.middle)
                if vm.lastExportedDiagnosticURL != nil && message != "Exporting\u{2026}" {
                    Spacer()
                    Button("Reveal in Finder") { vm.revealExportedDiagnosticLog() }
                    Button("Copy Path") { vm.copyExportedDiagnosticPath() }
                }
            }
            .font(.caption)
            .controlSize(.small)
        }
        if let error = vm.diagnosticExportError {
            Label(error, systemImage: "exclamationmark.triangle.fill")
                .foregroundStyle(.red)
                .font(.caption)
        }
    }

    private var setupTab: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                GroupBox("Game Installation") {
                    VStack(alignment: .leading, spacing: 8) {
                        HStack {
                            TextField("Medieval II: Total War folder or app", text: $vm.gameInputPath)
                                .textFieldStyle(.roundedBorder)
                            Button("Find Game") { vm.autoDetectGameInstall() }
                            Button("Choose Game…") { vm.pickGameSource() }
                        }
                        HStack(spacing: 12) {
                            statusBadge("Game app", ok: vm.validation.hasAppBundle)
                            statusBadge("Game program", ok: vm.validation.hasExecutable)
                            statusBadge("Game data", ok: vm.validation.hasDataDir)
                            statusBadge("Graphics", ok: vm.validation.hasMetalLib)
                            Spacer()
                            if let ver = vm.validation.feralVersion {
                                Text("v\(ver)")
                                    .font(.caption.monospaced())
                                    .foregroundStyle(.secondary)
                            }
                        }
                    }
                    .padding(4)
                }

                GroupBox("Tools and Steam") {
                    HStack(spacing: 14) {
                        statusBadge("Ironcrown features", ok: vm.hasBundledExtender)
                        statusBadge("Mod installer support", ok: vm.hasInnoextract)
                        statusBadge(vm.isSteamRunning ? "Steam Running" : (vm.isSteamInstalled ? "Steam Installed" : "Steam Not Found"),
                                    ok: vm.isSteamRunning || vm.isSteamInstalled)
                        Spacer()
                    }
                    .padding(4)
                }

                GroupBox("Default Mod") {
                    VStack(alignment: .leading, spacing: 8) {
                        Toggle("Use a default mod", isOn: $vm.useDefaultMod)
                            .onChange(of: vm.useDefaultMod) { _, enabled in
                                if !enabled { vm.clearDefaultMod() }
                            }
                        if vm.useDefaultMod {
                            HStack {
                                TextField("Mod folder or installer", text: $vm.modDirPath)
                                    .textFieldStyle(.roundedBorder)
                                Button("Choose Mod…") { vm.pickModFolder() }
                                    .disabled(vm.isExtractingMod)
                            }
                            if !vm.availableConfigs.isEmpty {
                                HStack {
                                    Text("Settings file")
                                        .font(.subheadline)
                                    selectionMenu("Settings file", selection: $vm.selectedCfg,
                                                  options: vm.availableConfigs, value: \.self, label: { $0 })
                                    .labelsHidden()
                                    .frame(maxWidth: 320)
                                    Spacer()
                                }
                            }
                        }
                    }
                    .padding(4)
                }
            }
        }
    }

    private func statusBadge(_ label: String, ok: Bool) -> some View {
        Label(label, systemImage: ok ? "checkmark.circle.fill" : "xmark.circle")
            .font(.caption)
            .foregroundStyle(ok ? .green : .secondary)
    }

    @ViewBuilder
    private func modCompatibilityStatus(_ report: ModCompatibilityReport) -> some View {
        let icon: String = {
            switch report.tier {
            case .standard: return "checkmark.shield.fill"
            case .exceedsStockLimits: return "exclamationmark.triangle.fill"
            case .experimentalEop: return "exclamationmark.triangle.fill"
            }
        }()
        let tint: Color = {
            switch report.tier {
            case .standard: return .green
            case .exceedsStockLimits: return .orange
            case .experimentalEop: return .orange
            }
        }()
        let title: String = {
            switch report.tier {
            case .standard: return "Compatible"
            case .exceedsStockLimits: return "This mod extends the game’s limits and may be less stable."
            case .experimentalEop: return "Some mod features require Windows."
            }
        }()
        let details = ([report.statsSummary] + report.reasons).joined(separator: "\n")

        Label(title, systemImage: icon)
            .font(.caption.weight(.semibold))
            .foregroundStyle(tint)
            .fixedSize(horizontal: false, vertical: true)
            .help(details)
    }

    private var migrationNoticeSheet: some View {
        VStack(alignment: .leading, spacing: 16) {
            HStack(spacing: 12) {
                Image(systemName: "crown.fill")
                    .font(.system(size: 32))
                    .foregroundStyle(.orange)
                VStack(alignment: .leading, spacing: 2) {
                    Text("Welcome to Ironcrown 0.4.0")
                        .font(.title2.bold())
                    Text("Native macOS Migration Notice")
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                }
            }

            Divider()

            VStack(alignment: .leading, spacing: 10) {
                Text("Ironcrown has migrated from the previous Windows-binary native port (0.3.3 and earlier) to Feral Interactive’s native macOS version of Medieval II: Total War.")
                    .fixedSize(horizontal: false, vertical: true)

                Text("This migration was a necessary step. Building directly on Feral’s native macOS engine provides significantly better stability, performance, and mod compatibility on Apple silicon, allowing Ironcrown to focus on extending engine limits, fixing mod crashes, and adding new gameplay and quality-of-life features.")
                    .foregroundStyle(.secondary)
                    .fixedSize(horizontal: false, vertical: true)

                GroupBox {
                    VStack(alignment: .leading, spacing: 6) {
                        Label("What you need if updating from 0.3.3 or earlier", systemImage: "arrow.down.app")
                            .font(.callout.weight(.semibold))
                        Text("Download and install the native macOS version of the game:")
                            .font(.callout)
                            .foregroundStyle(.secondary)
                        Text("• Steam: Total War: MEDIEVAL II – Definitive Edition\n• Mac App Store: Medieval II: Total War Collection")
                            .font(.callout.weight(.medium))
                            .fixedSize(horizontal: false, vertical: true)
                        Text("Once installed, open the Setup tab to confirm your game path (auto-detected for Steam and /Applications). Your existing mods work with Ironcrown 0.4.0.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                            .fixedSize(horizontal: false, vertical: true)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }
            }

            HStack {
                Spacer()
                Button("Got It") {
                    vm.settings.hasSeenFeralMigrationNotice = true
                    showMigrationNotice = false
                    if !vm.isEngineReady {
                        selectedTab = 3
                    }
                }
                .buttonStyle(.borderedProminent)
                .controlSize(.large)
                .keyboardShortcut(.defaultAction)
            }
        }
        .padding(24)
        .frame(width: 520)
        .interactiveDismissDisabled()
    }

    private var updatesTab: some View {
        VStack(alignment: .leading, spacing: 14) {
            GroupBox("GitHub Releases") {
                VStack(alignment: .leading, spacing: 10) {
                    HStack {
                        VStack(alignment: .leading, spacing: 4) {
                            Text("Installed Version: v\(updater.currentVersion)")
                                .font(.headline)
                            Text("Updates are downloaded from https://github.com/\(AppConstants.repoSlug)/releases")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                        }
                        Spacer()
                        Button("Check for Updates") {
                            Task { await updater.checkForUpdates(includePrereleases: vm.settings.enableBetaUpdates) }
                        }
                        .disabled(isUpdating)
                    }

                    Divider()
                    settingsSwitchRow(
                        "Enable beta updates",
                        "Receive pre-release update notifications and choose which launcher version to install.",
                        isOn: $vm.settings.enableBetaUpdates
                    )

                    if vm.settings.enableBetaUpdates && !updater.availableReleases.isEmpty {
                        HStack(spacing: 10) {
                            Text("Version")
                                .font(.callout)
                            selectionMenu(
                                "Version",
                                selection: Binding<Int>(
                                    get: { selectedReleaseID ?? updater.availableReleases.first?.id ?? 0 },
                                    set: { selectedReleaseID = $0 }
                                ),
                                options: updater.availableReleases, value: \.id,
                                label: { rel in
                                    let betaSuffix = rel.prerelease ? " (Beta)" : ""
                                    let curSuffix = SemVer(updater.currentVersion) == rel.version ? " — Installed" : ""
                                    return "\(rel.tagName)\(betaSuffix)\(curSuffix)"
                                })
                            .labelsHidden()
                            .controlSize(.small)
                            .frame(maxWidth: 260, alignment: .leading)
                            Spacer()
                            if let chosen = updater.availableReleases.first(where: { $0.id == (selectedReleaseID ?? updater.availableReleases.first?.id) }) {
                                Button("Install Selected Version") {
                                    Task { await updater.installAppUpdate(release: chosen) }
                                }
                                .controlSize(.small)
                                .disabled(isUpdating)
                            }
                        }
                        .padding(.leading, 20)
                    }

                    Divider()
                    updateStatusView
                }
                .padding(6)
            }
            Spacer()
        }
    }

    @ViewBuilder
    private var updateStatusView: some View {
        switch updater.status {
        case .idle:
            Text("Click \"Check for Updates\" to check GitHub Releases for new versions.")
                .foregroundStyle(.secondary)
        case .checking:
            HStack(spacing: 8) {
                ProgressView().controlSize(.small)
                Text("Checking GitHub Releases…")
            }
        case .upToDate:
            Label("\(AppConstants.appName) is up to date (v\(updater.currentVersion)).",
                  systemImage: "checkmark.circle.fill")
                .foregroundStyle(.green)
        case .noReleasesYet:
            Label("No releases have been published to GitHub yet.",
                  systemImage: "info.circle")
                .foregroundStyle(.secondary)
        case .updateAvailable(let rel):
            VStack(alignment: .leading, spacing: 8) {
                HStack {
                    Label("New release available: \(rel.tagName)", systemImage: "sparkles")
                        .font(.headline)
                        .foregroundStyle(.green)
                    if rel.prerelease {
                        Text("PRE-RELEASE")
                            .font(.caption2.bold())
                            .padding(.horizontal, 6)
                            .padding(.vertical, 2)
                            .background(Color.orange.opacity(0.2), in: Capsule())
                            .foregroundStyle(.orange)
                    }
                    Spacer()
                    Button("Download & Install Update") {
                        Task { await updater.installAppUpdate(release: rel) }
                    }
                    .buttonStyle(.borderedProminent)
                }
                if !rel.body.isEmpty {
                    ScrollView {
                        Text(rel.body)
                            .font(.callout)
                            .frame(maxWidth: .infinity, alignment: .leading)
                    }
                    .frame(maxHeight: 200)
                    .padding(8)
                    .background(Color.black.opacity(0.15), in: RoundedRectangle(cornerRadius: 6))
                }
            }
        case .downloading(let msg), .installing(let msg):
            VStack(alignment: .leading, spacing: 6) {
                HStack(spacing: 8) {
                    ProgressView().controlSize(.small)
                    Text(msg)
                }
                if !updater.logLines.isEmpty {
                    Text(updater.logLines.suffix(4).joined(separator: "\n"))
                        .font(.caption.monospaced())
                        .foregroundStyle(.secondary)
                }
            }
        case .error(let err):
            Label(err, systemImage: "exclamationmark.triangle.fill")
                .foregroundStyle(.red)
        }
    }

    private var isUpdating: Bool {
        switch updater.status {
        case .checking, .downloading, .installing: return true
        default: return false
        }
    }
}
