#include "DirectoryFileSystem.h"

#include <cassert>
#include <vector>
#include <memory>
#include <string>
#include <utility>

#ifdef __3DS__
#   include <3ds.h>
#endif

#include "Library/FileSystem/Interface/FileSystemException.h"

#include "Utility/Streams/FileInputStream.h"
#include "Utility/Streams/FileOutputStream.h"

DirectoryFileSystem::DirectoryFileSystem(const NativePath &root) {
    _root = root.absolute();
}

DirectoryFileSystem::~DirectoryFileSystem() = default;

bool DirectoryFileSystem::_exists(FileSystemPathView path) const {
    assert(!path.isEmpty());

    std::error_code ec;
    return std::filesystem::exists(makeBasePath(path).toStdPath(), ec); // Returns false on error.
}

FileStat DirectoryFileSystem::_stat(FileSystemPathView path) const {
    assert(!path.isEmpty());

    std::filesystem::path basePath = makeBasePath(path).toStdPath();

    std::error_code ec;
    std::filesystem::directory_entry entry(basePath, ec);
    bool isRegular = entry.is_regular_file(ec);
    bool isDirectory = !isRegular && entry.is_directory(ec);
    if (!isRegular && !isDirectory)
        return {}; // Return an empty stat on error or if it's not a file / directory.

    std::int64_t size = 0;
    if (isRegular) {
        size = std::filesystem::file_size(basePath, ec);
        if (ec)
            return {};
    }

    FileStat result;
    result.type = isRegular ? FILE_REGULAR : FILE_DIRECTORY;
    result.size = size;
    return result;}

void DirectoryFileSystem::_ls(FileSystemPathView path, std::vector<DirectoryEntry> *entries) const {
    std::filesystem::path basePath = makeBasePath(path).toStdPath();

#ifdef __3DS__
    // The loop below opens every single file to find out what it is. The system says so right away.
    if (std::string dir = basePath.string(); dir.starts_with('/')) {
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

    // Handle the known errors first.
    std::error_code ec;
    std::filesystem::directory_entry parent(basePath, ec);
    bool isParentRegular = parent.is_regular_file(ec);
    bool isParentDirectory = !isParentRegular && parent.is_directory(ec);
    if (path.isEmpty() && !isParentDirectory)
        return; // ls("") should always work.
    if (isParentRegular)
        FileSystemException::raise(this, FS_LS_FAILED_PATH_IS_FILE, path);
    if (!isParentDirectory)
        FileSystemException::raise(this, FS_LS_FAILED_PATH_DOESNT_EXIST, path);

    // Then we do the regular ls and just ignore all errors. The errors we'll get here are most likely
    // permissions-related, and we're ignoring them in stat() and exists().
    for (const std::filesystem::directory_entry &entry : std::filesystem::directory_iterator(basePath, ec)) {
        // Unfortunately, std::filesystem is retarded. We can get a directory_entry here for a dir that we don't have
        // permissions for, and which won't be stat-able. Seriously, entry.is_directory() returns true while
        // std::filesystem::exists(entry.path()) just throws. So we need to check for that.
        if (!std::filesystem::exists(entry.path(), ec))
            continue;

        bool isRegular = entry.is_regular_file(ec);
        bool isDirectory = !isRegular && entry.is_directory(ec);
        if (!isRegular && !isDirectory)
            continue;

        std::string name = entry.path().filename().string();
        if (name.find('\\') != std::string::npos)
            continue; // Files with '\\' in filename are not observable through this interface. Don't be a retard.

        DirectoryEntry &resultEntry = entries->emplace_back();
        resultEntry.name = std::move(name);
        resultEntry.type = isRegular ? FILE_REGULAR : FILE_DIRECTORY;
    }
}

Blob DirectoryFileSystem::_read(FileSystemPathView path) const {
    assert(!path.isEmpty());
    return Blob::fromFile(makeBasePath(path));
}

void DirectoryFileSystem::_write(FileSystemPathView path, const Blob &data) {
    assert(!path.isEmpty());
    NativePath basePath = makeBasePath(path);
    std::filesystem::create_directories(basePath.toStdPath().parent_path());
    FileOutputStream stream(basePath);
    stream.write(data.data(), data.size());
    stream.close();
}

std::unique_ptr<InputStream> DirectoryFileSystem::_openForReading(FileSystemPathView path) const {
    assert(!path.isEmpty());
    return std::make_unique<FileInputStream>(makeBasePath(path));
}

std::unique_ptr<OutputStream> DirectoryFileSystem::_openForWriting(FileSystemPathView path) {
    assert(!path.isEmpty());
    NativePath basePath = makeBasePath(path);
    std::filesystem::create_directories(basePath.toStdPath().parent_path());
    return std::make_unique<FileOutputStream>(basePath);
}

bool DirectoryFileSystem::_remove(FileSystemPathView path) {
    assert(!path.isEmpty());
    return std::filesystem::remove_all(makeBasePath(path).toStdPath()) > 0;
}

std::string DirectoryFileSystem::_displayPath(FileSystemPathView path) const {
    return makeBasePath(path).displayString();
}

NativePath DirectoryFileSystem::makeBasePath(FileSystemPathView path) const {
    return _root / NativePath::fromWtf8(path.string());
}
