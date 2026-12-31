#include "Fs.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#ifdef __3DS__
#   include <3ds.h>
#else
#   include <mio/mmap.hpp>
#endif

#include "Utility/Exception.h"
#include "Utility/System/FileHandle.h"

[[noreturn]] static void throwError(std::string_view action, PathView path, std::error_code ec) {
    Exception::throwFromErrorCode(ec, fmt::format("Couldn't {} '{}'", action, path.displayString()));
}

[[noreturn]] static void throwEmptyPathError(std::string_view action) {
    throwError(action, PathView(), std::make_error_code(std::errc::invalid_argument));
}

static std::filesystem::path toStdPath(PathView path) {
    return std::filesystem::path(path.native()); // A wchar_t string on Windows, so no C locale conversion.
}

static Path fromStdPath(const std::filesystem::path &path) {
    return Path::fromNative(path.native());
}

bool fs::exists(PathView path) noexcept {
    if (path.isEmpty())
        return false;

    std::error_code ec;
    return std::filesystem::exists(toStdPath(path), ec); // Returns false on error.
}

FileStat fs::stat(PathView path) noexcept {
    if (path.isEmpty())
        return {};

    std::filesystem::path stdPath = toStdPath(path);

    std::error_code ec;
    std::filesystem::directory_entry entry(stdPath, ec);
    bool isRegular = entry.is_regular_file(ec);
    bool isDirectory = !isRegular && entry.is_directory(ec);
    if (!isRegular && !isDirectory)
        return {};

    std::int64_t size = -1; // TODO(captainurist): agree with `FileHandle::size()`, which gives -1 for files in `/proc`, since most report a size of 0.
    if (isRegular) {
        size = entry.file_size(ec); // Cached in the entry on Windows, so no second syscall there.
        if (ec)
            return {};
    }

    return FileStat(isRegular ? FILE_REGULAR : FILE_DIRECTORY, size);
}

PathView fs::walk(PathView path, PathView *tail) noexcept {
    std::string_view lastSegment;
    for (std::string_view segment : path.split()) {
        if (!exists(path.headAt(segment))) {
            if (tail)
                *tail = path.tailAt(segment);
            return path.headBefore(segment);
        }
        lastSegment = segment;
    }

    if (tail)
        *tail = {};
    return path.headAt(lastSegment); // TODO(captainurist): this drops a trailing slash, so "file.txt/" walks to an existing "file.txt", while `exists` refuses it on POSIX.
}

std::vector<DirectoryEntry> fs::ls(PathView path) {
    std::vector<DirectoryEntry> result;
    ls(path, &result);
    return result;
}

void fs::ls(PathView path, std::vector<DirectoryEntry> *entries) {
    if (path.isEmpty())
        throwEmptyPathError("list");

#ifdef __3DS__
    // The loop below opens every single file to find out what it is. The system says so right away.
    if (std::string dir = toStdPath(path).string(); dir.starts_with('/')) {
        while (dir.size() > 1 && dir.ends_with('/')) dir.pop_back();
        std::vector<u16> wide(dir.size() + 1);
        ssize_t units = utf8_to_utf16(wide.data(), reinterpret_cast<const uint8_t *>(dir.c_str()), dir.size());
        FS_Archive archive;
        Handle handle;
        if (units > 0 && R_SUCCEEDED(FSUSER_OpenArchive(&archive, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, "")))) {
            wide[units] = 0;
            FS_Path name = {PATH_UTF16, u32(units + 1) * 2, wide.data()};
            bool ok = R_SUCCEEDED(FSUSER_OpenDirectory(&handle, archive, name));
            if (ok) {
                std::vector<FS_DirectoryEntry> part(16);
                u32 count = 0;
                while (R_SUCCEEDED(FSDIR_Read(handle, &count, part.size(), part.data())) && count) {
                    for (u32 i = 0; i < count; i++) {
                        uint8_t text[0x106 * 3 + 1];
                        ssize_t length = utf16_to_utf8(text, part[i].name, sizeof(text) - 1);
                        if (length > 0)
                            entries->emplace_back(std::string(reinterpret_cast<char *>(text), length), part[i].attributes & FS_ATTRIBUTE_DIRECTORY ? FILE_DIRECTORY : FILE_REGULAR);
                    }
                }
                FSDIR_Close(handle);
            }
            FSUSER_CloseArchive(archive);
            if (ok)
                return;
        }
    }
#endif

    std::error_code walkEc;
    std::filesystem::directory_iterator pos(toStdPath(path), walkEc);
    std::filesystem::directory_iterator end;
    if (walkEc) {
        if (stat(path).type == FILE_DIRECTORY)
            return; // Exists but can't be opened, e.g. no permissions.
        throwError("list", path, walkEc);
    }

    // Errors past this point are ignored. They're most likely permissions-related, and `stat` and `exists` ignore
    // them too. `operator++` is the throwing overload, so the loop calls `increment` with an `error_code`.
    std::error_code ec;
    for (; !walkEc && pos != end; pos.increment(walkEc)) {
        const std::filesystem::directory_entry &entry = *pos;

        // We can get a directory_entry for a dir that we don't have permissions for, and which won't be stat-able.
        // Then entry.is_directory() returns true while std::filesystem::exists(entry.path()) throws.
        if (!std::filesystem::exists(entry.path(), ec))
            continue;

        bool isRegular = entry.is_regular_file(ec);
        bool isDirectory = !isRegular && entry.is_directory(ec);
        if (!isRegular && !isDirectory)
            continue;

        entries->emplace_back(fromStdPath(entry.path().filename()).str(),
                              isRegular ? FILE_REGULAR : FILE_DIRECTORY);
    }
}

Blob fs::read(PathView path) {
    if (path.isEmpty())
        throwEmptyPathError("read");

    std::string displayPath = fs::absolute(path).displayString(); // Absolute, so that it's still meaningful in logs.

    // On Mac mapping an empty file fails, so empty files don't get mapped.
    // TODO(captainurist): most files in `/proc` report a size of 0 whatever they hold, so they read as empty here.
    //                     `FileHandle::size()` has a workaround for them, read such files through `FileHandle`.
    if (FileStat stat = fs::stat(path); stat.type == FILE_REGULAR && stat.size == 0)
        return Blob().withDisplayPath(displayPath);

#ifdef __3DS__
    // No memory mapping on 3DS, and game archives are larger than all of its memory.
    FileStat fileStat = fs::stat(path);
    Blob result = Blob::lazyFile(std::string(path.native()).c_str(), fileStat.size > 0 ? fileStat.size : 0);
    if (!result)
        throwError("read", path, std::make_error_code(std::errc::no_such_file_or_directory));
    return result.withDisplayPath(displayPath);
#else
    // TODO(captainurist): in a 32-bit build mio truncates the file size to `size_t`, so only a part of a file over
    //                     4 GiB is returned. Throw instead.
    std::error_code ec;
    std::shared_ptr<mio::mmap_source> mmap = std::make_shared<mio::mmap_source>();
    mmap->map(path.native(), ec); // `native()` is a `wchar_t` string on Windows, so a WTF-16 name is passed as-is.
    if (ec)
        throwError("read", path, ec);

    return Blob::custom(mmap->data(), mmap->size(), mmap).withDisplayPath(displayPath);
#endif
}

void fs::write(PathView path, const Blob &data) {
    if (path.isEmpty())
        throwEmptyPathError("write");

    if (PathView parent = path.parent(); !parent.isEmpty())
        fs::mkdirs(parent);

    FileHandle file;
    if (auto result = file.openForWriting(path); !result)
        throwError("write", path, result.error());
    if (auto result = file.write(data.data(), data.size()); !result)
        throwError("write", path, result.error());
    if (auto result = file.close(); !result)
        throwError("write", path, result.error());
}

bool fs::remove(PathView path) {
    if (path.isEmpty())
        return false;

    std::error_code ec;
    std::uintmax_t removed = std::filesystem::remove_all(toStdPath(path), ec);
    if (ec)
        throwError("remove", path, ec);
    return removed > 0;
}

void fs::mkdirs(PathView path) {
    if (path.isEmpty())
        throwEmptyPathError("create");

    if (fs::stat(path).type == FILE_DIRECTORY) // MSVC's `create_directories` fails with access denied on a drive root, which always exists.
        return;

    std::error_code ec;
    std::filesystem::create_directories(toStdPath(path), ec);
    if (ec)
        throwError("create", path, ec);
}

Path fs::cwd() {
    std::error_code ec;
    std::filesystem::path result = std::filesystem::current_path(ec);
    if (ec)
        Exception::throwFromErrorCode(ec, "Couldn't get the current directory");
    return fromStdPath(result);
}

Path fs::tmp() {
    std::error_code ec;
    std::filesystem::path result = std::filesystem::temp_directory_path(ec);
    if (ec)
        Exception::throwFromErrorCode(ec, "Couldn't get the temp directory");
    return fromStdPath(result);
}

Path fs::absolute(PathView path) {
    if (path.isEmpty())
        throwEmptyPathError("resolve");

#ifdef __3DS__
    if (path.displayString().find(":/") != std::string::npos)
        return Path(path); // Device paths like `romfs:/` are always absolute.
#endif

    std::error_code ec;
    std::filesystem::path result = std::filesystem::absolute(toStdPath(path), ec);
    if (ec)
        throwError("resolve", path, ec);
    return fromStdPath(result);
}
