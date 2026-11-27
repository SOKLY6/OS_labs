#include "common.h"
#include "search.h"
#include <sstream>
#include <iostream>
#include <unistd.h>
namespace lab {
struct Forward {
    std::unique_ptr<Socket> socket;
    std::string identity;
    Clock::time_point deadline;
};
int worker(const std::string& endpoint) {
    Context ctx;
    Socket incoming(ctx, ZMQ_ROUTER);
    incoming.bind(endpoint);
    const pid_t owner = getppid();
    std::cerr << "worker pid=" << getpid() << " endpoint=" << endpoint << '\n';
    std::vector<Forward> pending;
    pending.reserve(max_pending);
    std::unique_ptr<Search> search;
    std::string search_identity;
    auto reply = [&](const std::string& who, const std::string& value) {
        incoming.send(who, ZMQ_SNDMORE);
        incoming.send(value);
    };
    while (!stopping && owner != 1 && getppid() == owner) {
        std::vector<zmq_pollitem_t> items{{incoming.ptr, 0, ZMQ_POLLIN, 0}};
        for (auto& p : pending) items.push_back({p.socket->ptr, 0, ZMQ_POLLIN, 0});
        poll_items(items, search ? 0 : 20);
        for (size_t i = pending.size(); i-- > 0;) {
            auto value = pending[i].socket->receive();
            if (value || Clock::now() >= pending[i].deadline) {
                reply(pending[i].identity, value ? *value : "!Node is unavailable");
                pending.erase(pending.begin() + static_cast<long>(i));
            }
        }
        if (items[0].revents & ZMQ_POLLIN) {
            auto identity = incoming.receive();
            if (!identity) continue;
            auto message = incoming.receive();
            if (!message) throw std::runtime_error("Incomplete request envelope");
            try {
                auto split = message->find('\n');
                if (split == std::string::npos) throw std::runtime_error("Invalid message");
                std::istringstream routes(message->substr(0, split));
                std::vector<std::string> route;
                for (std::string ep; routes >> ep;) route.push_back(ep);
                std::string body = message->substr(split + 1);
                if (!route.empty()) {
                    if (pending.size() == max_pending) throw std::runtime_error("Queue is full");
                    const int timeout = body == "P" ? ping_ms : exec_ms;
                    auto socket = request(ctx, route, body);
                    pending.push_back({std::move(socket), *identity, Clock::now() + std::chrono::milliseconds(timeout)});
                } else if (body == "P") reply(*identity, "P");
                else if (body.rfind("E\n", 0) == 0) {
                    if (search) throw std::runtime_error("Node is busy");
                    auto job = std::make_unique<Search>(body.substr(2));
                    search_identity = *identity;
                    search = std::move(job);
                } else throw std::runtime_error("Unknown operation");
            } catch (const std::exception& e) { reply(*identity, std::string("!") + e.what()); }
        }
        if (search) {
            try {
                search->step();
                if (search->done()) { reply(search_identity, "=" + search->result()); search.reset(); }
            } catch (const std::exception& e) {
                reply(search_identity, std::string("!") + e.what()); search.reset();
            }
        }
    }
    return 0;
}
}
