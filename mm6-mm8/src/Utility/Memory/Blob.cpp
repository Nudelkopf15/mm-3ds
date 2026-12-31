#include "Blob.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <string>
#include <memory>
#include <utility>
#include <filesystem>

#ifndef __3DS__
#include <mio/mmap.hpp>
#endif

#include "Utility/Streams/FileInputStream.h"
#include "Utility/Exception.h"

#include "FreeDeleter.h"

struct LazyFile {
    FILE *file = nullptr;
    std::string path;

    ~LazyFile() {
        if (file)
            fclose(file);
    }
};

Blob Blob::lazyFile(const char *path, size_t size) {
    std::shared_ptr<LazyFile> lazy = std::make_shared<LazyFile>();
    lazy->path = path;
    lazy->file = fopen(path, "rb");
    if (!lazy->file)
        return Blob();
    setvbuf(lazy->file, nullptr, _IONBF, 0); // We always read whole regions, a buffer would only cost memory.

    Blob result;
    result._size = size;
    result._lazy = std::move(lazy);
    return result;
}

void Blob::load() const {
    std::unique_ptr<void, FreeDeleter> memory(malloc(_size));
    if (!memory)
        throw Exception("Not enough memory to read {} bytes from '{}'", _size, _lazy->path);
    if (fseek(_lazy->file, static_cast<long>(_lazyOffset), SEEK_SET) != 0 || fread(memory.get(), 1, _size, _lazy->file) != _size)
        throw Exception("Couldn't read {} bytes at offset {} from '{}'", _size, _lazyOffset, _lazy->path);
    _data = memory.get();
    _state = std::shared_ptr<void>(memory.release(), FreeDeleter());
}

Blob Blob::subBlob(size_t offset, size_t size) const {
    if (offset >= _size || size == 0)
        return Blob();

    Blob result;
    result._size = std::min(size, _size - offset);
    if (_lazy && !_data) {
        result._lazy = _lazy;
        result._lazyOffset = _lazyOffset + offset;
        return result;
    }
    result._data = static_cast<const char *>(_data) + offset;
    result._state = _state;
    return result;
}

Blob Blob::fromMalloc(const void *data, size_t size) {
    if (!data)
        return Blob();

    Blob result;
    result._data = data;
    result._size = size;
    result._state = std::shared_ptr<void>(const_cast<void *>(data), FreeDeleter());
    return result;
}

Blob Blob::fromFile(const NativePath &path) {
    std::string displayString = path.absolute().displayString(); // Absolute, so that it's still meaningful in logs.

    // On Mac mapping an empty file throws, so we need to provide a workaround.
    std::error_code error;
    uintmax_t size = std::filesystem::file_size(path.toStdPath(), error);
    if (!error && size == 0)
        return Blob().withDisplayPath(displayString);

#ifdef __3DS__
    // There's no mmap, and not enough memory for the big archives either.
    if (error)
        throw std::system_error(error, displayString);
    Blob lazy = lazyFile(path.toStdPath().c_str(), size);
    if (!lazy)
        throw std::system_error(errno, std::generic_category(), displayString);
    return lazy.withDisplayPath(displayString);
#else
    // native() is a wchar_t string on Windows, so a WTF-16 name is passed as-is. Throws std::system_error if the
    // file doesn't exist.
    std::shared_ptr<mio::mmap_source> mmap;
    try {
        mmap = std::make_shared<mio::mmap_source>(path.toStdPath().native());
    } catch (const std::system_error &e) {
        // mio doesn't fill in the path component for std::system_error, so we need to do this ourselves.
        throw std::system_error(e.code(), displayString);
    }

    Blob result;
    result._data = mmap->data();
    result._size = mmap->size();
    result._state = std::move(mmap);
    result._displayPath = std::move(displayString);
    return result;
#endif
}

Blob Blob::fromString(std::string string) {
    if (string.empty())
        return Blob();

    std::shared_ptr<std::string> state = std::make_shared<std::string>(std::move(string));

    Blob result;
    result._data = state->data();
    result._size = state->size();
    result._state = std::move(state);
    return result;
}

Blob Blob::copy(const void *data, size_t size) { // NOLINT: this is not std::copy
    if (size == 0)
        return Blob();

    std::unique_ptr<void, FreeDeleter> memory(malloc(size)); // We don't handle allocation failures.
    memcpy(memory.get(), data, size);
    return fromMalloc(std::move(memory), size);
}

Blob Blob::copy(const Blob &other) { // NOLINT: this is not std::copy.
    return copy(other.data(), other.size()).withDisplayPath(other.displayPath()); // NOLINT: seriously, this is not std::copy.
}

Blob Blob::view(const void *data, size_t size) {
    Blob result;
    result._data = data;
    result._size = size;
    // state is empty!
    return result;
}

Blob Blob::view(std::string_view data) {
    return view(data.data(), data.size());
}

Blob Blob::read(FILE *file, size_t size) {
    if (size == 0)
        return Blob();

    std::unique_ptr<void, FreeDeleter> memory(malloc(size));

    size_t read = fread(memory.get(), size, 1, file);
    if (read != 1)
        throw Exception("Failed to read {} bytes from file", size);

    return fromMalloc(std::move(memory), size);
}

Blob Blob::read(InputStream *stream, size_t size) {
    if (size == 0)
        return Blob();

    std::unique_ptr<void, FreeDeleter> memory(malloc(size));
    stream->readOrFail(memory.get(), size);
    return fromMalloc(std::move(memory), size).withDisplayPath(stream->displayPath());
}

Blob Blob::concat(const Blob &l, const Blob &r) {
    size_t lsize = l.size();
    size_t rsize = r.size();
    if (lsize == 0 && rsize == 0) {
        return Blob();
    } else if (lsize == 0) {
        return Blob::share(r);
    } else if (rsize == 0) {
        return Blob::share(l);
    }

    std::unique_ptr<void, FreeDeleter> memory(malloc(lsize + rsize));

    memcpy(memory.get(), l.data(), lsize);
    memcpy(static_cast<char *>(memory.get()) + lsize, r.data(), rsize);

    return fromMalloc(std::move(memory), lsize + rsize);
}

Blob Blob::share(const Blob &other) {
    Blob result;
    result._data = other._data;
    result._size = other._size;
    result._state = other._state;
    result._lazy = other._lazy;
    result._lazyOffset = other._lazyOffset;
    result._displayPath = other._displayPath;
    return result;
}

Blob Blob::custom(const void *data, size_t size, std::shared_ptr<void> state) {
    Blob result;
    result._data = data;
    result._size = size;
    result._state = std::move(state);
    return result;
}
