import XCTest
@testable import DialDeckKit

/// The byte layouts in docs/config-protocol.md, as the firmware parses them.
final class WireFormatTests: XCTestCase {
    func testSummaryEncodesHostsInOrder() {
        let hosts = [
            HostSummary(id: "local", name: "This Mac", reachable: true, counts: [.needsYou: 1, .working: 2, .idle: 3]),
            HostSummary(id: "server", name: "Server", reachable: false),
        ]
        var expected = Data([2, 1, 1, 2, 3, 8])
        expected.append(contentsOf: "This Mac".utf8)
        expected.append(contentsOf: [0, 0, 0, 0, 6])
        expected.append(contentsOf: "Server".utf8)
        XCTAssertEqual(SummaryFeed.encode(hosts), expected)
    }

    func testSummaryCapsHostsCountsAndNames() {
        let long = String(repeating: "あ", count: 20)   // 60 bytes
        let hosts = (0..<6).map { HostSummary(id: "\($0)", name: long, reachable: true, counts: [.working: 300]) }
        let data = SummaryFeed.encode(hosts)
        XCTAssertEqual(data[0], UInt8(SummaryFeed.maxHosts))
        XCTAssertEqual(data[2], 0)
        XCTAssertEqual(data[3], 255)
        // 31 bytes at most, and never half a character: ten 3-byte characters.
        XCTAssertEqual(data[5], 30)
        XCTAssertNotNil(String(data: data[6..<36], encoding: .utf8))
    }

    func testOrcaStates() {
        XCTAssertEqual(HostSummary.State(orcaState: "blocked"), .needsYou)
        XCTAssertEqual(HostSummary.State(orcaState: "waiting"), .needsYou)
        XCTAssertEqual(HostSummary.State(orcaState: "working"), .working)
        XCTAssertEqual(HostSummary.State(orcaState: "done"), .idle)
        XCTAssertNil(HostSummary.State(orcaState: "exited"))
        XCTAssertNil(HostSummary.State(orcaState: nil))
    }

    /// A `worktree ps --json` result shaped like Orca's, with every state Orca defines
    /// (AGENT_STATUS_STATES: working, blocked, waiting, done) and some it does not.
    func testWorktreePSCounts() throws {
        let json = """
        {"worktrees": [
          {"hostId": "local", "agents": [
            {"state": "blocked"}, {"state": "waiting"}, {"state": "waiting"},
            {"state": "working", "children": [{"state": "blocked"}, {"state": "working"}]},
            {"state": "done"}, {"state": "done"}, {"state": "done"}
          ]},
          {"agents": [{"state": "working"}, {"state": "exited"}, {"state": "idle"}, {}]},
          {"hostId": "local", "agents": []},
          {"hostId": "local"},
          {"hostId": "runtime:5e2c", "agents": [{"state": "blocked"}, {"state": "working"}]}
        ], "truncated": false}
        """
        let result = try XCTUnwrap(JSONSerialization.jsonObject(with: Data(json.utf8)) as? [String: Any])
        let counts = HostSummary.counts(fromWorktreePS: result)
        XCTAssertEqual(counts[.needsYou], 3)
        XCTAssertEqual(counts[.working], 2)
        // "idle" is only how the text output words done; as a state it is unknown, like "exited".
        XCTAssertEqual(counts[.idle], 3)
        XCTAssertTrue(HostSummary.counts(fromWorktreePS: [:]).isEmpty)
    }

    func testUsageEncodesWindows() {
        let now = Date(timeIntervalSince1970: 1_000_000)
        let windows = [
            UsageWindow(label: "5h", percent: 42, resetsAt: now.addingTimeInterval(90 * 60)),
            UsageWindow(label: "7d", percent: nil, resetsAt: nil),
        ]
        var expected = Data([1, 6])
        expected.append(contentsOf: "Claude".utf8)
        expected.append(2)
        expected.append(2)
        expected.append(contentsOf: "5h".utf8)
        expected.append(contentsOf: [42, 90, 0])
        expected.append(2)
        expected.append(contentsOf: "7d".utf8)
        expected.append(contentsOf: [0xFF, 0xFF, 0xFF])
        XCTAssertEqual(UsageMonitor.encode([(.claude, windows)], now: now), expected)
    }

    func testUsageClampsPercentAndPastResets() {
        let now = Date()
        let window = UsageWindow(label: "Month", percent: 130, resetsAt: now.addingTimeInterval(-60))
        let data = UsageMonitor.encode([(.cursor, [window, window, window])], now: now)
        // Name, then two windows at most.
        XCTAssertEqual(data[8], 2)
        XCTAssertEqual(Array(data[15...17]), [100, 0, 0])
    }

    func testUsageSourceMask() {
        XCTAssertEqual(UsageProvider.mask(from: [.claude, .cursor]), 0b101)
        XCTAssertEqual(UsageProvider.enabledProviders(from: 0xFF), Set(UsageProvider.allCases))
    }

    func testSettingsRoundTrip() throws {
        var wire = Data()
        for value: Int32 in [75, 10, 500, 2, 1, 80] {
            withUnsafeBytes(of: value.littleEndian) { wire.append(contentsOf: $0) }
        }
        let settings = try XCTUnwrap(DeviceSettings(wire: wire))
        XCTAssertEqual(settings.scrollStep, 2)
        XCTAssertTrue(settings.scrollReverse)
        XCTAssertEqual(settings.brightness, 80)
        XCTAssertEqual(settings.wire, wire)
        XCTAssertNil(DeviceSettings(wire: wire.prefix(20)))
    }

    func testDeckSlotRoundTripAndLabelCut() throws {
        let slot = DeckSlot(modifiers: HIDModifier.command, key: 0x06, consumer: 0x00E9, label: "Copy")
        XCTAssertEqual(slot.wire.count, DeckSlot.wireSize)
        XCTAssertEqual(DeckSlot(wire: slot.wire), slot)

        // 15 bytes fit; a 3-byte character that would cross that is left out whole.
        let cut = DeckSlot(label: "abcdefghijklm" + "あ").wire
        XCTAssertEqual(Array(cut[4..<DeckSlot.wireSize]), Array("abcdefghijklm".utf8) + [0, 0, 0])
        XCTAssertEqual(try XCTUnwrap(DeckSlot(wire: cut)).label, "abcdefghijklm")
    }
}
