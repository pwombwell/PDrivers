#include "PDriver.h"
#include "UserRectangle.h"

#include "Core/OS.h"
#include "Core/Workspace.h"

void UserRectangleList::addTail(UserRectangle* rect)
{
    if (m_head == nullptr) {
        m_head = rect;
        return;
    }

    UserRectangle* tail = m_head;
    while (tail->nextrectangle != nullptr)
        tail = tail->nextrectangle;

    tail->nextrectangle = rect;
}

_kernel_oserror* UserRectangleList::empty()
{
    UserRectangle* rect = m_head;
    m_head = nullptr;

    while (rect != nullptr) {
        UserRectangle* next = rect->nextrectangle;
        _kernel_oserror* err = rma_free(rect);
        if (err)
            return err;
        rect = next;
    }

    return nullptr;
}
