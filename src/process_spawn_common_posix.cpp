#include "process_spawn_common_posix.h"

#include <fcntl.h>
#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <limits>
#include <variant>

namespace vnm::process_custody {
namespace detail {

bool prepare_spawn(const Spawn_request& request, Prepared_spawn& prepared, std::string& error)
{
    if (request.inherited.size() > 64) {
        error = "spawn: more than 64 inherited descriptors";
        return false;
    }

    // Everything the child needs is materialized here, before fork. Typed
    // inherited arguments resolve from the same descriptor table that dup2
    // applies, so argv cannot name the parent's descriptor by accident.
    prepared.resolved_arguments.reserve(request.argv.size());
    for (const Spawn_argument& argument : request.argv) {
        if (const auto* text = std::get_if<std::string>(&argument.value)) {
            prepared.resolved_arguments.push_back(*text);
            continue;
        }
        const std::size_t index = std::get<Inherited_reference>(argument.value).inherited_index;
        if (index >= request.inherited.size()) {
            error = "spawn: inherited argv reference is out of range";
            return false;
        }
        prepared.resolved_arguments.push_back(std::to_string(request.inherited[index].child_number));
    }

    prepared.argv.reserve(prepared.resolved_arguments.size() + 1);
    for (const std::string& argument : prepared.resolved_arguments) {
        prepared.argv.push_back(const_cast<char*>(argument.c_str()));
    }
    prepared.argv.push_back(nullptr);

    prepared.envp.reserve(request.environment.size() + 1);
    for (const std::string& entry : request.environment) {
        prepared.envp.push_back(const_cast<char*>(entry.c_str()));
    }
    prepared.envp.push_back(nullptr);

    prepared.child_handles.reserve(request.inherited.size());
    for (std::size_t i = 0; i < request.inherited.size(); ++i) {
        const Inherited_descriptor& descriptor = request.inherited[i];
        if (descriptor.parent_handle < 0 || descriptor.child_number < 0 ||
            descriptor.child_number > std::numeric_limits<int>::max() - 65)
        {
            error = "spawn: inherited descriptor entry is not a valid descriptor/number pair";
            return false;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (prepared.targets[j] == descriptor.child_number) {
                error = "spawn: two inherited descriptors share child number " +
                    std::to_string(descriptor.child_number);
                return false;
            }
        }
        prepared.sources[i]     = descriptor.parent_handle;
        prepared.targets[i]     = descriptor.child_number;
        prepared.child_handles.push_back(descriptor.child_number);
        prepared.highest_target = std::max(prepared.highest_target, descriptor.child_number);
    }

    return true;
}

const char* child_step_name(Child_step step)
{
    switch (step) {
        case Child_step::SETSID:               return "setsid";
        case Child_step::SIGNALS:              return "signal reset";
        case Child_step::MOVE_ERROR_PIPE:      return "error pipe relocation";
        case Child_step::DUPLICATE_SOURCE:     return "descriptor duplication";
        case Child_step::PLACE_DESCRIPTOR:     return "dup2";
        case Child_step::CLOSE_UNLISTED:       return "closing an unlisted descriptor";
#if defined(__linux__)
        case Child_step::CLOSE_RANGE:          return "close_range";
#endif
        case Child_step::CHDIR:                return "chdir";
        case Child_step::EXECVE:               return "execve";
        case Child_step::CONTROLLING_TERMINAL: return "controlling terminal";
#if defined(__APPLE__)
        case Child_step::PROCESS_GROUP:        return "process group";
        case Child_step::FOREGROUND_TERMINAL:  return "foreground terminal";
#endif
        default:                              return "unknown step";
    }
}

[[noreturn]] void fail_child(int error_fd, Child_step step, int error)
{
    child_failure_t failure;
    failure.step  = static_cast<std::uint32_t>(step);
    failure.error = error;
    const std::uint8_t* bytes = reinterpret_cast<const std::uint8_t*>(&failure);
    std::size_t written = 0;
    while (written < sizeof(failure)) {
        const ssize_t count = write(error_fd, bytes + written, sizeof(failure) - written);
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        written += static_cast<std::size_t>(count);
    }
    _exit(127);
}

void reset_child_signals(int error_fd, sigset_t& empty_mask)
{
    // The parent may ignore SIGPIPE and block SIGCHLD for its own purposes;
    // the child gets the dispositions and mask a fresh process has.
    for (int signal_number = 1; signal_number < NSIG; ++signal_number) {
        if (signal_number == SIGKILL || signal_number == SIGSTOP) {
            continue;
        }
        struct sigaction action{};
        action.sa_handler = SIG_DFL;
        sigemptyset(&action.sa_mask);
        (void)sigaction(signal_number, &action, nullptr);
    }
    sigemptyset(&empty_mask);
    if (sigprocmask(SIG_SETMASK, &empty_mask, nullptr) != 0) {
        fail_child(error_fd, Child_step::SIGNALS, errno);
    }
}

int map_child_descriptors(
    const int*  sources,
    const int*  targets,
    std::size_t count,
    int         highest_target,
    int         error_fd)
{
    // Move the error pipe above every target so no dup2 can land on it.
    const int relocated_error_fd = fcntl(error_fd, F_DUPFD_CLOEXEC, highest_target + 1);
    if (relocated_error_fd < 0) {
        fail_child(error_fd, Child_step::MOVE_ERROR_PIPE, errno);
    }
    close(error_fd);
    error_fd = relocated_error_fd;

    // Two phases so a map such as {4 -> 3, 3 -> 4} cannot clobber a source
    // before it is copied: every source goes to a fresh high descriptor
    // first, then each high copy is placed at its target.
    int high_copies[64];
    for (std::size_t i = 0; i < count; ++i) {
        high_copies[i] = fcntl(sources[i], F_DUPFD_CLOEXEC, highest_target + 1);
        if (high_copies[i] < 0) {
            fail_child(error_fd, Child_step::DUPLICATE_SOURCE, errno);
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        // dup2 onto the target clears close-on-exec, which is the intent.
        if (dup2(high_copies[i], targets[i]) < 0) {
            fail_child(error_fd, Child_step::PLACE_DESCRIPTOR, errno);
        }
    }
    return error_fd;
}

} // namespace detail

Inherited_reference inherited_argument(std::size_t in_inherited_index)
{
    return Inherited_reference{in_inherited_index};
}

std::vector<Inherited_descriptor> inherit_standard_streams()
{
    std::vector<Inherited_descriptor> streams;
    for (int fd = 0; fd <= 2; ++fd) {
        if (fcntl(fd, F_GETFD) != -1) {
            streams.push_back(Inherited_descriptor{fd, fd});
        }
    }
    return streams;
}

bool prepare_parent_process(std::string* out_error)
{
    struct sigaction action{};
    action.sa_handler = SIG_IGN;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGPIPE, &action, nullptr) != 0) {
        *out_error = std::string("sigaction(SIGPIPE): ") + std::strerror(errno);
        return false;
    }
    return true;
}

} // namespace vnm::process_custody
