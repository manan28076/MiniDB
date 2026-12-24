#include "storage/page.h"

namespace minidb {

Page::Page(PageId pageId)
    : pageId_(pageId) {}

PageId Page::getPageId() const {
    return pageId_;
}

const PageData& Page::getData() const {
    return data_;
}

PageData& Page::getMutableData() {
    dirty_ = true;
    return data_;
}

void Page::setData(const PageData& data) {
    data_ = data;
    dirty_ = true;
}

bool Page::isDirty() const {
    return dirty_;
}

void Page::setDirty(bool dirty) {
    dirty_ = dirty;
}

void Page::reset() {
    data_.fill(0);
    dirty_ = true;
}

}