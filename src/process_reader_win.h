#pragma once

#include "vnm_process_custody/process_pipe.h"

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace vnm::process_custody::detail {

// Byte-stream read-ahead on a borrowed pipe handle. The endpoint must close
// this reader before its owner closes the pipe; close() releases only the event.
class Overlapped_reader
{
public:
    explicit Overlapped_reader(HANDLE in_handle = nullptr)
    :
        m_handle(in_handle)
    {}

    HANDLE native() const { return m_handle; }
    HANDLE waitable() const { return m_event; }

    bool prepare(std::string* out_error)
    {
        m_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!m_event) {
            *out_error = "CreateEventW failed: error " + std::to_string(GetLastError());
            return false;
        }
        m_buffer.resize(65536);
        return true;
    }

    void start_read()
    {
        if (m_pending || m_closed || m_error != 0 || m_ready_bytes > m_consumed) {
            return;
        }
        ResetEvent(m_event);
        std::memset(&m_overlapped, 0, sizeof(m_overlapped));
        m_overlapped.hEvent = m_event;
        DWORD transferred = 0;
        if (ReadFile(m_handle, m_buffer.data(), static_cast<DWORD>(m_buffer.size()), &transferred, &m_overlapped)) {
            m_ready_bytes = transferred;
            m_consumed    = 0;
            m_closed      = transferred == 0;
            SetEvent(m_event);
            return;
        }
        const DWORD code = GetLastError();
        if (code == ERROR_IO_PENDING) {
            m_pending = true;
            return;
        }
        if (code == ERROR_BROKEN_PIPE || code == ERROR_HANDLE_EOF) {
            m_closed = true;
        }
        else {
            m_error = static_cast<int>(code);
        }
        SetEvent(m_event);
    }

    Io_result read(std::uint8_t* out_buffer, std::size_t in_capacity)
    {
        collect();
        Io_result result;
        if (m_ready_bytes > m_consumed) {
            const std::size_t count = std::min(in_capacity, m_ready_bytes - m_consumed);
            std::memcpy(out_buffer, m_buffer.data() + m_consumed, count);
            m_consumed   += count;
            result.status = Io_status::TRANSFERRED;
            result.bytes  = count;
            if (m_consumed == m_ready_bytes) {
                m_ready_bytes = 0;
                m_consumed    = 0;
                start_read();
            }
            return result;
        }
        if (m_closed) {
            result.status = Io_status::CLOSED;
            return result;
        }
        if (m_error != 0) {
            result.error = m_error;
            return result;
        }
        start_read();
        if (m_ready_bytes > m_consumed || m_closed || m_error != 0) {
            return read(out_buffer, in_capacity);
        }
        result.status = Io_status::WOULD_BLOCK;
        return result;
    }

    void close()
    {
        if (m_pending) {
            CancelIoEx(m_handle, &m_overlapped);
            DWORD transferred = 0;
            GetOverlappedResult(m_handle, &m_overlapped, &transferred, TRUE);
            m_pending = false;
        }
        m_handle = nullptr;
        if (m_event) {
            CloseHandle(m_event);
            m_event = nullptr;
        }
    }

private:
    // Collects a completed read without blocking.
    void collect()
    {
        if (!m_pending) {
            return;
        }
        DWORD transferred = 0;
        if (GetOverlappedResult(m_handle, &m_overlapped, &transferred, FALSE)) {
            m_pending     = false;
            m_ready_bytes = transferred;
            m_consumed    = 0;
            m_closed      = transferred == 0;
            return;
        }
        const DWORD code = GetLastError();
        if (code == ERROR_IO_INCOMPLETE) {
            return;
        }
        m_pending = false;
        if (code == ERROR_BROKEN_PIPE || code == ERROR_HANDLE_EOF) {
            m_closed = true;
        }
        else {
            m_error = static_cast<int>(code);
        }
    }

    HANDLE                   m_handle      = nullptr;
    HANDLE                   m_event       = nullptr;
    OVERLAPPED               m_overlapped{};
    std::vector<std::uint8_t> m_buffer;
    std::size_t              m_ready_bytes = 0;
    std::size_t              m_consumed    = 0;
    bool                     m_pending     = false;
    bool                     m_closed      = false;
    int                      m_error       = 0;
};

} // namespace vnm::process_custody::detail
