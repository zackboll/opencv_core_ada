// CORE-TENSOR-001-R1: runs one probe case in its own process and reduces what
// happened to a single outcome string. Nothing abnormal can look like a result.
#ifndef TENSOR_PROBE_CHILD_HPP
#define TENSOR_PROBE_CHILD_HPP

#include <opencv2/core.hpp>

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <functional>
#include <stdexcept>
#include <string>

using Body = std::function<std::string()>;

inline std::string by_signal(int number) {
    return "signal " + std::to_string(number);
}

// Set only in the one child that a control gives a fault, so that the case
// itself can falsify its native result.
inline std::string &active_fault() {
    static std::string value;
    return value;
}

// The fault is empty except in the harness controls.
inline std::string child_outcome(const Body &body, const std::string &fault) {
    try {
        if (fault == "signal") raise(SIGSEGV);
        if (fault == "exit") _exit(3);
        if (fault == "std-exception") throw std::runtime_error("injected");
        if (fault == "other-exception") throw 1;
        if (fault == "cv-exception")
            CV_Error(cv::Error::StsInternal, "injected");
        if (fault == "accept") return "accepted dims=1 (1)";
        active_fault() = fault;
        return body();
    } catch (const cv::Exception &e) {
        return "exception " + std::to_string(e.code);
    } catch (const std::exception &) {
        return "std-exception";
    } catch (...) {
        return "unknown exception";
    }
}

// A message is framed, so that a truncated one is not taken for a result.
inline std::string unframe(const std::string &text) {
    if (text.empty()) return "no result message";
    if (text.size() < 3 || text.front() != '<' ||
        text.find_first_of("<>|\n", 1) != text.size() - 1 || text.back() != '>')
        return "malformed result message";
    return text.substr(1, text.size() - 2);
}

inline std::string supervise(const Body &body, const std::string &fault) {
    std::fflush(stdout);
    int channel[2];
    if (pipe(channel) != 0) return "supervision failed: pipe";
    // An ignored SIGCHLD makes waitpid lose the child's status.
    if (fault == "supervision") signal(SIGCHLD, SIG_IGN);
    const pid_t process = fork();
    if (process < 0) {
        close(channel[0]);
        close(channel[1]);
        return "supervision failed: fork";
    }
    if (process == 0) {
        close(channel[0]);
        alarm(60); // a hang ends as an unexpected SIGALRM
        std::string text = "<" + child_outcome(body, fault) + ">";
        if (fault == "no-message") text.clear();
        if (fault == "malformed") text.pop_back();
        const ssize_t written = write(channel[1], text.data(), text.size());
        _exit(written == static_cast<ssize_t>(text.size()) ? 0 : 1);
    }
    close(channel[1]);
    std::string text;
    char buffer[256];
    ssize_t count;
    do {
        count = read(channel[0], buffer, sizeof buffer);
        if (count > 0) text.append(buffer, static_cast<size_t>(count));
    } while (count > 0 || (count < 0 && errno == EINTR));
    close(channel[0]);
    int status = 0;
    pid_t waited;
    do waited = waitpid(process, &status, 0);
    while (waited < 0 && errno == EINTR);
    if (fault == "supervision") signal(SIGCHLD, SIG_DFL);
    if (waited != process) return "supervision failed: waitpid";
    if (WIFSIGNALED(status)) return by_signal(WTERMSIG(status));
    if (!WIFEXITED(status)) return "supervision failed: status";
    if (WEXITSTATUS(status) != 0)
        return "exit " + std::to_string(WEXITSTATUS(status));
    if (count < 0) return "supervision failed: read";
    return unframe(text);
}

#endif
