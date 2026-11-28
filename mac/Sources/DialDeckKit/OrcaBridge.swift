import AppKit
import Darwin
import Foundation

/// Keeps the device's agent list in step with Orca sessions on this Mac and on every saved paired
/// server, and carries out what the device asks. Orca is queried through its JSON CLI, one host at a
/// time, so a slow or unreachable server never holds up the others.
@MainActor
public final class OrcaBridge: ObservableObject {
    public enum State: Equatable {
        case starting
        case running(agents: Int)
        case unavailable(String)
    }

    /// This Mac's Orca. Paired servers that fail are reported in `unreachableServers`.
    @Published public private(set) var state: State = .starting
    /// Names of paired servers whose agents could not be read on their last poll.
    @Published public private(set) var unreachableServers: [String] = []

    nonisolated static let orcaBundleID = "com.stablyai.orca"
    private nonisolated static let localKey = "local"

    /// Where an agent lives in Orca. `environment` is nil for this Mac, else a paired server id.
    struct Target: Sendable {
        var environment: String?
        var handle: String?       // terminal handle; chats have none
        var worktreeID: String
        var tabID: String?
        var leafID: String?
    }

    /// One agent as read from a host, before it gets its device ID.
    struct Fetched: Sendable {
        var key: String           // host key and paneKey, stable across polls
        var status: AgentSummary.Status
        var title: String
        var detail: String
        var stateStartedAt: Int?
        var target: Target
    }

    private struct Host {
        var name: String
        var polling = false
        var agents: [Fetched] = []
        var failure: String?
        var loaded = false
    }

    private let link: DeviceLink
    private var timer: Timer?
    private var lastSent: [Data]?
    private var linkReady = false
    private var listingServers = false
    private var hosts: [String: Host] = [localKey: Host(name: "This Mac")]
    private var idsByKey: [String: String] = [:]
    private var targetsByID: [String: Target] = [:]

    public init(link: DeviceLink) {
        self.link = link
        link.onAgentAction = { [weak self] action, id in self?.perform(action, on: id) }
        // A refused page leaves the device on its old list; send the whole list again next poll.
        link.onAgentsWriteFailed = { [weak self] in self?.lastSent = nil }
    }

    public func start() {
        timer?.invalidate()
        timer = Timer.scheduledTimer(withTimeInterval: 5, repeats: true) { [weak self] _ in
            Task { @MainActor in self?.poll() }
        }
        poll()
    }

    private func poll() {
        // Resend after the device reconnects: it forgets the list when it restarts.
        let ready = link.state == .ready
        if ready && !linkReady {
            lastSent = nil
        }
        linkReady = ready
        pollHost(Self.localKey)
        listServers()
    }

    /// Saved paired servers come and go with Orca's settings, so list them on every poll.
    private func listServers() {
        guard !listingServers else { return }
        listingServers = true
        Task.detached {
            let servers = (try? Self.fetchServers()) ?? []
            await MainActor.run {
                self.listingServers = false
                let ids = Set(servers.map(\.id))
                for key in self.hosts.keys where key != Self.localKey && !ids.contains(key) {
                    self.hosts[key] = nil
                }
                for server in servers {
                    if self.hosts[server.id] == nil {
                        self.hosts[server.id] = Host(name: server.name)
                    } else {
                        self.hosts[server.id]?.name = server.name
                    }
                    self.pollHost(server.id)
                }
                self.publish()
            }
        }
    }

    private func pollHost(_ key: String) {
        guard let host = hosts[key], !host.polling else { return }
        hosts[key]?.polling = true
        let environment = key == Self.localKey ? nil : key
        let oldDetails = host.agents
        Task.detached {
            let result = Result { try Self.fetchAgents(environment: environment, previous: oldDetails) }
            await MainActor.run {
                guard self.hosts[key] != nil else { return }
                self.hosts[key]?.polling = false
                self.hosts[key]?.loaded = true
                switch result {
                case .success(let agents):
                    self.hosts[key]?.agents = agents
                    self.hosts[key]?.failure = nil
                case .failure(let error):
                    self.hosts[key]?.agents = []
                    self.hosts[key]?.failure = error.localizedDescription
                }
                self.publish()
            }
        }
    }

    /// Merge every host's agents, give each a short device ID, and send the list if it changed.
    private func publish() {
        var agents: [AgentSummary] = []
        var ids: [String: String] = [:]
        var targets: [String: Target] = [:]
        for (key, host) in hosts {
            for item in host.agents {
                let id = idsByKey[item.key] ?? Self.opaqueID(avoiding: Set(ids.values).union(idsByKey.values))
                ids[item.key] = id
                targets[id] = item.target
                // The ring shows only the start of a title, so the server goes in the detail view.
                var detail = item.detail
                if key != Self.localKey {
                    detail = detail.isEmpty ? host.name : "\(host.name)\n\(detail)"
                }
                agents.append(AgentSummary(status: item.status, id: id, title: item.title, detail: detail))
            }
        }
        idsByKey = ids
        targetsByID = targets
        agents.sort {
            $0.status.rawValue != $1.status.rawValue ? $0.status.rawValue < $1.status.rawValue
                : $0.title.localizedStandardCompare($1.title) == .orderedAscending
        }

        let local = hosts[Self.localKey]
        if let failure = local?.failure {
            state = .unavailable(failure)
        } else if local?.loaded == true {
            state = .running(agents: agents.count)
        }
        unreachableServers = hosts.filter { $0.key != Self.localKey && $0.value.failure != nil }
            .map(\.value.name)
            .sorted()
        send(agents)
    }

    private func send(_ agents: [AgentSummary]) {
        guard link.state == .ready else { return }
        let pages = AgentFeed.encode(agents)
        if pages != lastSent {
            lastSent = pages
            link.writeAgents(pages)
        }
    }

    /// Focus reveals the agent's tab in Orca, on whichever host it runs; key actions are sent as
    /// terminal input, which chats do not take.
    private func perform(_ action: AgentAction, on id: String) {
        guard let target = targetsByID[id] else {
            NSLog("DialDeck: the device asked for agent \(id), which is no longer listed")
            return
        }
        let scope = target.environment.map { ["--environment", $0] } ?? []
        Task.detached {
            do {
                switch action {
                case .focus:
                    if !Self.reveal(target), let handle = target.handle {
                        _ = try Self.runCLI(["terminal", "switch", "--terminal", handle, "--json"] + scope)
                    }
                    await MainActor.run { Self.activateOrca() }
                case .enter:
                    guard let handle = target.handle else { return }
                    _ = try Self.runCLI(["terminal", "send", "--terminal", handle, "--enter", "--json"] + scope)
                case .esc, .up, .down:
                    guard let handle = target.handle else { return }
                    let key = switch action {
                    case .esc: "\u{1b}"
                    case .up: "\u{1b}[A"
                    case .down: "\u{1b}[B"
                    default: ""
                    }
                    _ = try Self.runCLI(["terminal", "send", "--terminal", handle, "--text", key, "--json"] + scope)
                }
            } catch {
                NSLog("DialDeck: Orca action \(action) failed: \(error.localizedDescription)")
            }
        }
    }

    private static func activateOrca() {
        NSRunningApplication.runningApplications(withBundleIdentifier: orcaBundleID).first?.activate()
    }

    private nonisolated static func fetchServers() throws -> [(id: String, name: String)] {
        let result = try runCLI(["environment", "list", "--json"])
        let environments = result["environments"] as? [[String: Any]] ?? []
        return environments.compactMap { entry in
            guard let id = entry["id"] as? String else { return nil }
            return (id, entry["name"] as? String ?? "Server")
        }
    }

    /// Read one host's agents. Rows a host reports for another runtime are skipped: each paired
    /// server is read on its own, where its own rows are `local`.
    private nonisolated static func fetchAgents(environment: String?, previous: [Fetched]) throws -> [Fetched] {
        let scope = environment.map { ["--environment", $0] } ?? []
        let ps = try runCLI(["worktree", "ps", "--json"] + scope)
        let terminalList = try runCLI(["terminal", "list", "--json"] + scope)
        let worktrees = ps["worktrees"] as? [[String: Any]] ?? []
        let terminals = terminalList["terminals"] as? [[String: Any]] ?? []
        var terminalsByPaneKey: [String: (handle: String, tabID: String, leafID: String)] = [:]
        for terminal in terminals {
            guard let tabID = terminal["tabId"] as? String,
                  let leafID = terminal["leafId"] as? String,
                  let handle = terminal["handle"] as? String else { continue }
            terminalsByPaneKey["\(tabID):\(leafID)"] = (handle, tabID, leafID)
        }
        let previousByKey = Dictionary(previous.map { ($0.key, $0) }, uniquingKeysWith: { first, _ in first })
        let hostKey = environment ?? localKey

        var agents: [Fetched] = []
        for worktree in worktrees {
            guard let worktreeID = worktree["worktreeId"] as? String,
                  !((worktree["hostId"] as? String)?.hasPrefix("runtime:") ?? false),
                  let entries = worktree["agents"] as? [[String: Any]] else { continue }
            for entry in entries {
                guard let paneKey = entry["paneKey"] as? String else { continue }
                let key = "\(hostKey)|\(paneKey)"
                let terminal = terminalsByPaneKey[paneKey]
                var target = Target(environment: environment, handle: terminal?.handle, worktreeID: worktreeID,
                                    tabID: terminal?.tabID, leafID: terminal?.leafID)
                // A chat's paneKey is "structured-agent-session-<id>:<leaf>": its tab and pane.
                if terminal == nil, paneKey.hasPrefix("structured-agent-session-"),
                   let colon = paneKey.lastIndex(of: ":") {
                    target.tabID = String(paneKey[..<colon])
                    target.leafID = String(paneKey[paneKey.index(after: colon)...])
                }
                let status = AgentSummary.Status(orcaState: entry["state"] as? String,
                                                 unread: worktree["unread"] as? Bool == true)
                let stateStartedAt = entry["stateStartedAt"] as? Int
                var detail = ""
                if status == .blocked, let handle = terminal?.handle {
                    if let cached = previousByKey[key], cached.status == .blocked,
                       cached.stateStartedAt == stateStartedAt {
                        detail = cached.detail
                    } else {
                        detail = (try? readScreen(handle, scope: scope)) ?? ""
                    }
                } else if status == .blocked {
                    detail = chatDetail(entry)
                }
                agents.append(Fetched(key: key, status: status, title: agentTitle(entry), detail: detail,
                                      stateStartedAt: stateStartedAt, target: target))
            }
        }
        return agents
    }

    private nonisolated static func agentTitle(_ entry: [String: Any]) -> String {
        for key in ["taskTitle", "displayName", "conversationName", "prompt", "agentType"] {
            guard let value = entry[key] as? String else { continue }
            let firstLine = value.split(whereSeparator: \.isNewline).first ?? ""
            let title = firstLine.split(whereSeparator: \.isWhitespace).joined(separator: " ")
            if !title.isEmpty { return title }
        }
        return "Orca agent"
    }

    /// A chat session has no screen to read; show the pending tool, else its last reply.
    private nonisolated static func chatDetail(_ entry: [String: Any]) -> String {
        let tool = [entry["toolName"], entry["toolInput"]].compactMap { $0 as? String }
            .filter { !$0.isEmpty }
            .joined(separator: ": ")
        return tool.isEmpty ? entry["lastAssistantMessage"] as? String ?? "" : tool
    }

    /// Use the rendered screen only for a blocked agent. Draft composer text is UI-only and is
    /// intentionally excluded by Orca's CLI response.
    private nonisolated static func readScreen(_ handle: String, scope: [String]) throws -> String {
        let result = try runCLI(["terminal", "read", "--terminal", handle, "--screen", "--limit", "8", "--json"] + scope)
        let terminal = result["terminal"] as? [String: Any] ?? [:]
        let lines = terminal["tail"] as? [String] ?? []
        return lines.map { $0.trimmingCharacters(in: .whitespaces) }
            .filter { !$0.isEmpty }
            .suffix(4)
            .joined(separator: "\n")
    }

    /// Device IDs stay below AgentFeed's 23-byte payload limit and reveal no Orca handle.
    private nonisolated static func opaqueID(avoiding existing: Set<String>) -> String {
        while true {
            let id = "o" + String(UUID().uuidString.replacingOccurrences(of: "-", with: "").prefix(22))
            if !existing.contains(id) { return id }
        }
    }

    /// Show the agent's tab in this Mac's Orca window. The CLI can switch only to terminals, and
    /// folder workspaces cannot be activated from it. `terminal.reveal`, which the CLI itself uses
    /// to show a paired server's terminal here, opens any workspace and tab, chats included. It is
    /// an RPC only callers on this machine may make, so it goes through Orca's own runtime client,
    /// run by the Node that ships inside Orca. Returns false when that is not possible.
    private nonisolated static func reveal(_ target: Target) -> Bool {
        guard let tabID = target.tabID,
              let app = NSWorkspace.shared.urlForApplication(withBundleIdentifier: orcaBundleID) else { return false }
        let client = app.appendingPathComponent("Contents/Resources/app.asar.unpacked/out/cli/runtime/client.js")
        let node = app.appendingPathComponent("Contents/Helpers/Orca Agents.app/Contents/MacOS/Orca Agents")
        guard FileManager.default.fileExists(atPath: client.path),
              FileManager.default.isExecutableFile(atPath: node.path) else { return false }
        var params: [String: String] = ["worktreeId": target.worktreeID, "tabId": tabID]
        params["leafId"] = target.leafID
        params["executionHostId"] = target.environment.map { "runtime:\($0)" }
        guard let json = try? JSONSerialization.data(withJSONObject: params),
              let paramsText = String(data: json, encoding: .utf8) else { return false }
        let script = """
            const [client, params] = process.argv.slice(1)
            const { RuntimeClient } = require(client)
            new RuntimeClient(undefined, 8000, null, null).call('terminal.reveal', JSON.parse(params))
              .then(r => process.stdout.write(JSON.stringify(r)),
                    e => process.stdout.write(JSON.stringify({ error: String(e?.message ?? e) })))
            """
        let output: Data
        do {
            output = try run(node, ["-e", script, client.path, paramsText])
        } catch {
            NSLog("DialDeck: Orca reveal of \(tabID) failed: \(error.localizedDescription)")
            return false
        }
        let envelope = (try? JSONSerialization.jsonObject(with: output)) as? [String: Any] ?? [:]
        let reveal = (envelope["result"] as? [String: Any])?["reveal"] as? [String: Any]
        guard reveal?["navigated"] as? Bool == true else {
            NSLog("DialDeck: Orca did not reveal \(tabID): \(String(decoding: output.prefix(300), as: UTF8.self))")
            return false
        }
        return true
    }

    /// Run Orca with an argument vector; no shell is involved. The top-level JSON envelope is
    /// unwrapped here so callers consume only the command's result object.
    private nonisolated static func runCLI(_ arguments: [String]) throws -> [String: Any] {
        let override = ProcessInfo.processInfo.environment["ORCA_CLI_COMMAND"]
        let bundledCLI = "/Applications/Orca.app/Contents/Resources/bin/orca"
        let command = override.flatMap { $0.isEmpty ? nil : $0 }
        let data: Data
        if let command, command.contains("/") {
            data = try run(URL(fileURLWithPath: command), arguments)
        } else if let command {
            data = try run(URL(fileURLWithPath: "/usr/bin/env"), [command] + arguments)
        } else if FileManager.default.isExecutableFile(atPath: bundledCLI) {
            data = try run(URL(fileURLWithPath: bundledCLI), arguments)
        } else {
            data = try run(URL(fileURLWithPath: "/usr/bin/env"), ["orca"] + arguments)
        }
        guard let envelope = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              envelope["ok"] as? Bool == true,
              let result = envelope["result"] as? [String: Any] else {
            throw CLIError.commandFailed(arguments.first ?? "command")
        }
        return result
    }

    /// Run a process for at most 10 seconds and return its standard output. A non-zero exit throws.
    private nonisolated static func run(_ executable: URL, _ arguments: [String]) throws -> Data {
        let process = Process()
        process.executableURL = executable
        process.arguments = arguments
        let output = Pipe()
        process.standardOutput = output
        process.standardError = FileHandle.nullDevice
        try process.run()

        let timedOut = DispatchSemaphore(value: 0)
        let timeout = DispatchSource.makeTimerSource(queue: DispatchQueue.global(qos: .utility))
        timeout.schedule(deadline: .now() + 10)
        timeout.setEventHandler {
            guard process.isRunning else { return }
            timedOut.signal()
            process.terminate()
            let processID = process.processIdentifier
            DispatchQueue.global(qos: .utility).asyncAfter(deadline: .now() + 1) {
                if process.isRunning {
                    _ = kill(processID, SIGKILL)
                }
            }
        }
        timeout.resume()
        defer { timeout.cancel() }

        let data = output.fileHandleForReading.readDataToEndOfFile()
        process.waitUntilExit()
        let name = arguments.first(where: { !$0.hasPrefix("-") }) ?? "command"
        if timedOut.wait(timeout: .now()) == .success {
            throw CLIError.timedOut(name)
        }
        guard process.terminationStatus == 0 else {
            throw CLIError.commandFailed(name)
        }
        return data
    }

    private enum CLIError: LocalizedError {
        case commandFailed(String)
        case timedOut(String)

        var errorDescription: String? {
            switch self {
            case .commandFailed(let command): "Orca \(command) did not return a successful JSON result."
            case .timedOut(let command): "Orca \(command) timed out after 10 seconds."
            }
        }
    }
}
