#include "StreamLogSink.h"

#include <cassert>
#include <memory>
#include <unordered_map>
#include <utility>

#include <spdlog/pattern_formatter.h> // NOLINT

#include "LogEnumFunctions.h"

StreamLogSink::StreamLogSink(std::unique_ptr<OutputStream> stream) : _ownStream(std::move(stream)), _stream(_ownStream.get()) {
    assert(_stream);
    initFormatter();
}

StreamLogSink::StreamLogSink(OutputStream *stream): _stream(stream) {
    assert(_stream);
    initFormatter();
}

StreamLogSink::~StreamLogSink() = default;

void StreamLogSink::write(const LogCategory &category, LogLevel level, std::string_view message) {
#ifdef __3DS__
    // Every line takes some milliseconds on the SD card, and some warnings come several times per frame. So each kind is
    // only written a few times, where the kind is the message without its numbers.
    static std::unordered_map<size_t, int> seen;
    size_t kind = 0;
    for (char c : message) if (c < '0' || c > '9') kind = kind * 131 + static_cast<unsigned char>(c);
    if (seen.size() > 400 || ++seen[kind] > 3)
        return;
#endif
    spdlog::memory_buf_t formatted;
    _formatter->format(spdlog::details::log_msg(category.name(), translateLogLevel(level), message), formatted);
    _stream->write(formatted.data(), formatted.size());
    _stream->flush();
}

void StreamLogSink::initFormatter() {
    _formatter = std::make_unique<spdlog::pattern_formatter>(); // Using default formatter from spdlog.
}
