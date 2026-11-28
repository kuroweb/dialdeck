import Foundation

/// Time left until a usage window resets, in Orca's form: "12m", "5h 12m", "5h", "3d 4h", "3d",
/// and "now" once it has passed. Whole units, rounded down. The device shows the same form from
/// the minutes in the usage write (firmware/main/countdown.c).
public enum ResetCountdown {
    public static func text(until date: Date, now: Date = Date()) -> String {
        let seconds = date.timeIntervalSince(now)
        if seconds <= 0 { return "now" }
        let minutes = Int(seconds / 60)
        let hours = minutes / 60
        if minutes < 60 { return "\(minutes)m" }
        if hours < 24 { return minutes % 60 > 0 ? "\(hours)h \(minutes % 60)m" : "\(hours)h" }
        return hours % 24 > 0 ? "\(hours / 24)d \(hours % 24)h" : "\(hours / 24)d"
    }
}
