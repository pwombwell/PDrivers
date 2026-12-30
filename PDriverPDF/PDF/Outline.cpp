#include "Core/PDriver.h"
#include "Outline.h"

#include "PDriverPDF/JobWS.h"
#include "PDriverPDF/Private.h"

#include <string.h>

namespace PDF {

static uint32_t nextUTF8(const char*& text, const char* end)
{
    const uint32_t first = uint8_t(*text++);
    if (first < 0x80)
        return first;
    if (first < 0xc2 || first > 0xf4)
        return 0xfffd;

    const unsigned extra = first < 0xe0 ? 1 : (first < 0xf0 ? 2 : 3);
    uint32_t code = first & (0x7f >> (extra + 1));
    for (unsigned i = 0; i < extra; ++i) {
        if (text == end || (uint8_t(*text) & 0xc0) != 0x80)
            return 0xfffd;
        code = (code << 6) | (uint8_t(*text++) & 0x3f);
    }

    const uint32_t minimum[] = { 0, 0x80, 0x800, 0x10000 };
    if (code < minimum[extra] || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
        return 0xfffd;
    return code;
}

static MyError writeUTF16Word(Output& output, uint32_t code)
{
    MyError err = output.hex(uint8_t(code >> 8));
    if (err)
        return err;
    return output.hex(uint8_t(code));
}

static MyError writeTitle(Output& output, const char* text, size_t length)
{
    // PDF 1.4 uses UTF-16BE with a BOM for Unicode text strings.
    MyError err = output.str(" /Title <feff");
    if (err)
        return err;
    const char* end = text + length;
    while (text != end) {
        uint32_t code = nextUTF8(text, end);
        if (code > 0xffff) {
            code -= 0x10000;
            if ((err = writeUTF16Word(output, 0xd800 + (code >> 10))) != nullptr)
                return err;
            code = 0xdc00 + (code & 0x3ff);
        }
        if ((err = writeUTF16Word(output, code)) != nullptr)
            return err;
    }
    return output.str('>');
}

static MyError writeRef(Output& output, const char* key, ObjectId object)
{
    if (object.value() == 0)
        return nullptr;
    MyError err = output.str(key);
    if (err)
        return err;
    if ((err = output.num(object.value())) != nullptr)
        return err;
    return output.str(" 0 R");
}

struct OutlineChildren {
    OutlineChildren() : m_count(0) {}

    MyError write(Output& output, int32_t count) const;

    ObjectId m_first;
    ObjectId m_last;
    int32_t  m_count;
};

MyError OutlineChildren::write(Output& output, int32_t count) const
{
    if (m_count == 0)
        return nullptr;
    MyError err;
    if ((err = writeRef(output, " /First ", m_first)) != nullptr)
        return err;
    if ((err = writeRef(output, " /Last ", m_last)) != nullptr)
        return err;
    if ((err = output.str(" /Count ")) != nullptr)
        return err;
    return output.num(count);
}

class OutlineEntry
{
public:
    OutlineEntry(uint32_t id, uint32_t parentId, uint32_t order);
    ~OutlineEntry() { delete[] m_title; }

    MyError write(JobWS& job) const;

    uint32_t m_id;
    uint32_t m_parentId;
    uint32_t m_order;
    size_t   m_titleLength;
    char*    m_title;

    OutlineEntry* m_next;
    OutlineEntry* m_nextPending;
    bool   m_queued;

    Destination  m_destination;
    ObjectId     m_object;
    ObjectId     m_parentObject;
    OutlineEntry*       m_parent;
    OutlineEntry*       m_visitedBy;
    OutlineEntry*       m_previousSibling;
    OutlineEntry*       m_nextSibling;
    OutlineEntry*       m_lastChild;
    OutlineChildren m_children;
};

OutlineEntry::OutlineEntry(uint32_t id, uint32_t parentId, uint32_t order)
    : m_id(id)
    , m_parentId(parentId)
    , m_order(order)
    , m_titleLength(0)
    , m_title(nullptr)
    , m_next(nullptr)
    , m_nextPending(nullptr)
    , m_queued(false)
    , m_parent(nullptr)
    , m_visitedBy(nullptr)
    , m_previousSibling(nullptr)
    , m_nextSibling(nullptr)
    , m_lastChild(nullptr)
{}

MyError OutlineEntry::write(JobWS& job) const
{
    Output& output = job.output();
    MyError err;
    if ((err = pdf_begin_obj(job, m_object)) != nullptr)
        return err;
    if ((err = output.str("<<")) != nullptr)
        return err;
    if ((err = writeTitle(output, m_title, m_titleLength)) != nullptr)
        return err;
    if ((err = writeRef(output, " /Parent ", m_parentObject)) != nullptr)
        return err;
    if (m_previousSibling != nullptr) {
        if ((err = writeRef(output, " /Prev ", m_previousSibling->m_object)) != nullptr)
            return err;
    }
    if (m_nextSibling != nullptr) {
        if ((err = writeRef(output, " /Next ", m_nextSibling->m_object)) != nullptr)
            return err;
    }
    // Children start collapsed, so only the immediate children would become visible.
    if ((err = m_children.write(output, -m_children.m_count)) != nullptr)
        return err;
    if ((err = output.str(" /Dest ")) != nullptr)
        return err;
    if ((err = m_destination.write(output)) != nullptr)
        return err;
    if ((err = output.str(" >>\n")) != nullptr)
        return err;
    return pdf_end_obj(output);
}

Outline::Outline()
    : m_entries(nullptr)
    , m_pending(nullptr)
{}

Outline::~Outline()
{
    while (m_entries != nullptr) {
        OutlineEntry* entry = m_entries;
        m_entries = entry->m_next;
        delete entry;
    }
}

OutlineEntry* Outline::find(uint32_t id) const
{
    if (id != 0) {
        for (OutlineEntry* entry = m_entries; entry != nullptr; entry = entry->m_next) {
            if (entry->m_id == id)
                return entry;
        }
    }
    return nullptr;
}

MyError Outline::add(uint32_t id, uint32_t parentId, uint32_t order, const char* title,
                     const Rect<Point>* destinationBox)
{
    OutlineEntry* entry = find(id);
    if (entry == nullptr) {
        entry = new OutlineEntry(id, parentId, order);
        if (entry == nullptr)
            return MyError::OOM();
        entry->m_titleLength = strlen(title);
        entry->m_title = new char[entry->m_titleLength];
        if (entry->m_title == nullptr) {
            delete entry;
            return MyError::OOM();
        }
        memcpy(entry->m_title, title, entry->m_titleLength);

        OutlineEntry** link = &m_entries;
        while (*link != nullptr && ((*link)->m_order < entry->m_order ||
               ((*link)->m_order == entry->m_order && (*link)->m_id < entry->m_id)))
            link = &(*link)->m_next;
        entry->m_next = *link;
        *link = entry;
    }

    if (destinationBox != nullptr && !entry->m_queued && entry->m_destination.m_page.value() == 0) {
        entry->m_destination.m_box = *destinationBox;
        entry->m_queued = true;
        entry->m_nextPending = m_pending;
        m_pending = entry;
    }
    return nullptr;
}

void Outline::bindPage(PageObjectId page)
{
    while (m_pending != nullptr) {
        OutlineEntry* entry = m_pending;
        m_pending = entry->m_nextPending;
        entry->m_nextPending = nullptr;
        entry->m_queued = false;
        entry->m_destination.m_page = page;
    }
}

MyError Outline::write(JobWS& job, ObjectId& root)
{
    ObjectTable& objects = job.m_pdfDocument.objectTable();
    for (OutlineEntry* entry = m_entries; entry != nullptr; entry = entry->m_next) {
        entry->m_parent = find(entry->m_parentId);
        if (entry->m_destination.m_page.value() != 0) {
            if (root.value() == 0)
                root = objects.newObject();
            entry->m_object = objects.newObject();
        }
    }
    if (root.value() == 0)
        return nullptr;

    OutlineChildren top;
    OutlineEntry* lastTop = nullptr;
    for (OutlineEntry* entry = m_entries; entry != nullptr; entry = entry->m_next) {
        if (entry->m_object.value() == 0)
            continue;

        // Follow declarations for omitted pages. A malformed cycle is
        // treated as a top-level entry so the PDF never gets a cyclic outline.
        OutlineEntry* parent = nullptr;
        for (OutlineEntry* ancestor = entry->m_parent; ancestor != nullptr; ancestor = ancestor->m_parent) {
            if (ancestor == entry || ancestor->m_visitedBy == entry) {
                parent = nullptr;
                break;
            }
            ancestor->m_visitedBy = entry;
            if (parent == nullptr && ancestor->m_object.value() != 0)
                parent = ancestor;
        }
        entry->m_parentObject = parent != nullptr ? parent->m_object : root;
        OutlineChildren& children = parent != nullptr ? parent->m_children : top;
        OutlineEntry** last = parent != nullptr ? &parent->m_lastChild : &lastTop;
        if (*last != nullptr)
            (*last)->m_nextSibling = entry;
        else
            children.m_first = entry->m_object;
        entry->m_previousSibling = *last;
        *last = entry;
        children.m_last = entry->m_object;
        ++children.m_count;
    }

    Output& output = job.output();
    MyError err;
    if ((err = pdf_begin_obj(job, root)) != nullptr)
        return err;
    if ((err = output.str("<< /Type /Outlines")) != nullptr)
        return err;
    if ((err = top.write(output, top.m_count)) != nullptr)
        return err;
    if ((err = output.str(" >>\n")) != nullptr)
        return err;
    if ((err = pdf_end_obj(output)) != nullptr)
        return err;

    for (OutlineEntry* entry = m_entries; entry != nullptr; entry = entry->m_next) {
        if (entry->m_object.value() != 0) {
            if ((err = entry->write(job)) != nullptr)
                return err;
        }
    }
    return nullptr;
}

} // namespace PDF
