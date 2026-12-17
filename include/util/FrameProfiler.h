#pragma once

#include <chrono>
#include <string>
#include <unordered_map>
#include <vector>

namespace util {

/**
 * Minimal hierarchical frame profiler mirroring Java's
 * net.minecraft.util.profiler.ProfilerSystem: push/pop/swap sections into a
 * path-keyed tree (children delimited by '\x1e'), accumulating wall-time over
 * a rolling window. Used by the F3 profiler pie chart — section names match
 * Java's profiler.push/swap call sites.
 *
 * Render thread only: all instrumented call sites run on the client thread.
 */
class FrameProfiler {
public:
    static FrameProfiler& instance();

    void push(const char* name);
    void pop();
    void swap(const char* name);
    // Java Profiler.visit: a counter marker inside the current section —
    // recorded for completeness, does not affect timings.
    void visit(const char* name);

    // Clears accumulated timings but keeps the open section stack so a roll
    // can happen mid-frame without corrupting nesting.
    void reset();

    struct Node {
        std::string name;
        double totalMs = 0.0;   // wall time inside this section (incl. children)
        long visits = 0;
        std::vector<Node> children;  // sorted by totalMs desc
    };

    // Builds the section tree from accumulated timings. Children of each
    // node are sorted descending like Java's ProfilerTiming ordering.
    Node snapshot() const;

private:
    FrameProfiler() = default;

    static constexpr char kSep = '\x1e';

    struct Frame {
        std::string path;
        std::chrono::steady_clock::time_point start;
    };
    struct Info {
        double ms = 0.0;
        long visits = 0;
    };

    std::string childPath(const std::string& name) const;
    std::string sectionName(const std::string& path) const;

    std::vector<Frame> stack_;
    std::unordered_map<std::string, Info> infos_;
    // visit() counters keyed by "<currentPath>\x1f<marker>" — kept for
    // parity with Java's visit counts; not displayed by the pie.
    std::unordered_map<std::string, long> visitCounts_;
};

} // namespace util
