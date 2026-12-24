#pragma once

#include "storage/disk_manager.h"

namespace minidb {

class Page {
public:
    explicit Page(PageId pageId = 0);

    PageId getPageId() const;

    const PageData& getData() const;
    PageData& getMutableData();

    void setData(const PageData& data);

    bool isDirty() const;
    void setDirty(bool dirty);

    void reset();

private:
    PageId pageId_;
    PageData data_{};
    bool dirty_ = false;
};

}