import Foundation

/// What the device asks the Mac to do with an agent. Mirrors agent_action_t in
/// firmware/main/agents.h.
public enum AgentAction: UInt8, Sendable {
    case focus = 1
    case enter
    case esc
    case up
    case down

}

/// One agent as the device shows it. Mirrors agent_t in firmware/main/agents.h.
public struct AgentSummary: Equatable, Sendable {
    /// Wire values; also the display order, so what needs a reply comes first.
    public enum Status: UInt8, Sendable {
        case blocked = 0, done, working, idle, unknown

        /// Orca's agent states are working, blocked (a permission or trust prompt), waiting (a
        /// question for the user) and done. A done agent stays listed until it is closed, so only
        /// one whose workspace the user has not looked at since counts as done; the rest are idle.
        init(orcaState value: String?, unread: Bool) {
            switch value {
            case "blocked", "waiting": self = .blocked
            case "working": self = .working
            case "done": self = unread ? .done : .idle
            default: self = .unknown
            }
        }
    }

    public var status: Status
    public var id: String       // short opaque ID that maps back to an Orca terminal
    public var title: String
    public var detail: String   // what a blocked agent is asking

    public init(status: Status, id: String, title: String, detail: String = "") {
        self.status = status
        self.id = id
        self.title = title
        self.detail = detail
    }
}

/// Encoding of the agent list for the device (see docs/config-protocol.md).
public enum AgentFeed {
    public static let maxAgents = 32
    public static let pageSize = 8
    public static let maxBytes = 512
    // Byte limits including the device's NUL terminator.
    static let idLength = 24
    static let titleLength = 96
    static let detailLength = 160

    /// One write per page of eight: [page][page count][count] then per agent
    /// [status][id len][id][title len][title][detail len][detail]. Titles and details are cut on
    /// character boundaries to fit the device and one 512-byte write: details first, then titles.
    /// The last step always fits, since eight agents with 23-byte IDs and 32-byte titles do.
    public static func encode(_ agents: [AgentSummary]) -> [Data] {
        let shown = Array(agents.prefix(maxAgents))
        let pages = max(1, (shown.count + pageSize - 1) / pageSize)
        return (0..<pages).map { page in
            let agents = shown.dropFirst(page * pageSize).prefix(pageSize)
            // Details matter only for blocked agents, and are the first thing to shorten.
            let limits = [(titleLength - 1, detailLength - 1), (titleLength - 1, 80), (titleLength - 1, 0),
                          (64, 0), (48, 0), (32, 0)]
            var data = Data()
            for (titleLimit, detailLimit) in limits {
                data = Data([UInt8(page), UInt8(pages), UInt8(agents.count)])
                for agent in agents {
                    data.append(agent.status.rawValue)
                    append(agent.id, limit: idLength - 1, to: &data)
                    append(agent.title, limit: titleLimit, to: &data)
                    append(agent.detail, limit: detailLimit, to: &data)
                }
                if data.count <= maxBytes {
                    break
                }
            }
            return data
        }
    }

    private static func append(_ text: String, limit: Int, to data: inout Data) {
        var bytes = Data()
        for character in text {
            let encoded = Data(String(character).utf8)
            if bytes.count + encoded.count > limit { break }
            bytes.append(encoded)
        }
        data.append(UInt8(bytes.count))
        data.append(bytes)
    }
}
