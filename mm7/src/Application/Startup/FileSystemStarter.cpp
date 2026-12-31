#include "FileSystemStarter.h"

#include <memory>
#include <vector>
#include <utility>

#ifndef __3DS__
#   include "Library/FileSystem/Embedded/EmbeddedFileSystem.h"
#endif
#include "Library/FileSystem/Lowercase/LowercaseFileSystem.h"
#include "Library/FileSystem/Merging/MergingFileSystem.h"
#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/FileSystem/Native/NativeFileSystem.h"

#include "Engine/Resources/EngineFileSystem.h"

#ifndef __3DS__
CMRC_DECLARE(openenroth);
#endif

FileSystemStarter::FileSystemStarter() = default;

FileSystemStarter::~FileSystemStarter() {
    ufs = nullptr;
    dfs = nullptr;
}

void FileSystemStarter::initUserFs(bool ramFs, PathView path) {
    assert(ufs == nullptr);

    if (ramFs) {
        _userFs = std::make_unique<MemoryFileSystem>("ramfs");
    } else {
        _userFs = std::make_unique<NativeFileSystem>(path);
    }

    ufs = _userFs.get();
}

void FileSystemStarter::initDataFs(PathView path, bool pathOverridesBuiltIn) {
    assert(dfs == nullptr);

#ifdef __3DS__
    _dataEmbeddedFs = std::make_unique<NativeFileSystem>(Path("romfs:/"));
#else
    _dataEmbeddedFs = std::make_unique<EmbeddedFileSystem>(cmrc::openenroth::get_filesystem(), "embedded");
#endif
    _dataDirFs = std::make_unique<NativeFileSystem>(path);
    _dataDirLowercaseFs = std::make_unique<LowercaseFileSystem>(_dataDirFs.get());

    std::vector<const FileSystem *> baseFileSystems = {_dataDirLowercaseFs.get(), _dataEmbeddedFs.get()};
    if (!pathOverridesBuiltIn)
        std::swap(baseFileSystems[0], baseFileSystems[1]);
    _dataFs = std::make_unique<MergingFileSystem>(std::move(baseFileSystems));

    dfs = _dataFs.get();
}
