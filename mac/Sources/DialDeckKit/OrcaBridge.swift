import Combine
import Darwin
import Foundation

/// Sends the device how many Orca agents this Mac and every saved paired server have in each
/// state. Orca is queried through its JSON CLI, one host at a time, so a slow or unreachable server
/// never holds up the others.
@MainActor
public final class OrcaBridge: ObservableObject {
    public enum State: Equatable {
        case starting
        case running
        case unavailable(String)
    }

    /// This Mac's Orca. Paired servers that fail show as unreachable in `hosts`.
    @Published public private(set) var state: State = .starting
    /// This Mac first, then the paired servers by name, as sent to the device.
    @Published public private(set) var hosts: [HostSummary] = []

    private nonisolated static let localKey = "local"
    /// The same window as `orca worktree ps --since 7d`: chats left open for longer are not counted.
    private nonisolated static let since = "7d"

    private struct Host {
        var name: String
        var polling = false
        var counts: [HostSummary.State: Int] = [:]
        var failure: String?
        var loaded = false
    }

    private let link: DeviceLink
    private var timer: Timer?
    private var lastSent: Data?
    private var lastSentAt = Date.distantPast
    private var lastPoll = Date.distantPast
    private var linkObserver: AnyCancellable?
    /// Held while the device is connected. App Nap would stretch the timers of a menu bar app with
    /// no window open past the 150 seconds after which the device drops the values.
    private var resendActivity: NSObjectProtocol?
    private var listingServers = false
    private var lastServerList = Date.distantPast
    /// Each CLI run costs about 0.15 s of CPU; the saved servers change far less often than counts.
    private nonisolated static let serverListInterval: TimeInterval = 60
    private var hostsByKey: [String: Host] = [localKey: Host(name: "This Mac")]

    public init(link: DeviceLink) {
        self.link = link
        // A refused write leaves the device on its old summary; send it again next poll.
        link.onSummaryWriteFailed = { [weak self] in self?.lastSent = nil }
        // The device forgets the summary when the link drops; send it as soon as it is back.
        linkObserver = link.$state.receive(on: DispatchQueue.main).sink { [weak self] state in
            MainActor.assumeIsolated {
                guard let self else { return }
                self.holdResendActivity(state == .ready)
                guard state == .ready else { return }
                self.lastSent = nil
                self.poll()
            }
        }
    }

    private func holdResendActivity(_ hold: Bool) {
        if hold, resendActivity == nil {
            resendActivity = ProcessInfo.processInfo.beginActivity(
                options: .userInitiatedAllowingIdleSystemSleep, reason: "Keep the DialDeck values fresh")
        } else if !hold, let activity = resendActivity {
            ProcessInfo.processInfo.endActivity(activity)
            resendActivity = nil
        }
    }

    public func start() {
        timer?.invalidate()
        timer = Timer.scheduledTimer(withTimeInterval: 5, repeats: true) { [weak self] _ in
            Task { @MainActor in self?.poll() }
        }
        poll()
    }

    /// Every 5 seconds while the device is connected; with no device only the menu shows the
    /// counts, so every 30 seconds.
    private func poll() {
        guard link.state == .ready || Date().timeIntervalSince(lastPoll) >= 30 else { return }
        lastPoll = Date()
        pollHost(Self.localKey)
        if Date().timeIntervalSince(lastServerList) >= Self.serverListInterval {
            listServers()
        } else {
            hostsByKey.keys.filter { $0 != Self.localKey }.forEach { pollHost($0) }
        }
    }

    /// Saved paired servers come and go with Orca's settings, so list them again every minute.
    private func listServers() {
        guard !listingServers else { return }
        listingServers = true
        lastServerList = Date()
        Task.detached {
            let fetched = try? Self.fetchServers()
            await MainActor.run {
                self.listingServers = false
                // A failed listing says nothing about which servers are saved; keep the last ones.
                guard let servers = fetched else {
                    self.hostsByKey.keys.filter { $0 != Self.localKey }.forEach { self.pollHost($0) }
                    return
                }
                let ids = Set(servers.map(\.id))
                for key in self.hostsByKey.keys where key != Self.localKey && !ids.contains(key) {
                    self.hostsByKey[key] = nil
                }
                for server in servers {
                    if self.hostsByKey[server.id] == nil {
                        self.hostsByKey[server.id] = Host(name: server.name)
                    } else {
                        self.hostsByKey[server.id]?.name = server.name
                    }
                    self.pollHost(server.id)
                }
                self.publish()
            }
        }
    }

    private func pollHost(_ key: String) {
        guard hostsByKey[key]?.polling == false else { return }
        hostsByKey[key]?.polling = true
        let environment = key == Self.localKey ? nil : key
        Task.detached {
            let result = Result { try Self.fetchCounts(environment: environment) }
            await MainActor.run {
                guard self.hostsByKey[key] != nil else { return }
                self.hostsByKey[key]?.polling = false
                self.hostsByKey[key]?.loaded = true
                switch result {
                case .success(let counts):
                    self.hostsByKey[key]?.counts = counts
                    self.hostsByKey[key]?.failure = nil
                case .failure(let error):
                    self.hostsByKey[key]?.counts = [:]
                    self.hostsByKey[key]?.failure = error.localizedDescription
                }
                self.publish()
            }
        }
    }

    private func publish() {
        let local = hostsByKey[Self.localKey]
        if let failure = local?.failure {
            state = .unavailable(failure)
        } else if local?.loaded == true {
            state = .running
        }
        // A server not read yet is left out rather than shown as not answering.
        let servers = hostsByKey.filter { $0.key != Self.localKey && $0.value.loaded }
            .sorted { $0.value.name.localizedStandardCompare($1.value.name) == .orderedAscending }
        hosts = ([local.map { (key: Self.localKey, value: $0) }].compactMap { $0 } + servers).map {
            HostSummary(id: $0.key, name: $0.value.name, reachable: $0.value.failure == nil, counts: $0.value.counts)
        }
        send()
    }

    private func send() {
        guard link.state == .ready else { return }
        let data = SummaryFeed.encode(hosts)
        let changed = data != lastSent
        // Resend unchanged values every 50 seconds too: the device drops values that stop coming,
        // which is how it notices that this app has quit (protocol 9).
        guard changed || Date().timeIntervalSince(lastSentAt) >= SummaryFeed.resendInterval else { return }
        lastSent = data
        lastSentAt = Date()
        link.writeSummary(data)
        if changed {
            let text = hosts.map { host in
                host.reachable ? "\(host.name) \(host[.needsYou])/\(host[.working])/\(host[.idle])" : "\(host.name) not answering"
            }
            NSLog("DialDeck: sent agent summary (needs you/working/idle): \(text.joined(separator: ", "))")
        }
    }

    private nonisolated static func fetchServers() throws -> [(id: String, name: String)] {
        let result = try runCLI(["environment", "list", "--json"])
        let environments = result["environments"] as? [[String: Any]] ?? []
        return environments.compactMap { entry in
            guard let id = entry["id"] as? String else { return nil }
            return (id, entry["name"] as? String ?? "Server")
        }
    }

    private nonisolated static func fetchCounts(environment: String?) throws -> [HostSummary.State: Int] {
        let scope = environment.map { ["--environment", $0] } ?? []
        let ps = try runCLI(["worktree", "ps", "--since", since, "--limit", "1000", "--json"] + scope)
        if ps["truncated"] as? Bool == true {
            NSLog("DialDeck: Orca listed only part of the workspaces of \(environment ?? localKey)")
        }
        return HostSummary.counts(fromWorktreePS: ps)
    }

    /// Where Orca puts its CLI: inside the app, wherever the app was dragged, or where Orca's
    /// Settings register it. An app started by launchd has only /usr/bin:/bin:/usr/sbin:/sbin on its
    /// PATH, so `/usr/bin/env orca` alone would miss /usr/local/bin.
    private nonisolated static var installedCLI: String? {
        let home = FileManager.default.homeDirectoryForCurrentUser.path
        return ["/Applications/Orca.app/Contents/Resources/bin/orca",
                "\(home)/Applications/Orca.app/Contents/Resources/bin/orca",
                "/usr/local/bin/orca"]
            .first { FileManager.default.isExecutableFile(atPath: $0) }
    }

    /// Run Orca with an argument vector; no shell is involved. The top-level JSON envelope is
    /// unwrapped here so callers consume only the command's result object.
    private nonisolated static func runCLI(_ arguments: [String]) throws -> [String: Any] {
        let override = ProcessInfo.processInfo.environment["ORCA_CLI_COMMAND"]
        let command = override.flatMap { $0.isEmpty ? nil : $0 }
        let data: Data
        if let command, command.contains("/") {
            data = try run(URL(fileURLWithPath: command), arguments)
        } else if let command {
            data = try run(URL(fileURLWithPath: "/usr/bin/env"), [command] + arguments)
        } else if let installed = installedCLI {
            data = try run(URL(fileURLWithPath: installed), arguments)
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
            case .commandFailed(let command): "Orca did not answer `\(command)`. Is Orca running?"
            case .timedOut(let command): "Orca \(command) timed out after 10 seconds."
            }
        }
    }
}
