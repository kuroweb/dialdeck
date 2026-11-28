import DialDeckKit
import SwiftUI

/// What the device's Agents screen shows: how many Orca agents each host has in each state, and the
/// plan usage of the enabled agents.
struct AgentsSettingsView: View {
    @ObservedObject var link: DeviceLink
    @ObservedObject var orca: OrcaBridge
    @ObservedObject var usage: UsageMonitor

    var body: some View {
        Form {
            SetupGuideSection(link: link, orca: orca)

            Section {
                switch orca.state {
                case .starting:
                    Text("Looking for Orca…")
                        .foregroundStyle(.secondary)
                case .running, .unavailable:
                    ForEach(orca.hosts) { host in
                        LabeledContent(host.name) {
                            if host.reachable {
                                Text(counts(host)).monospacedDigit()
                            } else {
                                Label("Not answering", systemImage: "exclamationmark.triangle")
                                    .foregroundStyle(.orange)
                            }
                        }
                    }
                }
                if case .unavailable(let message) = orca.state {
                    Label(message, systemImage: "exclamationmark.triangle")
                        .foregroundStyle(.orange)
                }
            } header: {
                Text("Agents")
            } footer: {
                Text("Orca agents in workspaces active in the last 7 days, on this Mac and every saved paired server. Needs you is blocked or waiting; idle is done, open at its prompt.")
                    .foregroundStyle(.secondary)
            }

            Section {
                ForEach(UsageProvider.allCases) { provider in
                    Toggle(provider.name, isOn: enabledBinding(provider))
                    if usage.isProviderEnabled(provider) {
                        status(of: provider)
                    }
                }
                if link.state == .ready, !link.usageSupported {
                    Label("The device did not offer usage. Remove DialDeck in System Settings → Bluetooth and pair it again.",
                          systemImage: "exclamationmark.triangle")
                        .foregroundStyle(.orange)
                }
            } header: {
                Text("Usage")
            } footer: {
                VStack(alignment: .leading, spacing: 6) {
                    Text("Each enabled agent gets a page on the device's Agents screen; turn the knob, swipe up or tap to reach it. Turn off agents that are not installed on this Mac. The Usage switches in the device's Settings use the same list when connected. Claude and Cursor are read every five minutes, Codex every minute from local session logs.")
                    if link.state == .ready, !link.usageSourcesSupported {
                        Label("Usage toggles on the device will not sync. Remove DialDeck in System Settings → Bluetooth and pair again.",
                              systemImage: "exclamationmark.triangle")
                            .foregroundStyle(.orange)
                    }
                }
                .foregroundStyle(.secondary)
            }
        }
        .formStyle(.grouped)
    }

    private func counts(_ host: HostSummary) -> String {
        "\(host[.needsYou]) needs you · \(host[.working]) working · \(host[.idle]) idle"
    }

    private func enabledBinding(_ provider: UsageProvider) -> Binding<Bool> {
        Binding(
            get: { usage.isProviderEnabled(provider) },
            set: { usage.setProviderEnabled(provider, enabled: $0) }
        )
    }

    @ViewBuilder
    private func status(of provider: UsageProvider) -> some View {
        switch usage.state(of: provider) {
        case .reading:
            Label("Reading usage…", systemImage: "ellipsis")
                .foregroundStyle(.secondary)
        case .running(let windows):
            rows(windows)
        case .stale(let windows, let message):
            rows(windows)
            Label("Showing the last values: \(message)", systemImage: "clock.arrow.circlepath")
                .foregroundStyle(.secondary)
        case .unavailable(let message):
            Label(message, systemImage: "exclamationmark.triangle")
                .foregroundStyle(.orange)
        }
    }

    private func rows(_ windows: [UsageWindow]) -> some View {
        ForEach(windows, id: \.label) { window in
            LabeledContent(window.label) {
                Text(text(for: window)).monospacedDigit()
            }
            .padding(.leading, 16)
        }
    }

    private func text(for window: UsageWindow) -> String {
        let percent = window.percent.map { "\($0)%" } ?? "--"
        guard let resetsAt = window.resetsAt else { return percent }
        return "\(percent) · resets in \(duration(until: resetsAt))"
    }

    /// "45m", "3h 20m", "57h" up to a week, then days: the same form as the device.
    private func duration(until date: Date) -> String {
        let minutes = max(0, Int(date.timeIntervalSinceNow / 60))
        if minutes < 60 { return "\(minutes)m" }
        if minutes < 10 * 60 { return "\(minutes / 60)h \(minutes % 60)m" }
        if minutes <= 7 * 24 * 60 { return "\(minutes / 60)h" }
        return "\(minutes / 1440)d"
    }
}
