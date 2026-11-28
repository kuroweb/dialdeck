import Foundation

/// How many Orca agents one host has in each state. Mirrors summary_host_t in
/// firmware/main/summary.h.
public struct HostSummary: Equatable, Identifiable, Sendable {
    /// Wire order of the counts; what needs the user comes first.
    public enum State: Int, CaseIterable, Sendable {
        case needsYou, working, idle

        /// Orca's agent states are working, blocked (a permission or trust prompt), waiting (a
        /// question for the user) and done (AGENT_STATUS_STATES in Orca). `orca worktree ps` prints
        /// done as idle: the agent is open at its prompt. Any other value is not counted, rather
        /// than guessed into a state a newer Orca may not mean.
        init?(orcaState value: String?) {
            switch value {
            case "blocked", "waiting": self = .needsYou
            case "working": self = .working
            case "done": self = .idle
            default: return nil
            }
        }
    }

    /// "local" for this Mac, else the Orca environment id. Names can repeat; ids do not.
    public var id: String
    public var name: String
    public var reachable: Bool
    public var counts: [State: Int]

    public init(id: String, name: String, reachable: Bool, counts: [State: Int] = [:]) {
        self.id = id
        self.name = name
        self.reachable = reachable
        self.counts = counts
    }

    public subscript(state: State) -> Int { counts[state, default: 0] }

    /// Count one host's agents by state from the result of `orca worktree ps --json`, as its text
    /// output lists them: the agents of each workspace, not their `children`. On this Mac, `--since`
    /// also lists the paired servers' workspaces (`hostId` "runtime:<id>"); those are skipped, since
    /// each server is read on its own, where its rows are "local".
    static func counts(fromWorktreePS result: [String: Any]) -> [State: Int] {
        var counts: [State: Int] = [:]
        for worktree in result["worktrees"] as? [[String: Any]] ?? [] {
            guard !((worktree["hostId"] as? String)?.hasPrefix("runtime:") ?? false) else { continue }
            for agent in worktree["agents"] as? [[String: Any]] ?? [] {
                if let state = State(orcaState: agent["state"] as? String) {
                    counts[state, default: 0] += 1
                }
            }
        }
        return counts
    }
}

/// Encoding of the summary for the device (see docs/config-protocol.md).
public enum SummaryFeed {
    public static let maxHosts = 4
    /// The device treats values older than 150 seconds as gone, so unchanged values are written
    /// again this often (protocol 9). Usage uses the same interval.
    public static let resendInterval: TimeInterval = 50
    static let nameLength = 32   // including the device's NUL terminator

    /// [host count] then per host [flags][needs you][working][idle][name len][name]. Flags bit0 is
    /// set when the host answered. Names are cut on character boundaries.
    public static func encode(_ hosts: [HostSummary]) -> Data {
        let shown = hosts.prefix(maxHosts)
        var data = Data([UInt8(shown.count)])
        for host in shown {
            data.append(host.reachable ? 1 : 0)
            for state in HostSummary.State.allCases {
                data.append(UInt8(min(host[state], 255)))
            }
            var name = Data()
            for character in host.name {
                let encoded = Data(String(character).utf8)
                if name.count + encoded.count > nameLength - 1 { break }
                name.append(encoded)
            }
            data.append(UInt8(name.count))
            data.append(name)
        }
        return data
    }
}
