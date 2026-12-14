/**
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <thread>

namespace QDMIStudyTrace
{
inline long long Now() noexcept
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline size_t Thread() noexcept
{
    return std::hash<std::thread::id>{}(std::this_thread::get_id());
}

inline std::FILE* Stream() noexcept
{
    static std::FILE* file = []() -> std::FILE* {
        const char* path = std::getenv("QDMI_STUDY_AWS_SDK_TRACE");
        std::FILE* output = path && *path ? std::fopen(path, "a") : nullptr;
        if (output) {
            // Whole lines only: a second writer of the same file (another copy of this library, a forked
            // process) must not be able to cut a record in two.
            std::setvbuf(output, nullptr, _IOLBF, 4096);
            const auto now = Now();
            std::fprintf(output, "{\"event\":\"aws_sdk_trace_version\",\"build\":\"aws-sdk-cpp/1.11.946 curl timing v3\","
                                 "\"value\":1,\"start_ns\":%lld,\"end_ns\":%lld,\"thread\":%zu}\n",
                         now, now, Thread());
            std::fflush(output);
        }
        return output;
    }();
    return file;
}

// Hands buffered records to the operating system so that they survive a killed process.
inline void Flush() noexcept
{
    if (std::FILE* output = Stream()) {
        std::fflush(output);
    }
}

// Declared before the outermost span of a request, flushes after that span's record is written.
struct FlushOnExit
{
    FlushOnExit() noexcept = default;
    FlushOnExit(const FlushOnExit&) = delete;
    FlushOnExit& operator=(const FlushOnExit&) = delete;
    ~FlushOnExit() { Flush(); }
};

// One record per libcurl transfer: libcurl's own phase times in microseconds from the start of the
// transfer, byte counts, the number of new connections, and the server's Date header beside this
// node's UTC clock. The header is copied only if it is plain text.
inline void Transfer(const long long micros[6], const long long bytes[4], long connects, const char* serverDate) noexcept
{
    std::FILE* output = Stream();
    if (!output) {
        return;
    }
    char date[41] = "";
    if (serverDate) {
        size_t length = 0;
        bool plain = true;
        for (; serverDate[length] != '\0' && length < sizeof(date) - 1; ++length) {
            const char c = serverDate[length];
            plain = plain && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                              c == ' ' || c == ',' || c == ':' || c == '+' || c == '-');
            date[length] = c;
        }
        date[plain && serverDate[length] == '\0' ? length : 0] = '\0';
    }
    const long long unixNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const auto now = Now();
    std::fprintf(output, "{\"event\":\"curl_transfer_info\",\"start_ns\":%lld,\"end_ns\":%lld,\"thread\":%zu,\"value\":%ld,"
                         "\"unix_ns\":%lld,\"server_date\":\"%s\",\"namelookup_us\":%lld,\"connect_us\":%lld,"
                         "\"appconnect_us\":%lld,\"pretransfer_us\":%lld,\"starttransfer_us\":%lld,\"total_us\":%lld,"
                         "\"upload_bytes\":%lld,\"download_bytes\":%lld,\"request_bytes\":%lld,\"header_bytes\":%lld}\n",
                 now, now, Thread(), connects, unixNs, date, micros[0], micros[1], micros[2], micros[3], micros[4], micros[5],
                 bytes[0], bytes[1], bytes[2], bytes[3]);
}

class Span
{
public:
    explicit Span(const char* event, long long initialValue = 0) noexcept :
        value(initialValue), m_output(Stream()), m_event(event), m_start(m_output ? Now() : 0) {}
    Span(const Span&) = delete;
    Span& operator=(const Span&) = delete;
    ~Span() { Finish(); }

    void Finish() noexcept
    {
        if (m_output) {
            const auto end = Now();
            std::fprintf(m_output, "{\"event\":\"%s\",\"start_ns\":%lld,\"end_ns\":%lld,\"thread\":%zu,\"value\":%lld}\n",
                         m_event, m_start, end, Thread(), value);
            m_output = nullptr;
        }
    }

    long long value;

private:
    std::FILE* m_output;
    const char* m_event;
    long long m_start;
};
}
