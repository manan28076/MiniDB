#include "storage/disk_manager.h"

#include <filesystem>
#include <stdexcept>
#include <cstdio>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace minidb {

DiskManager::DiskManager(const std::string& filePath) {
    filePath_ = filePath;

    std::filesystem::path path(filePath);

    if (path.has_parent_path()) {
        std::filesystem::create_directories(
            path.parent_path()
        );
    }

    if (!std::filesystem::exists(path)) {
        std::ofstream createFile(
            filePath, std::ios::binary
        );

        if (!createFile) {
            throw std::runtime_error(
                "Failed to create database file"
            );
        }
    }

    file_.open(
        filePath,
        std::ios::in |
        std::ios::out |
        std::ios::binary
    );

    if (!file_.is_open()) {
        throw std::runtime_error(
            "Failed to open database file"
        );
    }

    auto fileSize = std::filesystem::file_size(path);

    if (fileSize % PAGE_SIZE != 0) {
        throw std::runtime_error(
            "Invalid database file size"
        );
    }

    pageCount_ = fileSize / PAGE_SIZE;
}

DiskManager::~DiskManager() {
    if (file_.is_open()) {
        file_.flush();
        file_.close();
    }
}

PageId DiskManager::allocatePage() {
    PageId newPageId = pageCount_;

    PageData emptyPage{};

    file_.clear();

    file_.seekp(
        static_cast<std::streamoff>(
            newPageId * PAGE_SIZE
        ),
        std::ios::beg
    );

    file_.write(emptyPage.data(), PAGE_SIZE);
    file_.flush();

    if (!file_) {
        throw std::runtime_error(
            "Failed to allocate page"
        );
    }

    ++pageCount_;

    return newPageId;
}

void DiskManager::writePage(
    PageId pageId,
    const PageData& data
) {
    if (pageId >= pageCount_) {
        throw std::out_of_range("Invalid page ID");
    }

    file_.clear();

    file_.seekp(
        static_cast<std::streamoff>(
            pageId * PAGE_SIZE
        ),
        std::ios::beg
    );

    file_.write(data.data(), PAGE_SIZE);

    if (!file_) {
        throw std::runtime_error(
            "Failed to write page"
        );
    }
}

PageData DiskManager::readPage(PageId pageId) {
    if (pageId >= pageCount_) {
        throw std::out_of_range("Invalid page ID");
    }

    PageData data{};

    file_.clear();

    file_.seekg(
        static_cast<std::streamoff>(
            pageId * PAGE_SIZE
        ),
        std::ios::beg
    );

    file_.read(data.data(), PAGE_SIZE);

    if (!file_) {
        throw std::runtime_error(
            "Failed to read page"
        );
    }

    return data;
}

PageId DiskManager::getPageCount() const {
    return pageCount_;
}

void DiskManager::flush() {
    file_.flush();

    if (!file_) {
        throw std::runtime_error(
            "Failed to flush database file"
        );
    }
}

// Durable disk synchronization
void DiskManager::sync() {

    // Flush the existing C++ stream first
    flush();

    // Open another handle to the same file
    std::FILE* handle =
        std::fopen(filePath_.c_str(), "r+b");

    if (!handle) {
        throw std::runtime_error(
            "Unable to open database for synchronization"
        );
    }

    int result;

#ifdef _WIN32

    result = _commit(_fileno(handle));

#else

    result = ::fsync(fileno(handle));

#endif

    int closeResult = std::fclose(handle);

    if (result != 0 || closeResult != 0) {
        throw std::runtime_error(
            "Database durable synchronization failed"
        );
    }
}

} // namespace minidb