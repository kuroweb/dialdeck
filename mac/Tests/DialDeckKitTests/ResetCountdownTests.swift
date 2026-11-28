import XCTest
@testable import DialDeckKit

/// Orca's reset countdown (the status bar's usage bars), which the device matches.
final class ResetCountdownTests: XCTestCase {
    private let now = Date(timeIntervalSince1970: 1_000_000)

    private func text(_ seconds: TimeInterval) -> String {
        ResetCountdown.text(until: now.addingTimeInterval(seconds), now: now)
    }

    func testPassedIsNow() {
        XCTAssertEqual(text(-60), "now")
        XCTAssertEqual(text(0), "now")
    }

    func testMinutesUnderAnHour() {
        XCTAssertEqual(text(30), "0m")
        XCTAssertEqual(text(12 * 60 + 59), "12m")
        XCTAssertEqual(text(59 * 60), "59m")
    }

    func testHoursAndMinutesUnderADay() {
        XCTAssertEqual(text(3600), "1h")
        XCTAssertEqual(text(5 * 3600 + 12 * 60), "5h 12m")
        XCTAssertEqual(text(24 * 3600 - 1), "23h 59m")
    }

    func testDaysAndHours() {
        XCTAssertEqual(text(86400), "1d")
        XCTAssertEqual(text(86400 + 59 * 60), "1d")
        XCTAssertEqual(text(3 * 86400 + 4 * 3600 + 30 * 60), "3d 4h")
        XCTAssertEqual(text(7 * 86400), "7d")
    }
}
