#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>

namespace minidb {

inline constexpr std::size_t PAGE_SIZE = 4096;

using PageId = std::uint64_t;
using PageData = std::array<char, PAGE_SIZE>;

class DiskManager {
public:
    explicit DiskManager(const std::string& filePath);
    ~DiskManager();

    DiskManager(const DiskManager&) = delete;
    DiskManager& operator=(const DiskManager&) = delete;

    PageId allocatePage();

    void writePage(PageId pageId, const PageData& data);
    PageData readPage(PageId pageId);

    PageId getPageCount() const;
    void flush();
    void sync();

private:
    std::fstream file_;
    PageId pageCount_ = 0;
    std::string filePath_;
};

}