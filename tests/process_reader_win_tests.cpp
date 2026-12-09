#include "vnm_process_custody/process_channel.h"
#include "vnm_process_custody/process_pipe.h"
#include "../src/process_reader_win.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace custody = vnm::process_custody;

namespace {

constexpr int k_wait_ms = 5000;
using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;

bool check(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
    }
    return condition;
}

bool create_pair(custody::Readable_pipe* reader, custody::Writable_pipe* writer, std::string* error)
{
    return custody::create_pipe(reader, writer, error);
}

bool create_pair(custody::Stream_channel* reader, custody::Stream_channel* writer, std::string* error)
{
    return custody::Stream_channel::create_pair(reader, writer, error);
}

template <typename Reader, typename Writer>
bool open_pair(Reader& reader, Writer& writer)
{
    std::string error;
    if (!create_pair(&reader, &writer, &error) || !writer.prepare_for_owner(&error)) {
        std::fprintf(stderr, "FAIL: create/prepare native pair: %s\n", error.c_str());
        return false;
    }
    return true;
}

template <typename Reader>
bool prepare_reader(Reader& reader)
{
    std::string error;
    if (!reader.prepare_for_owner(&error)) {
        std::fprintf(stderr, "FAIL: prepare native reader: %s\n", error.c_str());
        return false;
    }
    return true;
}

bool readable(HANDLE event, bool expected, int timeout_ms)
{
    custody::Wait_entry entry;
    entry.handle    = event;
    entry.want_read = true;
    int error = 0;
    const int count = custody::wait_ready(&entry, 1, timeout_ms, &error);
    const bool ok = count == (expected ? 1 : 0) && entry.readable == expected;
    if (!ok) {
        std::fprintf(stderr, "FAIL: read readiness: expected=%d count=%d readable=%d error=%d\n",
            expected, count, entry.readable, error);
    }
    return ok;
}

std::vector<std::uint8_t> payload(std::uint8_t seed)
{
    std::vector<std::uint8_t> bytes(257);
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        bytes[index] = (std::uint8_t)(seed + index);
    }
    return bytes;
}

HANDLE write_waitable(const custody::Writable_pipe& writer)  { return writer.waitable(); }
HANDLE write_waitable(const custody::Stream_channel& writer) { return writer.write_waitable(); }

template <typename Writer>
bool write_bytes(Writer& writer, const std::vector<std::uint8_t>& bytes)
{
    const auto submitted = writer.begin_write(bytes.data(), bytes.size());
    if (submitted.status == custody::Write_submission_status::TRANSFERRED) {
        return check(submitted.bytes == bytes.size(), "native write transfers the payload");
    }
    if (!check(submitted.status == custody::Write_submission_status::PENDING,
        "native write is accepted"))
    {
        return false;
    }
    if (!check(WaitForSingleObject(write_waitable(writer), k_wait_ms) == WAIT_OBJECT_0,
        "pending write completes"))
    {
        return false;
    }
    const auto completed = writer.complete_write(submitted.ticket);
    return check(completed.status == custody::Io_status::TRANSFERRED && completed.bytes == bytes.size(),
        "pending write transfers the payload");
}

template <typename Reader>
bool read_payload(Reader& reader, const std::vector<std::uint8_t>& expected)
{
    std::array<std::uint8_t, 17> buffer{};
    std::size_t offset = 0;
    while (offset < expected.size()) {
        if (!readable(reader.waitable(), true, k_wait_ms)) {
            return false;
        }
        const auto result = reader.read(buffer.data(), buffer.size());
        const auto count  = std::min(buffer.size(), expected.size() - offset);
        if (!check(result.status == custody::Io_status::TRANSFERRED && result.bytes == count,
            "partial read reports exactly the bytes copied") ||
            !check(std::equal(buffer.begin(), buffer.begin() + count, expected.begin() + offset),
                "partial reads preserve byte order and contents"))
        {
            return false;
        }
        offset += result.bytes;
        if (offset < expected.size() && !readable(reader.waitable(), true, 0)) {
            return false;
        }
    }
    return true;
}

template <typename Reader>
bool empty_read(Reader& reader)
{
    std::uint8_t byte = 0;
    const auto result = reader.read(&byte, 1);
    return check(result.status == custody::Io_status::WOULD_BLOCK && result.bytes == 0,
        "an empty connected pipe read does not block") && readable(reader.waitable(), false, 0);
}

template <typename Reader, typename Writer>
bool reads_and_eof()
{
    Reader reader;
    Writer writer;
    const auto queued = payload(11);
    if (!open_pair(reader, writer) || !write_bytes(writer, queued) || !prepare_reader(reader)) {
        return false;
    }
    // Prequeued bytes may still complete asynchronously on an overlapped pipe.
    if (!readable(reader.waitable(), true, k_wait_ms) ||
        !read_payload(reader, queued) || !empty_read(reader))
    {
        return false;
    }
    const auto pending = payload(29);
    if (!write_bytes(writer, pending) || !read_payload(reader, pending) || !empty_read(reader)) {
        return false;
    }
    const auto final = payload(53);
    if (!write_bytes(writer, final) || !readable(reader.waitable(), true, k_wait_ms)) {
        return false;
    }
    writer.close();
    if (!read_payload(reader, final) || !readable(reader.waitable(), true, k_wait_ms)) {
        return false;
    }
    std::uint8_t byte = 0;
    for (int attempt = 0; attempt < 2; ++attempt) {
        const auto result = reader.read(&byte, 1);
        if (!check(result.status == custody::Io_status::CLOSED && result.bytes == 0 && result.error == 0,
            "peer closure follows buffered data and remains observable") ||
            !readable(reader.waitable(), true, 0))
        {
            return false;
        }
    }
    return true;
}

template <typename Reader, typename Writer>
bool cancelled_read()
{
    Reader reader;
    Writer writer;
    if (!open_pair(reader, writer) || !prepare_reader(reader) || !empty_read(reader)) {
        return false;
    }
    // The peer remains open and sends nothing, so this cancels the outstanding read.
    if (!check(CancelIoEx(reader.native(), nullptr) != FALSE, "cancel the pending native read") ||
        !readable(reader.waitable(), true, k_wait_ms))
    {
        return false;
    }
    std::uint8_t byte = 0;
    for (int attempt = 0; attempt < 2; ++attempt) {
        const auto result = reader.read(&byte, 1);
        if (!check(result.status == custody::Io_status::FAILED && result.bytes == 0 &&
                result.error == ERROR_OPERATION_ABORTED,
            "a cancelled read preserves its native error") ||
            !readable(reader.waitable(), true, 0))
        {
            return false;
        }
    }
    return true;
}

template <typename Reader, typename Writer>
bool pending_lifetime(bool explicit_close)
{
    Writer writer;
    {
        Reader reader;
        if (!open_pair(reader, writer) || !prepare_reader(reader) || !empty_read(reader)) {
            return false;
        }
        if (explicit_close) {
            reader.close();
            if (!check(!reader.valid() && reader.native() == nullptr && reader.waitable() == nullptr,
                "close retires the reader and its waitable"))
            {
                return false;
            }
            Handle sentinel(CreateEventW(nullptr, TRUE, FALSE, nullptr), &CloseHandle);
            if (!check(sentinel != nullptr, "create a handle after reader retirement")) {
                return false;
            }
            reader.close();
            if (!check(SetEvent(sentinel.get()) && WaitForSingleObject(sentinel.get(), 0) == WAIT_OBJECT_0,
                "repeated close preserves a subsequently allocated handle"))
            {
                return false;
            }
        }
        // The writer outlives this scope: destruction must cancel, not wait for EOF.
    }
    return check(custody::native_handle_is_open(writer.native()),
        "reader retirement preserves the peer handle");
}

bool borrowed_handle()
{
    custody::Readable_pipe owner;
    custody::Writable_pipe writer;
    if (!open_pair(owner, writer)) {
        return false;
    }
    custody::detail::Overlapped_reader reader(owner.native());
    std::string error;
    if (!reader.prepare(&error)) {
        std::fprintf(stderr, "FAIL: prepare borrowed reader: %s\n", error.c_str());
        return false;
    }
    reader.start_read();
    std::uint8_t byte = 0;
    const auto pending = reader.read(&byte, 1);
    bool ok = check(pending.status == custody::Io_status::WOULD_BLOCK,
        "borrowed reader arms a pending read");
    reader.close();
    reader.close();
    ok &= check(reader.native() == nullptr && reader.waitable() == nullptr,
        "borrowed reader retires its references");
    ok &= check(custody::native_handle_is_open(owner.native()),
        "borrowed reader close leaves the pipe owned by its endpoint");
    const auto bytes = payload(71);
    return ok && prepare_reader(owner) && write_bytes(writer, bytes) && read_payload(owner, bytes);
}

bool run_case(std::string_view name)
{
    using Pipe   = custody::Readable_pipe;
    using Writer = custody::Writable_pipe;
    using Stream = custody::Stream_channel;

    if (name == "pipe_reads")         { return reads_and_eof<Pipe, Writer>();          }
    if (name == "stream_reads")       { return reads_and_eof<Stream, Stream>();        }
    if (name == "pipe_error")         { return cancelled_read<Pipe, Writer>();         }
    if (name == "stream_error")       { return cancelled_read<Stream, Stream>();       }
    if (name == "pipe_close")         { return pending_lifetime<Pipe, Writer>(true);    }
    if (name == "stream_close")       { return pending_lifetime<Stream, Stream>(true);  }
    if (name == "pipe_destruction")   { return pending_lifetime<Pipe, Writer>(false);   }
    if (name == "stream_destruction") { return pending_lifetime<Stream, Stream>(false); }
    if (name == "borrowed_handle")    { return borrowed_handle();                      }
    return check(false, "recognized reader fixture name");
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fprintf(stderr, "Expected one reader fixture name.\n");
        return 1;
    }
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    // Fail on a duplicated CloseHandle even when its caller ignores the API result.
    PROCESS_MITIGATION_STRICT_HANDLE_CHECK_POLICY policy{};
    policy.RaiseExceptionOnInvalidHandleReference = 1;
    policy.HandleExceptionsPermanentlyEnabled     = 1;
    if (!check(SetProcessMitigationPolicy(ProcessStrictHandleCheckPolicy, &policy, sizeof(policy)) != FALSE,
        "enable native invalid-handle exceptions"))
    {
        return 1;
    }
    DWORD before = 0;
    DWORD after  = 0;
    if (!check(GetProcessHandleCount(GetCurrentProcess(), &before) != FALSE, "measure initial handles")) {
        return 1;
    }
    const bool passed = run_case(argv[1]);
    const bool counted = check(GetProcessHandleCount(GetCurrentProcess(), &after) != FALSE,
        "measure final handles");
    const bool released = check(counted && before == after, "reader fixture releases every native handle");
    std::fprintf(stderr, "%s: %s (handles before=%lu after=%lu; strict handle checking enabled)\n",
        argv[1], passed && released ? "PASS" : "FAIL", before, after);
    return passed && released ? 0 : 1;
}
