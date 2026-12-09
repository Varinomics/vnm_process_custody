#pragma once

#include "vnm_process_custody/process_spawn.h"

#include <signal.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vnm::process_custody::detail {

// argv borrows resolved_arguments; envp borrows the request's environment.
// Populate a fresh value in place and keep both owners stationary until spawn returns.
struct Prepared_spawn
{
    std::vector<std::string>   resolved_arguments;
    std::vector<char*>         argv;
    std::vector<char*>         envp;
    int                       sources[64];
    int                       targets[64];
    std::vector<Native_handle> child_handles;
    int                       highest_target = 2; // stdio remains part of the tidied range
};

bool prepare_spawn(const Spawn_request& request, Prepared_spawn& prepared, std::string& error);

// The error pipe carries only a step and errno: formatting belongs to the parent.
enum class Child_step : std::uint32_t
{
    SETSID = 1,
    SIGNALS,
    MOVE_ERROR_PIPE,
    DUPLICATE_SOURCE,
    PLACE_DESCRIPTOR,
    CLOSE_UNLISTED,
#if defined(__linux__)
    CLOSE_RANGE,
#endif
    CHDIR,
    EXECVE,
    CONTROLLING_TERMINAL,
#if defined(__APPLE__)
    PROCESS_GROUP,
    FOREGROUND_TERMINAL,
#endif
};

struct child_failure_t
{
    std::uint32_t step  = 0;
    std::int32_t  error = 0;
};

const char* child_step_name(Child_step step);

// These run after fork and must use only async-signal-safe calls and stack storage.
[[noreturn]] void fail_child(int error_fd, Child_step step, int error);
void reset_child_signals(int error_fd, sigset_t& empty_mask);
// Uses prepare_spawn's validated map and returns the relocated error pipe.
int map_child_descriptors(
    const int*  sources,
    const int*  targets,
    std::size_t count,
    int         highest_target,
    int         error_fd);

} // namespace vnm::process_custody::detail
