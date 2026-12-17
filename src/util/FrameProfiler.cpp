#include "util/FrameProfiler.h"

#include <algorithm>
#include <functional>

namespace util {

FrameProfiler& FrameProfiler::instance() {
    static FrameProfiler profiler;
    return profiler;
}

std::string FrameProfiler::childPath(const std::string& name) const {
    if (stack_.empty()) return name;
    return stack_.back().path.empty()
        ? name
        : stack_.back().path + kSep + name;
}

void FrameProfiler::push(const char* name) {
    stack_.push_back({childPath(name), std::chrono::steady_clock::now()});
}

void FrameProfiler::pop() {
    if (stack_.empty()) return;
    const Frame frame = std::move(stack_.back());
    stack_.pop_back();
    Info& info = infos_[frame.path];
    info.ms += std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - frame.start).count();
    info.visits += 1;
}

void FrameProfiler::swap(const char* name) {
    pop();
    push(name);
}

void FrameProfiler::visit(const char* name) {
    const std::string key =
        (stack_.empty() ? std::string() : stack_.back().path) +
        '\x1f' + name;
    visitCounts_[key] += 1;
}

void FrameProfiler::reset() {
    infos_.clear();
    visitCounts_.clear();
}

FrameProfiler::Node FrameProfiler::snapshot() const {
    Node root;
    root.name = "root";
    for (const auto& [path, info] : infos_) {
        Node* node = &root;
        std::size_t pos = 0;
        while (true) {
            const std::size_t next = path.find(kSep, pos);
            const std::string segment = path.substr(
                pos, next == std::string::npos ? std::string::npos : next - pos);
            auto it = std::find_if(node->children.begin(), node->children.end(),
                [&](const Node& child) { return child.name == segment; });
            if (it == node->children.end()) {
                node->children.push_back(Node{});
                it = std::prev(node->children.end());
                it->name = segment;
            }
            node = &*it;
            if (next == std::string::npos) break;
            pos = next + 1;
        }
        node->totalMs += info.ms;
        node->visits += info.visits;
    }
    std::function<void(Node&)> sortTree = [&](Node& node) {
        std::sort(node.children.begin(), node.children.end(),
                  [](const Node& a, const Node& b) { return a.totalMs > b.totalMs; });
        for (Node& child : node.children) sortTree(child);
    };
    sortTree(root);
    return root;
}

} // namespace util
