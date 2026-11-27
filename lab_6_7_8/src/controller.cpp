#include "common.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <map>
#include <poll.h>
#include <spawn.h>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
namespace lab {
struct Node { int parent = -1; pid_t pid = -1; std::string endpoint; };
struct PingGroup { size_t remaining = 0; std::vector<int> missing; };
struct Pending {
    int id;
    std::vector<int> path;
    std::unique_ptr<Socket> socket;
    Clock::time_point deadline;
    std::shared_ptr<PingGroup> group;
};
class Controller {
    Context ctx;
    std::map<int, Node> nodes;
    std::vector<Pending> pending;
    std::string directory, executable;
    unsigned long generation = 0;
    bool eof = false;
    std::string input, text;
    int input_stage = 0, exec_id = 0;
    bool dropping_line = false;
public:
    explicit Controller(std::string program) : executable(std::move(program)) {
        pending.reserve(max_pending);
        char pattern[] = "/tmp/oslab-XXXXXX";
        char* result = mkdtemp(pattern);
        if (!result) throw std::runtime_error(std::string("mkdtemp: ") + strerror(errno));
        try { directory = result; } catch (...) { if (rmdir(result) == -1) log_error("rmdir"); throw; }
    }
    ~Controller() {
        pending.clear();
        // Only the controller owns OS child processes, including descendants in IPC.
        for (auto& entry : nodes) terminate(entry.second);
        if (rmdir(directory.c_str()) == -1) log_error("rmdir");
    }
    void reap() {
        for (auto& entry : nodes) {
            auto& node = entry.second;
            if (node.pid <= 0) continue;
            int status;
            pid_t r = waitpid(node.pid, &status, WNOHANG);
            if (r == node.pid) node.pid = -1;
            else if (r == -1 && errno != EINTR) {
                log_error("waitpid");
                if (errno == ECHILD) node.pid = -1;
            }
        }
    }
    void terminate(Node& node) noexcept {
        if (node.pid > 0) {
            if (kill(node.pid, SIGTERM) == -1 && errno != ESRCH) log_error("kill SIGTERM");
            bool waited = false;
            for (int i = 0; i < 25; ++i) {
                int status;
                pid_t r = waitpid(node.pid, &status, WNOHANG);
                if (r == node.pid || (r == -1 && errno == ECHILD)) { waited = true; break; }
                if (r == -1 && errno != EINTR) { log_error("waitpid"); break; }
                timespec delay{0, 10000000};
                if (nanosleep(&delay, nullptr) == -1 && errno != EINTR) log_error("nanosleep");
            }
            if (!waited) {
                if (kill(node.pid, SIGKILL) == -1 && errno != ESRCH) log_error("kill SIGKILL");
                int status;
                pid_t r;
                do { r = waitpid(node.pid, &status, 0); } while (r == -1 && errno == EINTR);
                if (r == -1 && errno != ECHILD) log_error("waitpid cleanup");
            }
            node.pid = -1;
        }
        if (!node.endpoint.empty() && unlink(node.endpoint.c_str() + 6) == -1 && errno != ENOENT)
            log_error("unlink IPC");
    }
    std::vector<int> path(int id) const {
        std::vector<int> result;
        while (id != -1) {
            auto it = nodes.find(id);
            if (it == nodes.end()) throw std::runtime_error("Not found");
            result.push_back(id); id = it->second.parent;
            if (result.size() > nodes.size()) throw std::runtime_error("Invalid topology");
        }
        std::reverse(result.begin(), result.end());
        return result;
    }
    bool alive(const std::vector<int>& ids) const {
        for (int id : ids) {
            auto it = nodes.find(id);
            if (it == nodes.end() || it->second.pid <= 0) return false;
        }
        return true;
    }
    std::unique_ptr<Socket> send(const std::vector<int>& ids, const std::string& body) {
        std::vector<std::string> route;
        for (int id : ids) route.push_back(nodes.at(id).endpoint);
        return request(ctx, route, body);
    }
    static void exec_error(int id, const std::string& error) {
        std::cout << "Error:" << id << ": " << error << std::endl;
    }
    void finish(Pending& p, const std::optional<std::string>& answer) {
        if (p.group) {
            if (!answer || *answer != "P") p.group->missing.push_back(p.id);
            if (--p.group->remaining == 0) {
                auto& missing = p.group->missing;
                std::sort(missing.begin(), missing.end());
                std::cout << "Ok: ";
                if (missing.empty()) std::cout << -1;
                for (size_t i = 0; i < missing.size(); ++i)
                    std::cout << (i ? ";" : "") << missing[i];
                std::cout << std::endl;
            }
        } else if (!answer) exec_error(p.id, "Node is unavailable");
        else if (!answer->empty() && (*answer)[0] == '=')
            std::cout << "Ok:" << p.id << ": " << answer->substr(1) << std::endl;
        else exec_error(p.id, answer->empty() ? "Invalid response" : answer->substr(1));
    }
    void pump() {
        reap();
        for (size_t i = pending.size(); i-- > 0;) {
            auto& p = pending[i];
            std::optional<std::string> answer;
            try { answer = p.socket->receive(); }
            catch (const std::exception& e) { std::cerr << e.what() << '\n'; answer = "!Transport error"; }
            if (answer || !alive(p.path) || Clock::now() >= p.deadline) {
                finish(p, answer);
                pending.erase(pending.begin() + static_cast<long>(i));
            }
        }
    }
    bool ping(int id) {
        auto ids = path(id);
        if (!alive(ids)) return false;
        auto socket = send(ids, "P");
        auto deadline = Clock::now() + std::chrono::milliseconds(ping_ms);
        while (!stopping && Clock::now() < deadline) {
            pump();
            if (!alive(ids)) return false;
            auto answer = socket->receive();
            if (answer) return *answer == "P";
            std::vector<zmq_pollitem_t> items{{socket->ptr, 0, ZMQ_POLLIN, 0}};
            poll_items(items, 10);
        }
        return false;
    }
    void create(int id, int parent) {
        if (nodes.count(id)) throw std::runtime_error("Already exists");
        if (parent != -1 && !nodes.count(parent)) throw std::runtime_error("Parent not found");
        if (parent != -1 && !ping(parent)) throw std::runtime_error("Parent is unavailable");
        if (nodes.size() >= max_pending) throw std::runtime_error("Node limit (64) reached");
        auto endpoint = "ipc://" + directory + "/n" + std::to_string(++generation);
        auto entry = nodes.emplace(id, Node{parent, -1, endpoint}).first;
        try {
            char* args[] = {const_cast<char*>(executable.c_str()), const_cast<char*>("--worker"),
                            const_cast<char*>(endpoint.c_str()), nullptr};
            int error = posix_spawn(&entry->second.pid, executable.c_str(), nullptr, nullptr, args, environ);
            if (error) { entry->second.pid = -1; throw std::runtime_error(std::string("posix_spawn: ") + strerror(error)); }
            if (!ping(id)) throw std::runtime_error("Worker startup failed");
            // Insert after parent; retain the existing suffix of that chain.
            if (parent != -1) for (auto& other : nodes)
                if (other.first != id && other.second.parent == parent) other.second.parent = id;
            std::cout << "Ok: " << entry->second.pid << std::endl;
        } catch (...) { terminate(entry->second); nodes.erase(entry); throw; }
    }
    void remove(int id) {
        auto it = nodes.find(id);
        if (it == nodes.end()) throw std::runtime_error("Not found");
        if (!ping(id)) throw std::runtime_error("Node is unavailable");
        for (size_t i = pending.size(); i-- > 0;) {
            if (std::find(pending[i].path.begin(), pending[i].path.end(), id) != pending[i].path.end()) {
                finish(pending[i], std::nullopt);
                pending.erase(pending.begin() + static_cast<long>(i));
            }
        }
        int parent = it->second.parent;
        terminate(it->second);
        nodes.erase(it);
        for (auto& other : nodes) if (other.second.parent == id) other.second.parent = parent;
        std::cout << "Ok" << std::endl;
    }
    void exec(int id, const std::string& content) {
        if (!nodes.count(id)) { exec_error(id, "Not found"); return; }
        auto ids = path(id);
        if (!alive(ids)) { exec_error(id, "Node is unavailable"); return; }
        if (pending.size() >= max_pending) { exec_error(id, "Queue is full"); return; }
        try {
            auto socket = send(ids, "E\n" + content);
            pending.push_back({id, std::move(ids), std::move(socket),
                Clock::now() + std::chrono::milliseconds(exec_ms), nullptr});
        } catch (const std::exception& e) { exec_error(id, e.what()); }
    }
    void pingall() {
        if (nodes.empty()) { std::cout << "Ok: -1" << std::endl; return; }
        if (pending.size() + nodes.size() > max_pending) throw std::runtime_error("Queue is full");
        auto group = std::make_shared<PingGroup>();
        group->remaining = nodes.size(); group->missing.reserve(nodes.size());
        // Prepare the whole group before publishing it: allocation failure must
        // not leave a partially submitted group whose counter never reaches zero.
        std::vector<Pending> prepared;
        prepared.reserve(nodes.size());
        for (auto& entry : nodes) {
            auto ids = path(entry.first);
            Pending p{entry.first, ids, nullptr, Clock::now() + std::chrono::milliseconds(ping_ms), group};
            if (alive(ids)) p.socket = send(ids, "P");
            prepared.push_back(std::move(p));
        }
        for (auto& p : prepared) {
            if (p.socket) pending.push_back(std::move(p));
            else finish(p, std::nullopt);
        }
    }
    void line(std::string value) {
        if (!value.empty() && value.back() == '\r') value.pop_back();
        if (input_stage == 1) { text = std::move(value); input_stage = 2; return; }
        if (input_stage == 2) {
            input_stage = 0;
            exec(exec_id, text + '\n' + value); text.clear(); return;
        }
        std::istringstream stream(value);
        std::vector<std::string> words;
        for (std::string word; stream >> word;) words.push_back(word);
        if (words.empty()) return;
        int id = 0, parent = 0;
        if (words[0] == "exec" && words.size() == 2 && integer(words[1], id) && id >= 0) {
            exec_id = id; input_stage = 1; return;
        }
        try {
            if (words[0] == "create" && words.size() == 3 && integer(words[1], id) && id >= 0 &&
                integer(words[2], parent) && parent >= -1) create(id, parent);
            else if (words[0] == "remove" && words.size() == 2 && integer(words[1], id) && id >= 0) remove(id);
            else if (words[0] == "pingall" && words.size() == 1) pingall();
            else if (words[0] == "exit" && words.size() == 1) eof = true;
            else throw std::runtime_error("Invalid command");
        } catch (const std::exception& e) { std::cout << "Error: " << e.what() << std::endl; }
    }
    void read_input() {
        char buffer[65536];
        ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
        if (count == -1) {
            if (errno == EINTR || errno == EAGAIN) return;
            throw std::runtime_error(std::string("read: ") + strerror(errno));
        }
        if (!count) {
            if (!input.empty() && !dropping_line) line(std::move(input));
            input.clear();
            if (input_stage) { exec_error(exec_id, "Incomplete request at EOF"); input_stage = 0; }
            eof = true; return;
        }
        for (ssize_t i = 0; i < count && !eof; ++i) {
            char c = buffer[i];
            if (c == '\n') {
                if (dropping_line) {
                    dropping_line = false; input.clear();
                    // Keep multiline framing: consume both input lines even after an oversize one.
                    if (input_stage == 1) { text.clear(); input_stage = 2; }
                    else if (input_stage == 2) { input_stage = 0; exec_error(exec_id, "String too long"); }
                    else std::cout << "Error: Command too long" << std::endl;
                } else { line(std::move(input)); input.clear(); }
            } else if (!dropping_line) {
                if (input.size() >= (input_stage ? max_text : 4096)) { dropping_line = true; input.clear(); }
                else input += c;
            }
        }
    }
    int run() {
        std::cerr << "controller pid=" << getpid() << " variant=10\n";
        while (!stopping && (!eof || !pending.empty())) {
            pump();
            std::vector<zmq_pollitem_t> items;
            for (auto& p : pending) items.push_back({p.socket->ptr, 0, ZMQ_POLLIN, 0});
            pollfd in{STDIN_FILENO, POLLIN, 0};
            int ready = eof ? 0 : ::poll(&in, 1, 0);
            poll_items(items, ready > 0 ? 0 : 20);
            if (!eof) {
                if (ready == -1 && errno != EINTR) throw std::runtime_error("poll stdin failed");
                if (ready > 0 && (in.revents & (POLLERR | POLLNVAL)))
                    throw std::runtime_error("Invalid input descriptor");
                if (ready > 0 && (in.revents & (POLLIN | POLLHUP))) read_input();
            }
        }
        return 0;
    }
};
int controller(const std::string& executable) { Controller app(executable); return app.run(); }
}
