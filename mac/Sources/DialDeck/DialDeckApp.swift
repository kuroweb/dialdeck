import DialDeckKit
import SwiftUI

/// Lives in the menu bar so the Orca agent summary and usage keep reaching the device with no window open. The
/// editor is the settings window, opened from the menu.
@main
struct DialDeckApp: App {
    @StateObject private var link: DeviceLink
    @StateObject private var orca: OrcaBridge
    @StateObject private var usage: UsageMonitor

    init() {
        let link = DeviceLink()
        let orca = OrcaBridge(link: link)
        orca.start()
        let usage = UsageMonitor(link: link)
        usage.start()
        _link = StateObject(wrappedValue: link)
        _orca = StateObject(wrappedValue: orca)
        _usage = StateObject(wrappedValue: usage)
    }

    var body: some Scene {
        MenuBarExtra {
            MenuContent(link: link, orca: orca, usage: usage)
        } label: {
            MenuBarLabel(link: link, orca: orca)
        }
        Settings {
            RootView(link: link, orca: orca, usage: usage)
        }
    }
}
