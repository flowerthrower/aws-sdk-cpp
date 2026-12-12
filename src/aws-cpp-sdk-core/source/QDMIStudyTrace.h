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
            const auto now = Now();
            std::fprintf(output, "{\"event\":\"aws_sdk_trace_version\",\"build\":\"aws-sdk-cpp/1.11.946 curl timing v2\","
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
