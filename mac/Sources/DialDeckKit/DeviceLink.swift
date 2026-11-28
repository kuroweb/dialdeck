import CoreBluetooth
import Foundation

/// Connection to the DialDeck config GATT service (see docs/config-protocol.md).
///
/// macOS itself keeps the device connected as a keyboard and mouse, so the link does not scan:
/// it picks up the already connected peripheral and opens its own channel on the same connection.
@MainActor
public final class DeviceLink: NSObject, ObservableObject {
    public enum State: Equatable {
        case bluetoothOff
        case bluetoothDenied   // the user has not allowed DialDeck to use Bluetooth
        case searching   // the device is not connected to this Mac
        case connecting
        case ready
        case failed(String)
    }

    public static let serviceUUID = CBUUID(string: "98D3462C-2EB8-4022-BA87-4F253E72A24B")
    static let infoUUID = CBUUID(string: "98D3462D-2EB8-4022-BA87-4F253E72A24B")
    static let deckUUID = CBUUID(string: "98D3462E-2EB8-4022-BA87-4F253E72A24B")
    static let settingsUUID = CBUUID(string: "98D3462F-2EB8-4022-BA87-4F253E72A24B")
    static let summaryUUID = CBUUID(string: "98D34630-2EB8-4022-BA87-4F253E72A24B")
    static let usageUUID = CBUUID(string: "98D34632-2EB8-4022-BA87-4F253E72A24B")
    static let usageSourcesUUID = CBUUID(string: "98D34633-2EB8-4022-BA87-4F253E72A24B")
    static let hidServiceUUID = CBUUID(string: "1812")
    static let supportedProtocol: UInt8 = 9
    /// After a failure the link is dropped and found again after this long, so a device that was
    /// busy, restarted or got new firmware comes back without restarting the app.
    static let failureRetry: TimeInterval = 10

    @Published public private(set) var state: State = .searching
    @Published public private(set) var slots: [DeckSlot] = []
    @Published public private(set) var settings: DeviceSettings?
    /// False when macOS still has the device's services as they were before usage was added.
    @Published public private(set) var usageSupported = false
    /// Why the device refused the last change from the editor; nil after one it accepted.
    @Published public private(set) var writeError: String?
    /// False when the usage_sources characteristic is missing (re-pair in System Settings → Bluetooth).
    @Published public private(set) var usageSourcesSupported = false

    /// Called when the device refuses the agent summary.
    public var onSummaryWriteFailed: (() -> Void)?
    /// Called when the device changes which usage sources are enabled (protocol 5).
    public var onUsageSourcesMask: ((UInt8) -> Void)?

    private var central: CBCentralManager!
    private var peripheral: CBPeripheral?
    private var deckCharacteristic: CBCharacteristic?
    private var settingsCharacteristic: CBCharacteristic?
    private var summaryCharacteristic: CBCharacteristic?
    private var usageCharacteristic: CBCharacteristic? {
        didSet { usageSupported = usageCharacteristic != nil }
    }
    private var usageSourcesCharacteristic: CBCharacteristic? {
        didSet { usageSourcesSupported = usageSourcesCharacteristic != nil }
    }
    private var pendingSettings: DeviceSettings?
    private var retryTimer: Timer?
    /// Set while the link is dropped after a failure, so the disconnect keeps the failure shown.
    private var recovering = false
    private var pendingWrites: [(Int, DeckSlot)] = []

    public override init() {
        super.init()
        central = CBCentralManager(delegate: self, queue: .main)
    }

    /// Read every assignment and the settings again.
    public func reload() {
        guard let peripheral, let deckCharacteristic, let settingsCharacteristic else { return }
        peripheral.readValue(for: deckCharacteristic)
        peripheral.readValue(for: settingsCharacteristic)
    }

    /// Replace the settings. The device applies and saves them right away.
    public func write(_ newSettings: DeviceSettings) {
        guard let peripheral, let settingsCharacteristic else { return }
        pendingSettings = newSettings
        peripheral.writeValue(newSettings.wire, for: settingsCharacteristic, type: .withResponse)
    }

    /// Replace the Orca agent summary shown on the device's Agents screen.
    public func writeSummary(_ data: Data) {
        guard let peripheral, let summaryCharacteristic else { return }
        peripheral.writeValue(data, for: summaryCharacteristic, type: .withResponse)
    }

    /// Replace the plan usage shown on the device's Agents screen. A value over one packet is sent
    /// as a long write, which CoreBluetooth does on its own.
    public func writeUsage(_ data: Data) {
        guard let peripheral, let usageCharacteristic else { return }
        peripheral.writeValue(data, for: usageCharacteristic, type: .withResponse)
    }

    /// Which agents' usage the device shows (protocol 5).
    public func writeUsageSources(_ mask: UInt8) {
        guard let peripheral, let usageSourcesCharacteristic else { return }
        peripheral.writeValue(Data([mask & 0x07]), for: usageSourcesCharacteristic, type: .withResponse)
    }

    /// Write one assignment. The device saves it and redraws the button.
    public func write(_ slot: DeckSlot, at index: Int) {
        guard let peripheral, let deckCharacteristic else { return }
        var data = Data([UInt8(index)])
        data.append(slot.wire)
        pendingWrites.append((index, slot))
        peripheral.writeValue(data, for: deckCharacteristic, type: .withResponse)
    }

    private func findDevice() {
        guard central.state == .poweredOn else { return }
        recovering = false
        let connected = central.retrieveConnectedPeripherals(withServices: [Self.serviceUUID, Self.hidServiceUUID])
        guard let device = connected.first(where: { $0.name == "DialDeck" }) else {
            state = .searching
            scheduleRetry()
            return
        }
        retryTimer?.invalidate()
        peripheral = device
        device.delegate = self
        state = .connecting
        central.connect(device)
    }

    private func scheduleRetry(after delay: TimeInterval = 2) {
        retryTimer?.invalidate()
        retryTimer = Timer.scheduledTimer(withTimeInterval: delay, repeats: false) { [weak self] _ in
            Task { @MainActor in self?.findDevice() }
        }
    }

    /// Show the failure, drop this app's channel (macOS keeps the keyboard and mouse connected) and
    /// try again later.
    private func fail(_ message: String) {
        let failed = peripheral
        reset(.failed(message))
        if let failed {
            recovering = true
            central.cancelPeripheralConnection(failed)
        }
        scheduleRetry(after: Self.failureRetry)
    }

    private func reset(_ newState: State) {
        peripheral = nil
        deckCharacteristic = nil
        settingsCharacteristic = nil
        summaryCharacteristic = nil
        usageCharacteristic = nil
        usageSourcesCharacteristic = nil
        usageSourcesSupported = false
        pendingWrites.removeAll()
        pendingSettings = nil
        writeError = nil
        state = newState
    }
}

extension DeviceLink: CBCentralManagerDelegate {
    public nonisolated func centralManagerDidUpdateState(_ central: CBCentralManager) {
        MainActor.assumeIsolated {
            switch central.state {
            case .poweredOn: findDevice()
            case .unauthorized: reset(.bluetoothDenied)
            default: reset(.bluetoothOff)
            }
        }
    }

    public nonisolated func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        MainActor.assumeIsolated {
            peripheral.discoverServices([Self.serviceUUID])
        }
    }

    public nonisolated func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        MainActor.assumeIsolated {
            fail(error?.localizedDescription ?? "Connection failed")
        }
    }

    public nonisolated func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        MainActor.assumeIsolated {
            if recovering {
                // Our own cancel after a failure; the retry is already scheduled.
                recovering = false
                return
            }
            reset(.searching)
            scheduleRetry()
        }
    }
}

extension DeviceLink: CBPeripheralDelegate {
    public nonisolated func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        MainActor.assumeIsolated {
            guard let service = peripheral.services?.first(where: { $0.uuid == Self.serviceUUID }) else {
                fail("The device has no config service. Update its firmware.")
                return
            }
            // Discover every characteristic so a bonded Mac sees new ones without re-pairing.
            peripheral.discoverCharacteristics(nil, for: service)
        }
    }

    public nonisolated func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        MainActor.assumeIsolated {
            let characteristics = service.characteristics ?? []
            guard let info = characteristics.first(where: { $0.uuid == Self.infoUUID }),
                  let deck = characteristics.first(where: { $0.uuid == Self.deckUUID }),
                  let settings = characteristics.first(where: { $0.uuid == Self.settingsUUID }),
                  let summary = characteristics.first(where: { $0.uuid == Self.summaryUUID }) else {
                fail("The config service is incomplete. Update the firmware.")
                return
            }
            deckCharacteristic = deck
            settingsCharacteristic = settings
            summaryCharacteristic = summary
            // Optional: macOS may keep the service as it was before usage was added until the
            // device is paired again.
            usageCharacteristic = characteristics.first(where: { $0.uuid == Self.usageUUID })
            usageSourcesCharacteristic = characteristics.first(where: { $0.uuid == Self.usageSourcesUUID })
            if let usageSources = usageSourcesCharacteristic {
                peripheral.setNotifyValue(true, for: usageSources)
            }
            peripheral.readValue(for: info)
        }
    }

    public nonisolated func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        MainActor.assumeIsolated {
            if let error {
                fail(error.localizedDescription)
                return
            }
            let value = characteristic.value ?? Data()
            switch characteristic.uuid {
            case Self.infoUUID:
                guard value.first == Self.supportedProtocol else {
                    let version = value.first.map(String.init) ?? "?"
                    fail("The firmware speaks protocol \(version), this app \(Self.supportedProtocol). Update "
                         + ((value.first ?? 0) > Self.supportedProtocol ? "the app." : "the firmware."))
                    return
                }
                reload()
                if let usageSources = usageSourcesCharacteristic {
                    peripheral.readValue(for: usageSources)
                }
            case Self.deckUUID:
                slots = stride(from: 0, to: value.count - DeckSlot.wireSize + 1, by: DeckSlot.wireSize).compactMap {
                    DeckSlot(wire: value.subdata(in: $0..<$0 + DeckSlot.wireSize))
                }
                state = .ready
            case Self.settingsUUID:
                settings = DeviceSettings(wire: value)
            case Self.usageSourcesUUID:
                onUsageSourcesMask?(value.first ?? 0)
            default:
                break
            }
        }
    }

    public nonisolated func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        MainActor.assumeIsolated {
            if characteristic.uuid == Self.summaryUUID || characteristic.uuid == Self.usageUUID
                || characteristic.uuid == Self.usageSourcesUUID {
                // A refused value is replaced by the next one; it must not break the editor.
                if let error {
                    NSLog("DialDeck: \(characteristic.uuid) write failed: \(error.localizedDescription)")
                    if characteristic.uuid == Self.summaryUUID { onSummaryWriteFailed?() }
                }
                return
            }
            // A refused change leaves the link fine: say why, and read back what the device kept.
            writeError = error.map { "The device refused the change: \($0.localizedDescription)" }
            if error != nil {
                reload()
            }
            if characteristic.uuid == Self.settingsUUID {
                if error == nil, let pendingSettings {
                    settings = pendingSettings
                }
                pendingSettings = nil
                return
            }
            guard !pendingWrites.isEmpty else { return }
            let (index, slot) = pendingWrites.removeFirst()
            if error == nil, index < slots.count {
                slots[index] = slot
            }
        }
    }
}
