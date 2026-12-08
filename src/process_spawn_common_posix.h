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

// Private receipt from a forked child to the parent that created it.
enum class Child_step : std::uint32_t
{
    SETSID = 1,
    SIGNALS,
    MOVE_ERROR_PIPE,
    DUPLICATE_SOURCE,
    PLACE_DESCRIPTOR,
    CLOSE_UNLISTED,
    CLOSE_RANGE,
    CHDIR,
    EXECVE,
    CONTROLLING_TERMINAL,
    PROCESS_GROUP,
    FOREGROUND_TERMINAL,
};

struct child_failure_t
{
    std::uint32_t step  = 0;
    std::int32_t  error = 0;
};

const char* child_step_name(Child_step in_step);

// Called after fork: only async-signal-safe operations and stack storage.
[[noreturn]] void fail_child(int in_error_fd, Child_step in_step, int in_error);
void reset_child_signals(int in_error_fd, sigset_t& out_empty_mask);
int remap_child_descriptors(
    const int*  in_sources,
    const int*  in_targets,
    std::size_t in_count,
    int         in_highest_target,
    int         in_error_fd);
void close_unlisted_child_descriptors(
    const int*  in_targets,
    std::size_t in_count,
    int         in_highest_target,
    int         in_error_fd);

} // namespace vnm::process_custody::detail
