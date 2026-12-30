// CORE-TENSOR-001-R1 fail-closed gate for the native tensor probe.
//
// Every case states its expected outcome before it runs, in its own process.
// Anything else fails: another signal, exception, exit status or result, a
// missing or malformed message, failed supervision, and a case that is
// duplicated, missing from the run or missing from the reviewed case list.
#ifndef TENSOR_PROBE_GATE_HPP
#define TENSOR_PROBE_GATE_HPP

#include "tensor_probe_child.hpp"

#include <fstream>
#include <set>

// What the child must report, exactly. A defect is a documented fault of the
// native library in this release, which the shim keeps out of reach.
struct Expected {
    std::string outcome;
    std::string defect;
};

// Correct shape, type and bytes in continuous storage of its own.
inline Expected correct() { return {"ok continuous=1 shares=0", ""}; }
inline Expected rejected(int code) {
    return {"exception " + std::to_string(code), ""};
}
inline Expected exactly(const std::string &outcome) { return {outcome, ""}; }
inline Expected defect(const std::string &outcome, const std::string &reason) {
    return {outcome, reason};
}

class Gate {
public:
    // Case list lines are FIRST|LAST|NAME: the native versions, as five
    // digits, between which the case must run. The mutation names the one
    // deliberate fault of a harness control.
    Gate(const std::string &list, int version, const std::string &mutation)
        : mutation_(mutation) {
        std::ifstream input(list);
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty() || line[0] == '#') continue;
            if (line.size() < 13 || line[5] != '|' || line[11] != '|' ||
                line.find_first_not_of("0123456789|") < 12) {
                fail("malformed case list entry", line);
                continue;
            }
            const bool selected = std::stoi(line.substr(0, 5)) <= version &&
                                  version <= std::stoi(line.substr(6, 5));
            if (selected && !listed_.insert(line.substr(12)).second)
                fail("duplicate case list entry", line);
        }
        if (listed_.empty()) fail("no case selected", list);
    }

    void run(const std::string &name, const Expected &expected,
             const Body &body) {
        // A mutation applies to the first case that it can apply to.
        const bool applies =
            mutation_ == "accept"
                ? expected.outcome.compare(0, 10, "exception ") == 0
                : expected.outcome == correct().outcome;
        std::string fault;
        if (!mutated_ && applies) fault = mutation_;
        if (!fault.empty()) mutated_ = true;
        if (fault == "omit") return;
        if (!listed_.count(name)) fail("not in the case list", name);
        if (!seen_.insert(name).second) fail("duplicate case", name);
        const std::string actual = supervise(body, fault);
        std::printf("%s|%s%s%s\n", name.c_str(), actual.c_str(),
                    expected.defect.empty() ? "" : "|native defect: ",
                    expected.defect.c_str());
        if (actual != expected.outcome)
            fail("expected " + expected.outcome + ", got " + actual, name);
        if (fault == "duplicate") run(name, expected, body);
    }

    int finish() {
        for (const std::string &name : listed_)
            if (!seen_.count(name)) fail("missing case", name);
        if (!mutation_.empty() && !mutated_)
            std::printf("mutation not applied|%s\n", mutation_.c_str());
        std::printf("native probe|%zu cases, %d failures\n", seen_.size(),
                    failures_);
        return failures_ == 0 ? 0 : 1;
    }

private:
    std::string mutation_;
    std::set<std::string> listed_, seen_;
    int failures_ = 0;
    bool mutated_ = false;

    void fail(const std::string &reason, const std::string &name) {
        ++failures_;
        std::printf("FAIL|%s|%s\n", name.c_str(), reason.c_str());
    }
};

#endif
