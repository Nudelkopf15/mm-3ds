#include "StackTrace.h"

#include <cstdio>
#include <string>

#if !defined(__ANDROID__) && !defined(__3DS__)
#   include <cpptrace/cpptrace.hpp>
#endif

#include "Utility/String/Format.h"

#if defined(__ANDROID__) || defined(__3DS__)

std::string stackTraceToString() {
    return "Stack traces not supported on this platform...";
}

#else

std::string stackTraceToString() {
    return cpptrace::generate_trace(0, detail::MAX_TRACE_DEPTH).to_string();
}

#endif

void printStackTrace(FILE *stream) {
    fmt::println(stream, "{}", stackTraceToString());
}
