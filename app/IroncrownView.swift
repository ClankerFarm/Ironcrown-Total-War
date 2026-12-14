import AppKit
import SwiftUI

struct IroncrownView: View {
    @ObservedObject var vm: IroncrownViewModel
    @ObservedObject var updater: GitHubUpdater
    @State private var selectedTab: Int = 0
    @State private var showBuildLog: Bool = true
    @State private var showMergeConfirm: Bool = false

    var body: some View {
        VStack(spacing: 0) {
            headerBar
            Divider()
            TabView(selection: $selectedTab) {
                generalTab
                    .tabItem { Label("General", systemImage: "slider.horizontal.3") }
                    .tag(0)
                extraTab
                    .tabItem { Label("Extra", systemImage: "wand.and.stars") }
                    .tag(1)
                advancedTab
                    .tabItem { Label("Advanced", systemImage: "gearshape.2") }
                    .tag(2)
                setupTab
                    .tabItem { Label("Setup", systemImage: "hammer.fill") }
                    .tag(3)
                updatesTab
                    .tabItem { Label("Updates", systemImage: "arrow.triangle.2.circlepath") }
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
            if !vm.isEngineReady {
                selectedTab = 3
            }
        }
        .alert("Mod Requires Extended Mode", isPresented: $vm.pendingExtendedModeConfirmation) {
            Button("Switch to Extended Mode & Play") {
                vm.switchToExtendedModeAndLaunch()
            }
            Button("Try Standard Mode Anyway") {
                vm.launchGame(bypassCompatibilityPrompt: true)
            }
            Button("Cancel", role: .cancel) {}
        } message: {
            let details = vm.activeModCompatibility?.reasons.map { "• \($0)" }.joined(separator: "\n") ?? ""
            Text("This mod goes beyond verified Standard Mode compatibility:\n\n\(details)\n\nSwitching to Extended / Experimental Mode ('On Your Own') enables binary limit extenders (>31 factions, >7 cultures, >500 units, >199 regions) and best-effort launch, but unsupported mod features or M2TWEOP scripts may still misbehave or crash.")
        }
    }

    private var headerBar: some View {
        HStack(spacing: 12) {
            Image(systemName: "crown.fill")
                .font(.system(size: 26))
                .foregroundStyle(.orange)
            HStack(spacing: 8) {
                Text(AppConstants.appName)
                    .font(.title2.bold())
                Text("v\(updater.currentVersion)")
                    .font(.caption.monospaced().weight(.semibold))
                    .padding(.horizontal, 8)
                    .padding(.vertical, 2)
                    .background(Color.orange.opacity(0.18), in: Capsule())
                    .foregroundStyle(.orange)
            }
            Spacer()
            if case .updateAvailable(let rel) = updater.status {
                Button {
                    selectedTab = 4
                } label: {
                    Label("Update \(rel.tagName)", systemImage: "arrow.down.circle.fill")
                }
                .buttonStyle(.bordered)
                .tint(.green)
            }
            if vm.isEngineOutdated && !vm.isBuilding {
                Button {
                    selectedTab = 3
                } label: {
                    Label("Rebuild Engine", systemImage: "hammer.fill")
                }
                .buttonStyle(.bordered)
                .tint(.orange)
            }
            Button {
                if !vm.activeESTWEdition.launchesNatively { selectedTab = 0 }
                vm.launchGame()
            } label: {
                if !vm.activeESTWEdition.launchesNatively {
                    Label(vm.isPreparingESTW ? "Preparing…" : "Prepare Mod Folder…", systemImage: "folder.badge.plus")
                } else {
                    Label(vm.isRunning ? "Running…" : "Play", systemImage: "play.fill")
                        .frame(minWidth: 90)
                }
            }
            .buttonStyle(.borderedProminent)
            .controlSize(.large)
            .disabled((vm.activeESTWEdition.launchesNatively && !vm.isEngineReady)
                      || vm.isRunning || vm.isBuilding || vm.isExtractingMod || vm.isPreparingESTW)
        }
        .padding(.horizontal, 20)
        .padding(.vertical, 14)
        .background(.bar)
    }

    private var generalTab: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                GroupBox("Controls") {
                    VStack(alignment: .leading, spacing: 8) {
                        Toggle("WASD Camera Movement", isOn: $vm.settings.wasdCamera)
                        Text("Maps W/A/S/D to camera pan (Up/Left/Down/Right) and blocks conflicting letter shortcuts (like D for Diplomacy) while active. Automatically paused in the console or when holding Ctrl/Cmd.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }

                GroupBox("Gameplay") {
                    VStack(alignment: .leading, spacing: 8) {
                        Toggle("Improved Campaign AI", isOn: $vm.settings.improvedCampaignAI)
                        Text("Uses an improved campaign AI database for smarter diplomacy and invasion planning without modifying mod files.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        Toggle("Improved Battle Formations & Pathfinding", isOn: $vm.settings.improvedBattleAI)
                        Text("Uses improved battle formation AI and relaxed slope pathfinding without modifying mod files.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        Toggle("Night Attacks for Any General", isOn: $vm.settings.easyNightFight)
                        Text("Allows any general to attempt night battles regardless of traits.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }

                GroupBox("Display & Frame Rate") {
                    VStack(alignment: .leading, spacing: 12) {
                        HStack {
                            Text("Frame Rate Limit:")
                                .frame(width: 130, alignment: .leading)
                            Picker("", selection: $vm.settings.frameLimit) {
                                ForEach(FrameLimitOption.allCases) { opt in
                                    Text(opt.label).tag(opt)
                                }
                            }
                            .pickerStyle(.segmented)
                            .labelsHidden()
                        }

                        HStack {
                            Text("Display Mode:")
                                .frame(width: 130, alignment: .leading)
                            Picker("", selection: $vm.settings.displayMode) {
                                ForEach(DisplayModeOption.allCases) { opt in
                                    Text(opt.label).tag(opt)
                                }
                            }
                            .labelsHidden()
                            .frame(maxWidth: 260)
                        }

                        Toggle(
                            "Enable VSync",
                            isOn: Binding(
                                get: { vm.settings.frameLimit == .off ? false : vm.settings.vsync },
                                set: { vm.settings.vsync = $0 }
                            )
                        )
                        .disabled(vm.settings.frameLimit == .off)
                        if vm.settings.frameLimit == .off {
                            Text("VSync is disabled when Frame Rate Limit is Off so FPS can run uncapped.")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                        }
                        Toggle("Show Live FPS Counter (On-Screen)", isOn: $vm.settings.showFpsOverlay)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }

                GroupBox("Active Installation") {
                    VStack(alignment: .leading, spacing: 10) {
                        HStack {
                            Text("Game Install:")
                                .foregroundStyle(.secondary)
                                .frame(width: 96, alignment: .leading)
                            Text(vm.activeGameDir.isEmpty ? "Not configured (see Setup tab)" : vm.activeGameDir)
                                .font(.caption.monospaced())
                                .lineLimit(1)
                                .truncationMode(.middle)
                        }
                        HStack {
                            Text("Launch Target:")
                                .foregroundStyle(.secondary)
                                .frame(width: 96, alignment: .leading)
                            Picker("", selection: $vm.settings.launchMode) {
                                ForEach(LaunchModeOption.allCases) { mode in
                                    Text(mode.label).tag(mode)
                                }
                            }
                            .pickerStyle(.segmented)
                            .labelsHidden()
                        }
                        if vm.settings.launchMode == .mod {
                            HStack {
                                Text("Active Mod:")
                                    .foregroundStyle(.secondary)
                                    .frame(width: 96, alignment: .leading)
                                Text(vm.activeModDir.isEmpty ? "No mod selected" : vm.activeModDir)
                                    .font(.caption.monospaced())
                                    .foregroundStyle(vm.activeModDir.isEmpty ? .orange : .primary)
                                    .lineLimit(1)
                                    .truncationMode(.middle)
                                Spacer()
                                Button("Choose Mod…") { vm.chooseModFolder() }
                                    .controlSize(.small)
                                    .disabled(vm.isExtractingMod)
                                if vm.settings.customModDir != nil {
                                    Button("Reset") { vm.resetModToBuiltDefault() }
                                        .controlSize(.small)
                                        .disabled(vm.isExtractingMod)
                                }
                            }
                            if vm.activeModIsUnextractedInstaller && !vm.isExtractingMod {
                                HStack(spacing: 8) {
                                    Label("Installer pack detected — will unpack automatically on Play.", systemImage: "shippingbox.fill")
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
                            if let extractErr = vm.modExtractError {
                                Label(extractErr, systemImage: "exclamationmark.triangle.fill")
                                    .foregroundStyle(.red)
                                    .font(.caption)
                            }
                            Text("Supports extracted mod folders as well as Inno Setup .exe installers (e.g. DaC v5).")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                            if vm.activeESTWEdition.launchesNatively && !vm.availableConfigsForActiveMod.isEmpty {
                                HStack {
                                    Text("Mod Config:")
                                        .foregroundStyle(.secondary)
                                        .frame(width: 96, alignment: .leading)
                                    Picker("", selection: Binding(
                                        get: { vm.activeModCfg },
                                        set: { vm.settings.customModCfg = $0 }
                                    )) {
                                        ForEach(vm.availableConfigsForActiveMod, id: \.self) { cfg in
                                            Text(cfg).tag(cfg)
                                        }
                                    }
                                    .labelsHidden()
                                    .frame(maxWidth: 280)
                                }
                            }
                            if vm.activeModIsOriginalESTW || vm.activeESTWEdition == .enhanced {
                                Divider()
                                estwAddOns
                            }
                            if let report = vm.activeModCompatibility {
                                Divider()
                                modCompatibilityCard(report)
                            }
                        } else {
                            Text("Launching base Medieval II: Total War (no mod).")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                        }
                        Divider()
                        HStack {
                            Text("Engine Mode:")
                                .foregroundStyle(.secondary)
                                .frame(width: 96, alignment: .leading)
                            Picker("", selection: $vm.settings.compatibilityMode) {
                                ForEach(CompatibilityModeOption.allCases) { opt in
                                    Text(opt.label).tag(opt)
                                }
                            }
                            .pickerStyle(.segmented)
                            .labelsHidden()
                        }
                        if vm.settings.compatibilityMode == .standard {
                            Text("Standard Mode: Hardened native engine for Vanilla and standard mods (≤31 factions, ≤7 cultures, ≤10 religions, ≤500 units, ≤199 regions, no M2TWEOP DLLs).")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                        } else {
                            HStack(alignment: .top, spacing: 8) {
                                Image(systemName: "exclamationmark.triangle.fill")
                                    .foregroundStyle(.orange)
                                Text("Extended / Experimental Mode ('On Your Own'): Enables engine limit extenders (>31 factions, >7 cultures, >500 units, >199 regions) and best-effort launch of M2TWEOP mods. Windows DLLs and EOP Lua scripts cannot run on macOS — experimental mods may misbehave or crash.")
                                    .font(.caption)
                                    .foregroundStyle(.orange)
                            }
                            .padding(8)
                            .frame(maxWidth: .infinity, alignment: .leading)
                            .background(Color.orange.opacity(0.10), in: RoundedRectangle(cornerRadius: 6))
                        }
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }
                .disabled(vm.isPreparingESTW)
            }
        }
    }

    private var estwAddOns: some View {
        VStack(alignment: .leading, spacing: 8) {
            if vm.activeModIsOriginalESTW {
                Picker("Elder Scrolls Edition", selection: Binding(
                    get: { vm.settings.estwEdition },
                    set: { vm.selectESTWEdition($0) }
                )) {
                    ForEach([ESTWEdition.original, .unofficialPatch]) { edition in
                        Text(edition.label).tag(edition)
                    }
                }
                .frame(maxWidth: 400, alignment: .leading)
            }

            switch vm.activeESTWEdition {
            case .original:
                EmptyView()
            case .unofficialPatch:
                estwFolderRow(.unofficialPatch)
            case .enhanced:
                if vm.activeEnhancedUpdateMerged {
                    Text("The Enhanced v2.02 update is merged into this mod folder.")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                } else {
                    estwFolderRow(.enhancedUpdate)
                }
            }

            if vm.activeESTWEdition != .original {
                Text(vm.activeESTWEdition.runtimeNote)
                    .font(.caption)
                    .foregroundStyle(.secondary)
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
                    .help("Copy the update into the Tamriel Enhanced folder and move the update folder to the Trash")
                    .confirmationDialog(
                        "Merge the v2.02 update into Tamriel Enhanced?",
                        isPresented: $showMergeConfirm
                    ) {
                        Button("Merge") { vm.mergeESTWUpdate() }
                        Button("Cancel", role: .cancel) {}
                    } message: {
                        Text("The update’s files replace the matching files in “\(URL(fileURLWithPath: vm.activeModDir).lastPathComponent)”. The update folder then moves to the Trash. Back up the mod folder first if you may want the unpatched version.")
                    }
                Button("Remove") { vm.removeESTWUpdate() }
                    .controlSize(.small)
            }
            Button("Choose Folder…") { vm.chooseESTWFolder(addOn) }
                .accessibilityLabel("Choose \(addOn.label) folder")
                .controlSize(.small)
        }
    }

    private var extraTab: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                GroupBox("Battle Controls") {
                    VStack(alignment: .leading, spacing: 8) {
                        Toggle(vm.settings.dragRotateWithOption
                               ? "Formation Drag & Rotate (⌘ / ⌥ + Drag)"
                               : "Formation Drag & Rotate (⌘ / ⌃ + Drag)",
                               isOn: $vm.settings.cmdDragFormation)
                        Text(vm.settings.dragRotateWithOption
                             ? "Hold ⌘ + Left-Drag to move selected units while keeping their exact formation and facing. Hold ⌥ + Left-Drag to rotate the formation in place (or hold ⌥ during a ⌘-drag to turn it live); ⌃ keeps its normal game actions. Also makes standard right-click dragging more responsive."
                             : "Hold ⌘ + Left-Drag to move selected units while keeping their exact formation and facing. Hold ⌃ + Left-Drag to rotate the formation in place (or hold ⌃ during a ⌘-drag to turn it live); ⌥ takes over Ctrl actions (such as multi-selecting unit cards). Also makes standard right-click dragging more responsive.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        Toggle("Rotate with ⌥ Option (keep ⌃ Control as default)", isOn: $vm.settings.dragRotateWithOption)
                            .padding(.leading, 20)
                            .disabled(!vm.settings.cmdDragFormation)
                        Text("Off: ⌃ rotates and ⌥ does the game's Ctrl actions. On: ⌥ rotates and ⌃ works as normal in game (multi-select, walk with Run by Default).")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                            .padding(.leading, 20)
                        Toggle("Solid Bright Formation Markers (No Flicker)", isOn: $vm.settings.clearFormationMarkers)
                        Text("When you hold Space to preview the formation a moving unit will take at its destination, that preview is drawn steady (no blinking) in vivid magenta, unaffected by terrain lighting and never hidden by the ground, so it stands out on snow, grass and sand. Markers under units stay as in the original game.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        Toggle("Disable Battle Event Cutscenes", isOn: $vm.settings.disableBattleCutscenes)
                        Text("Prevents the camera from hijacking control for gate breaches, siege towers, and general deaths.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        Toggle("Unlimited Battlefield Reinforcements", isOn: $vm.settings.unlimitedReinforcements)
                        Text("Removes the engine cap that holds back reinforcement armies in large battles.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        Toggle("Run by Default", isOn: $vm.settings.runByDefault)
                        Text("Right-click move orders make units run instead of walk. Hold ⌃ Control while right-clicking to walk. Shift (waypoints) and the other order modifiers work as before.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        Toggle("Battle Speed up to 12x", isOn: $vm.settings.battleSpeed12x)
                        Text("Adds a 12x battle speed above the standard 6x. At 6x, press Ultra Fast-Forward or Page Up again for 12x; Page Down steps back to 6x. Normal 1x, 2x and 6x are unchanged.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }

                GroupBox("Camera") {
                    VStack(alignment: .leading, spacing: 8) {
                        Toggle("Improved Camera Control (Uncapped Zoom)", isOn: $vm.settings.improvedCamera)
                        Text("Removes battle camera restrictions so you can move freely across the entire battlefield, zooms down to soldier level, and raises zoom-out limits (battle 150, campaign 100).")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        Toggle("360° Rotatable Campaign Camera", isOn: $vm.settings.campaignRotateCamera)
                        Text("Rotate the campaign map freely 360° with Q/E or Middle-Mouse drag (Home resets to North). WASD and arrow keys pan relative to the camera.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }

                GroupBox("Campaign") {
                    VStack(alignment: .leading, spacing: 8) {
                        Toggle("Unit Health Bars", isOn: $vm.settings.unitHealthBars)
                        Toggle("No Fog in Owned Territory", isOn: $vm.settings.ownedTerritoryVision)
                        Text("Keeps every region whose settlement you control fully visible. Capturing a settlement lifts fog across its region; losing it restores fog.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        Toggle("Universal Armour Upgrades", isOn: $vm.settings.universalArmourUpgrades)
                        Text("Allows every unit to upgrade armour up to the maximum tier even if its unit entry omits higher upgrade levels.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        Toggle("Population on Disband", isOn: $vm.settings.populationOnDisband)
                        Text("Disbanding a unit inside an owned settlement returns its soldiers to that settlement's population.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }

                GroupBox("Automatic Garrisons") {
                    VStack(alignment: .leading, spacing: 10) {
                        Toggle("Enable Automatic Garrisons", isOn: $vm.settings.autoGarrisons)
                        HStack {
                            Text("Applies to:")
                                .frame(width: 150, alignment: .leading)
                            Picker("", selection: $vm.settings.garrisonScope) {
                                ForEach(GarrisonScopeOption.allCases) { Text($0.label).tag($0) }
                            }
                            .labelsHidden()
                            .frame(maxWidth: 220)
                        }
                        .disabled(!vm.settings.autoGarrisons)
                        Text("Settlements raise a local defense force and replace one lost unit per turn. Defenders appear under Garrison and have their own slots when a regular army is stationed there.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }

                GroupBox("Replenishment") {
                    VStack(alignment: .leading, spacing: 10) {
                        Toggle("Enable Replenishment", isOn: $vm.settings.replenishEnabled)
                        HStack {
                            Text("Speed:")
                                .frame(width: 150, alignment: .leading)
                            Picker("", selection: $vm.settings.replenish) {
                                ForEach(ReplenishOption.allCases) { Text($0.label).tag($0) }
                            }
                            .labelsHidden()
                            .frame(maxWidth: 220)
                        }
                        .disabled(!vm.settings.replenishEnabled)
                        HStack {
                            Text("Applies to:")
                                .frame(width: 150, alignment: .leading)
                            Picker("", selection: $vm.settings.replenishScope) {
                                ForEach(GarrisonScopeOption.allCases) { Text($0.label).tag($0) }
                            }
                            .labelsHidden()
                            .frame(maxWidth: 220)
                        }
                        .disabled(!vm.settings.replenishEnabled)
                        Text("Gradual, as in modern Total War: depleted units refill every turn on friendly ground (Normal: 8% on the march, 15% camped, 20% in a settlement or fort and for garrisons). Nothing in enemy lands. Works in existing saves.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }

                GroupBox("Expanded Console Commands") {
                    VStack(alignment: .leading, spacing: 10) {
                        Toggle("Enable Expanded Console Commands", isOn: $vm.settings.expandedConsole)
                        Text("Adds campaign commands for settlements, movement, diplomacy, and treasury management. Enter extra_help in the game console to see the available commands.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }
            }
        }
    }

    private var advancedTab: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                GroupBox("Graphics") {
                    VStack(alignment: .leading, spacing: 10) {
                        Toggle("Post-Process Anti-Aliasing (SMAA)", isOn: $vm.settings.postAA)
                        HStack {
                            Text("Anisotropic Filtering:")
                                .frame(width: 150, alignment: .leading)
                            Picker("", selection: $vm.settings.anisotropy) {
                                Text("Game Default").tag(0)
                                Text("2x").tag(2)
                                Text("4x").tag(4)
                                Text("8x").tag(8)
                                Text("16x").tag(16)
                            }
                            .labelsHidden()
                            .frame(maxWidth: 180)
                        }
                        HStack {
                            Text("Texture Quality:")
                                .frame(width: 150, alignment: .leading)
                            Picker("", selection: $vm.settings.textureQuality) {
                                ForEach(TextureQualityOption.allCases) { Text($0.label).tag($0) }
                            }
                            .labelsHidden()
                            .frame(maxWidth: 220)
                        }
                        Text("Original keeps vanilla mipmap LOD selection. Sharper (LOD bias) uses a negative mipmap bias (-0.5) so distant textures stay crisper.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        HStack {
                            Text("Graphics Backend:")
                                .frame(width: 150, alignment: .leading)
                            Picker("", selection: $vm.settings.graphicsBackend) {
                                ForEach(GraphicsBackendOption.allCases) { Text($0.label).tag($0) }
                            }
                            .labelsHidden()
                            .frame(maxWidth: 260)
                        }
                        if vm.settings.graphicsBackend == .metal {
                            Text("Native Metal talks to the GPU directly. If you see glitches, switch back to SDL GPU.")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                        }
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }

                GroupBox("Diagnostics & Launch Arguments") {
                    VStack(alignment: .leading, spacing: 10) {
                        Toggle("Enable Full Diagnostic Logging (for troubleshooting & AI bug reports)", isOn: $vm.settings.diagnosticLogging)
                        Text("Logs detailed engine startup, mod loading, graphics, input, campaign, garrison, and heartbeat diagnostics (automatically includes FPS timing and input logging). After reproducing an issue, click Export Diagnostic Log to generate a single file ready to share with AI or developers.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                        Divider()
                        Toggle("Log FPS & Frame Timing every 5s", isOn: $vm.settings.fpsLogReport)
                            .disabled(vm.settings.diagnosticLogging)
                        Toggle("Enable Runtime Import Trace (MFMTW_TRACE=1)", isOn: $vm.settings.runtimeTrace)
                        Toggle("Log Mouse & Keyboard Input (for bug reports)", isOn: $vm.settings.inputTrace)
                            .disabled(vm.settings.diagnosticLogging)
                        HStack {
                            Text("Extra Arguments:")
                                .frame(width: 120, alignment: .leading)
                            TextField("e.g. -show_err -nm", text: $vm.settings.extraArgs)
                                .textFieldStyle(.roundedBorder)
                        }
                        HStack(spacing: 10) {
                            Button {
                                vm.exportDiagnosticLog()
                            } label: {
                                Label("Export Diagnostic Log", systemImage: "doc.text.magnifyingglass")
                            }
                            .buttonStyle(.borderedProminent)
                            Button("Diagnostics Folder") { vm.openAppSupportSubfolder("diagnostics") }
                            Button("Open Latest Log") { vm.openLatestLog() }
                        }
                        .controlSize(.small)
                        HStack(spacing: 10) {
                            Button("Open Data Folder") { vm.openAppSupportSubfolder(nil) }
                            Button("Crash Reports") { vm.openAppSupportSubfolder("crashes") }
                            Button("Hang Reports") { vm.openAppSupportSubfolder("hangs") }
                        }
                        .controlSize(.small)
                        if let msg = vm.diagnosticExportMessage {
                            HStack(spacing: 8) {
                                Label(msg, systemImage: "checkmark.circle.fill")
                                    .foregroundStyle(.green)
                                    .font(.caption)
                                Spacer()
                                Button("Reveal in Finder") { vm.revealExportedDiagnosticLog() }
                                    .controlSize(.mini)
                                Button("Copy Path") { vm.copyExportedDiagnosticPath() }
                                    .controlSize(.mini)
                            }
                        }
                        if let err = vm.diagnosticExportError {
                            Label(err, systemImage: "exclamationmark.triangle.fill")
                                .foregroundStyle(.red)
                                .font(.caption)
                        }
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(4)
                }
            }
        }
    }

    private var setupTab: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                if !vm.hasCommandLineTools {
                    GroupBox {
                        VStack(alignment: .leading, spacing: 8) {
                            Label("Apple Developer Tools required once",
                                  systemImage: "exclamationmark.triangle.fill")
                                .foregroundStyle(.orange)
                                .font(.headline)
                            Text("Ironcrown needs Apple's Command Line Tools (clang++) to compile your lifted Medieval II executable locally. Click Install below, finish the macOS prompt, then click Re-check.")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                            HStack(spacing: 10) {
                                Button("Install Apple Developer Tools") {
                                    vm.installCommandLineTools()
                                }
                                .buttonStyle(.borderedProminent)
                                Button("Re-check") {
                                    vm.checkToolchain()
                                }
                            }
                            .controlSize(.small)
                        }
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .padding(4)
                    }
                }

                GroupBox("1. Windows Game Source (Medieval II: Total War)") {
                    VStack(alignment: .leading, spacing: 8) {
                        HStack {
                            TextField("Select Medieval II Total War folder or medieval2.exe…", text: $vm.gameInputPath)
                                .textFieldStyle(.roundedBorder)
                            Button("Choose…") { vm.pickGameSource() }
                        }
                        HStack(spacing: 12) {
                            statusBadge("medieval2.exe", ok: vm.validation.hasExe)
                            statusBadge("msvcp71.dll", ok: vm.validation.hasMsvcp71)
                            statusBadge("msvcr71.dll", ok: vm.validation.hasMsvcr71)
                            statusBadge("granny2.dll", ok: vm.validation.hasGranny2)
                            Spacer()
                        }
                        Text("Your original Windows game files are read-only inputs and are never modified.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    .padding(4)
                }

                GroupBox("2. Mod (Optional)") {
                    VStack(alignment: .leading, spacing: 8) {
                        Toggle("Set a default mod (optional)", isOn: $vm.useMod)
                        if vm.useMod {
                            HStack {
                                TextField("Select mod folder or .exe installer (e.g. The_Elder_Scrolls, DaC v5.exe)…", text: $vm.modDirPath)
                                    .textFieldStyle(.roundedBorder)
                                Button("Choose…") { vm.pickModFolder() }
                                    .disabled(vm.isExtractingMod)
                            }
                            if vm.activeModIsUnextractedInstaller && !vm.isExtractingMod {
                                HStack(spacing: 8) {
                                    Label("Installer pack detected — will unpack automatically on Play.", systemImage: "shippingbox.fill")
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
                            if let extractErr = vm.modExtractError {
                                Label(extractErr, systemImage: "exclamationmark.triangle.fill")
                                    .foregroundStyle(.red)
                                    .font(.caption)
                            }
                            if !vm.availableConfigs.isEmpty {
                                HStack {
                                    Text("Mod Config (.cfg):")
                                        .font(.subheadline)
                                    Picker("", selection: $vm.selectedCfg) {
                                        ForEach(vm.availableConfigs, id: \.self) { cfg in
                                            Text(cfg).tag(cfg)
                                        }
                                    }
                                    .labelsHidden()
                                    .frame(maxWidth: 320)
                                    Spacer()
                                }
                            } else if !vm.modDirPath.isEmpty {
                                Text("No .cfg file found in mod folder (the game will launch without @mod.cfg).")
                                    .font(.caption)
                                    .foregroundStyle(.secondary)
                            }
                        }
                        Text("You can switch between Base Game (Vanilla) and any mod anytime in the General tab without rebuilding.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    .padding(4)
                }

                GroupBox("3. Native Engine") {
                    VStack(alignment: .leading, spacing: 10) {
                        HStack {
                            if let m = vm.manifest, vm.isEngineReady {
                                Label("Built engine v\(m.version) ready", systemImage: "checkmark.circle.fill")
                                    .foregroundStyle(vm.isEngineOutdated ? .orange : .green)
                            } else {
                                Label("Native engine not built yet", systemImage: "hammer")
                                    .foregroundStyle(.secondary)
                            }
                            Spacer()
                            Toggle("Clean rebuild (re-lift from scratch)", isOn: $vm.cleanRebuild)
                                .controlSize(.small)
                        }

                        Label(
                            vm.hasBundledSDK
                                ? "Runtime SDK bundled (v\(vm.bundledVersion))"
                                : (vm.isSDKReady
                                    ? "Runtime SDK cached (v\(vm.bundledVersion))"
                                    : "Runtime SDK will download automatically from GitHub"),
                            systemImage: vm.isSDKReady ? "checkmark.seal.fill" : "arrow.down.circle"
                        )
                        .font(.caption)
                        .foregroundStyle(vm.isSDKReady ? .green : .secondary)

                        HStack(spacing: 12) {
                            if vm.isBuilding {
                                Button("Cancel Build", role: .destructive) { vm.cancelBuild() }
                            } else {
                                Button {
                                    vm.startEngineBuild()
                                } label: {
                                    Label(vm.isEngineReady ? "Rebuild Native Engine" : "Build Native Engine", systemImage: "hammer.fill")
                                }
                                .buttonStyle(.borderedProminent)
                                .disabled(!vm.validation.isValid || !vm.hasCommandLineTools)
                            }
                            Spacer()
                        }

                        if vm.isBuilding || vm.progress > 0 {
                            VStack(alignment: .leading, spacing: 4) {
                                ProgressView(value: vm.progress)
                                Text(vm.stageText)
                                    .font(.caption)
                                    .foregroundStyle(.secondary)
                            }
                        }

                        if let err = vm.buildError {
                            Label(err, systemImage: "xmark.octagon.fill")
                                .foregroundStyle(.red)
                                .font(.callout)
                        }
                    }
                    .padding(4)
                }

                DisclosureGroup("Build Log", isExpanded: $showBuildLog) {
                    VStack(alignment: .trailing, spacing: 6) {
                        ScrollView {
                            Text(vm.logText.isEmpty ? "Build output will appear here…" : vm.logText)
                                .font(.system(.caption, design: .monospaced))
                                .frame(maxWidth: .infinity, alignment: .leading)
                                .textSelection(.enabled)
                                .padding(8)
                        }
                        .frame(height: 150)
                        .background(Color.black.opacity(0.2), in: RoundedRectangle(cornerRadius: 6))

                        if !vm.logText.isEmpty {
                            Button("Copy Log") {
                                NSPasteboard.general.clearContents()
                                NSPasteboard.general.setString(vm.logText, forType: .string)
                            }
                            .controlSize(.small)
                        }
                    }
                }
            }
        }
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
                            Task { await updater.checkForUpdates() }
                        }
                        .disabled(isUpdating)
                    }

                    Divider()
                    updateStatusView

                    if vm.isEngineOutdated {
                        Divider()
                        HStack {
                            Label("Your built engine (v\(vm.manifest?.version ?? "?")) is older than Ironcrown v\(vm.bundledVersion). Rebuild in Setup to apply engine updates.",
                                  systemImage: "exclamationmark.triangle.fill")
                                .font(.caption)
                                .foregroundStyle(.orange)
                            Spacer()
                            Button("Go to Setup") { selectedTab = 3 }
                                .controlSize(.small)
                        }
                    }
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
                    .frame(maxHeight: 160)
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

    private func statusBadge(_ label: String, ok: Bool) -> some View {
        Label(label, systemImage: ok ? "checkmark.circle.fill" : "xmark.circle")
            .font(.caption)
            .foregroundStyle(ok ? .green : .secondary)
    }

    @ViewBuilder
    private func modCompatibilityCard(_ report: ModCompatibilityReport) -> some View {
        let icon: String = {
            switch report.tier {
            case .standard: return "checkmark.shield.fill"
            case .requiresExtended: return "exclamationmark.triangle.fill"
            case .experimentalEop: return "exclamationmark.octagon.fill"
            }
        }()
        let tint: Color = {
            switch report.tier {
            case .standard: return .green
            case .requiresExtended: return .yellow
            case .experimentalEop: return .orange
            }
        }()
        let title: String = {
            switch report.tier {
            case .standard: return "Standard Compatible"
            case .requiresExtended: return "Requires Extended Mode"
            case .experimentalEop: return "M2TWEOP / Windows DLLs Detected (Experimental)"
            }
        }()

        VStack(alignment: .leading, spacing: 4) {
            HStack(spacing: 8) {
                Label(title, systemImage: icon)
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(tint)
                Spacer()
                if report.requiresExtendedMode && vm.settings.compatibilityMode == .standard {
                    Button("Use Extended Mode") {
                        vm.settings.compatibilityMode = .extended
                    }
                    .controlSize(.mini)
                }
            }
            Text(report.statsSummary)
                .font(.caption2.monospaced())
                .foregroundStyle(.secondary)
            ForEach(report.reasons, id: \.self) { reason in
                Text("• \(reason)")
                    .font(.caption2)
                    .foregroundStyle(tint)
            }
        }
        .padding(8)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(tint.opacity(0.08), in: RoundedRectangle(cornerRadius: 6))
    }
}
