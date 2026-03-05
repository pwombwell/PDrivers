#include "Core/PDriver.h"
#include "Font.h"

#include "Core/OS.h"

_kernel_oserror* DeclaredFontList::empty()
{
    DeclaredFont* node = m_head;
    m_head = nullptr;

    while (node != nullptr) {
        DeclaredFont* next = node->next;
        _kernel_oserror* err = rma_free(node);
        if (err)
            return err;
        node = next;
    }

    return nullptr;
}
