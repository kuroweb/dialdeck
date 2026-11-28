import DialDeckKit
import ServiceManagement
import SwiftUI

/// The menu bar menu: what reaches the device, the settings window, and launch at login.
struct MenuContent: View {
    @ObservedObject var link: DeviceLink
    @ObservedObject var orca: OrcaBridge
    @ObservedObject var usage: UsageMonitor
    @Environment(\.openSettings) private var openSettings
    @State private var launchAtLogin = SMAppService.mainApp.status == .enabled

    var body: some View {
        Text(deviceText)
        Text(orcaText)
        ForEach(usage.shownProviders) { Text(usageText($0)) }
        Divider()
        Button("Settings…") {
            // A menu bar app is not active on its own; without this the window opens behind others.
            NSApp.activate(ignoringOtherApps: true)
            openSettings()
        }
        .keyboardShortcut(",")
        Toggle("Launch at Login", isOn: $launchAtLogin)
            .onChange(of: launchAtLogin) { _, enabled in setLaunchAtLogin(enabled) }
        Divider()
        Button("Quit DialDeck") { NSApp.terminate(nil) }
            .keyboardShortcut("q")
    }

    private var deviceText: String {
        switch link.state {
        case .ready: "Device: connected"
        case .connecting: "Device: connecting"
        case .searching: "Device: not connected"
        case .bluetoothOff: "Device: Bluetooth off"
        case .bluetoothDenied: "Device: Bluetooth not allowed for DialDeck"
        case .failed(let message): "Device: \(message)"
        }
    }

    private var orcaText: String {
        switch orca.state {
        case .starting: return "Orca: starting"
        case .unavailable(let message): return "Orca: \(message)"
        case .running:
            let reachable = orca.hosts.filter(\.reachable)
            let total = { (state: HostSummary.State) in reachable.reduce(0) { $0 + $1[state] } }
            return "Orca: \(total(.needsYou)) needs you · \(total(.working)) working · \(total(.idle)) idle"
        }
    }

    private func usageText(_ provider: UsageProvider) -> String {
        switch usage.state(of: provider) {
        case .reading:
            "\(provider.name): reading…"
        case .running(let windows), .stale(let windows, _):
            "\(provider.name): " + windows.map { "\($0.label) \($0.percent.map { "\($0)%" } ?? "--")" }
                .joined(separator: " · ")
        case .unavailable(let message): "\(provider.name): \(message)"
        }
    }

    private func setLaunchAtLogin(_ enabled: Bool) {
        do {
            if enabled {
                try SMAppService.mainApp.register()
            } else {
                try SMAppService.mainApp.unregister()
            }
        } catch {
            NSLog("DialDeck: launch at login: \(error.localizedDescription)")
        }
        launchAtLogin = SMAppService.mainApp.status == .enabled
    }
}

/// The menu bar icon, with the number of agents waiting for the user when there are any, so a
/// glance at the menu bar says the same as the device's status bar.
///
/// It is the one view that exists from launch, so it also opens the settings window, once, when the
/// app starts without the setup done (SetupSteps).
struct MenuBarLabel: View {
    @ObservedObject var link: DeviceLink
    @ObservedObject var orca: OrcaBridge
    @Environment(\.openSettings) private var openSettings

    var body: some View {
        let needsYou = orca.hosts.filter(\.reachable).reduce(0) { $0 + $1[.needsYou] }
        Group {
            if needsYou > 0 {
                Image(systemName: "dial.medium.fill")
                Text("\(needsYou)")
            } else {
                Image(systemName: "dial.medium")
            }
        }
        .task { await openSetupGuideIfNeeded() }
    }

    private func openSetupGuideIfNeeded() async {
        guard !UserDefaults.standard.bool(forKey: SetupSteps.openedKey) else { return }
        // Give the link and Orca a moment: a set-up Mac connects within a few seconds.
        // A cancelled wait (the label went away) must not fall through to opening the window.
        guard (try? await Task.sleep(for: .seconds(8))) != nil, !SetupSteps(link: link, orca: orca).allDone else { return }
        UserDefaults.standard.set(true, forKey: SetupSteps.openedKey)
        NSApp.activate(ignoringOtherApps: true)
        openSettings()
    }
}
