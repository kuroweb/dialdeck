import AppKit
import DialDeckKit
import SwiftUI

/// What has to be in place before the device shows anything: Bluetooth allowed, the device paired
/// and connected, Orca answering. Each step is read from the live state, so the guide follows along.
struct SetupSteps {
    let bluetooth: Bool
    let device: Bool
    let orca: Bool

    @MainActor
    init(link: DeviceLink, orca: OrcaBridge) {
        bluetooth = link.state != .bluetoothOff && link.state != .bluetoothDenied
        device = link.state == .ready
        self.orca = orca.state == .running
    }

    var allDone: Bool { bluetooth && device && orca }

    /// The settings window opens by itself once, when the app starts without these in place.
    static let openedKey = "setupGuideOpened"
}

/// The first section of the settings window until every step is done.
struct SetupGuideSection: View {
    @ObservedObject var link: DeviceLink
    @ObservedObject var orca: OrcaBridge

    var body: some View {
        let steps = SetupSteps(link: link, orca: orca)
        if !steps.allDone {
            Section {
                step(1, "Allow Bluetooth", done: steps.bluetooth,
                     detail: link.state == .bluetoothOff
                         ? "Turn Bluetooth on."
                         : "Allow DialDeck in System Settings → Privacy & Security → Bluetooth.",
                     action: ("Open Privacy Settings",
                              "x-apple.systempreferences:com.apple.preference.security?Privacy_Bluetooth"))
                step(2, "Pair the device", done: steps.device, detail: deviceDetail,
                     action: ("Open Bluetooth Settings", "x-apple.systempreferences:com.apple.BluetoothSettings"))
                step(3, "Start Orca", done: steps.orca, detail: orcaDetail, action: nil)
            } header: {
                Text("Get Started")
            } footer: {
                Text("This section goes away once every step is done.")
                    .foregroundStyle(.secondary)
            }
        }
    }

    private var deviceDetail: String {
        if case .failed(let message) = link.state { return message }
        return "A new device waits to pair as host 1; for another host, long-press it in the device's Settings → Bluetooth. Then connect DialDeck in System Settings → Bluetooth."
    }

    private var orcaDetail: String {
        if case .unavailable(let message) = orca.state { return message }
        return "The device counts the agents of this Mac's Orca and its saved paired servers."
    }

    private func step(_ number: Int, _ title: String, done: Bool, detail: String,
                      action: (label: String, url: String)?) -> some View {
        HStack(alignment: .firstTextBaseline, spacing: 10) {
            Image(systemName: done ? "checkmark.circle.fill" : "\(number).circle")
                .foregroundStyle(done ? .green : .secondary)
            VStack(alignment: .leading, spacing: 4) {
                Text(title)
                if !done {
                    Text(detail)
                        .font(.callout)
                        .foregroundStyle(.secondary)
                        .fixedSize(horizontal: false, vertical: true)
                    if let action, let url = URL(string: action.url) {
                        Button(action.label) { NSWorkspace.shared.open(url) }
                            .controlSize(.small)
                    }
                }
            }
            Spacer()
        }
    }
}
