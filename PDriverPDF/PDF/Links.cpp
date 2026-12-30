#include "Core/PDriver.h"
#include "Links.h"

#include "ObjectTable.h"

#include "PDriverPDF/JobWS.h"
#include "PDriverPDF/Private.h"

#include "RLibX/Utils/List.h"

#include <stdlib.h>
#include <string.h>

namespace PDF {

class LinkAnnotation
{
public:
    LinkAnnotation(const Rect<Point>& box, uint32_t targetId, size_t urlLength);
    ~LinkAnnotation() { delete[] m_url; }

    MyError write(JobWS& job, const Destination* destination) const;

    Rect<Point>     m_box;
    uint32_t        m_targetId;
    size_t          m_urlLength;
    char*           m_url;
    ObjectId        m_object;
    LinkAnnotation* m_next;
};

LinkAnnotation::LinkAnnotation(const Rect<Point>& box, uint32_t targetId, size_t urlLength)
    : m_box(box)
    , m_targetId(targetId)
    , m_urlLength(urlLength)
    , m_url(nullptr)
    , m_next(nullptr)
{}

MyError LinkAnnotation::write(JobWS& job, const Destination* destination) const
{
    Output& output = job.output();
    MyError err;
    if ((err = pdf_begin_obj(job, m_object)) != nullptr)
        return err;
    if ((err = output.str("<< /Type /Annot /Subtype /Link /Border [0 0 0] /Rect [")) != nullptr)
        return err;
    if ((err = writeBoxCoordinates(output, m_box)) != nullptr)
        return err;
    if (destination != nullptr) {
        if ((err = output.str("] /Dest ")) != nullptr)
            return err;
        if ((err = destination->write(output)) != nullptr)
            return err;
    } else {
        if ((err = output.str("] /A << /S /URI /URI ")) != nullptr)
            return err;
        if ((err = output_PSstring(reinterpret_cast<const uint8_t*>(m_url), m_urlLength,
                                   output)) != nullptr)
            return err;
        if ((err = output.str(">>")) != nullptr)
            return err;
    }
    if ((err = output.str(" >>\n")) != nullptr)
        return err;
    return pdf_end_obj(output);
}

class LinkPage
{
public:
    LinkPage() : m_next(nullptr) {}
    ~LinkPage();

    MyError writeArray(JobWS& job) const;

    ObjectId                    m_array;
    Utils::List<LinkAnnotation> m_annotations;
    LinkPage*                   m_next;
};

LinkPage::~LinkPage()
{
    LinkAnnotation* link;
    while ((link = m_annotations.detachHead()) != nullptr)
        delete link;
}

MyError LinkPage::writeArray(JobWS& job) const
{
    Output& output = job.output();
    MyError err;
    if ((err = pdf_begin_obj(job, m_array)) != nullptr)
        return err;
    if ((err = output.str('[')) != nullptr)
        return err;
    for (const LinkAnnotation* link = m_annotations.head(); link != nullptr; link = link->m_next) {
        if (link->m_object.value() == 0)
            continue;
        if ((err = output.num(link->m_object.value())) != nullptr)
            return err;
        if ((err = output.str(" 0 R ")) != nullptr)
            return err;
    }
    if ((err = output.str("]\n")) != nullptr)
        return err;
    return pdf_end_obj(output);
}

Links::Links()
    : m_boundTargets(0)
    , m_pending(nullptr)
    , m_pages(nullptr)
{}

Links::~Links()
{
    delete m_pending;
    while (m_pages != nullptr) {
        LinkPage* page = m_pages;
        m_pages = page->m_next;
        delete page;
    }
}

MyError Links::addLink(const Rect<Point>& box, uint32_t targetId,
                       const char* url, size_t urlLength)
{
    if (m_pending == nullptr) {
        m_pending = new LinkPage;
        if (m_pending == nullptr)
            return MyError::OOM();
    }

    LinkAnnotation* link = new LinkAnnotation(box, targetId, urlLength);
    if (link == nullptr)
        return MyError::OOM();
    if (urlLength != 0) {
        link->m_url = new char[urlLength];
        if (link->m_url == nullptr) {
            delete link;
            return MyError::OOM();
        }
        memcpy(link->m_url, url, urlLength);
    }

    m_pending->m_annotations.addHead(link);
    return nullptr;
}

MyError Links::addTarget(uint32_t id, const Rect<Point>& box)
{
    LinkTarget target;
    target.m_id = id;
    target.m_sequence = m_targets.size();
    target.m_destination.m_box = box;
    if (!m_targets.append(target))
        return MyError::OOM();
    return nullptr;
}

ObjectId Links::bindPage(PageObjectId page, const Rect<Point>& mediaBox, ObjectTable& objects)
{
    for (; m_boundTargets < m_targets.size(); ++m_boundTargets)
        m_targets[m_boundTargets].m_destination.m_page = page;

    LinkPage* links = m_pending;
    m_pending = nullptr;
    if (links == nullptr)
        return ObjectId();
    if (page.value() == 0 || links->m_annotations.isEmpty()) {
        delete links;
        return ObjectId();
    }

    for (LinkAnnotation* link = links->m_annotations.head(); link != nullptr; link = link->m_next)
        link->m_box.clipWith(mediaBox);
    links->m_array = objects.newObject();
    links->m_next = m_pages;
    m_pages = links;
    return links->m_array;
}

static int compareTargets(const void* lhs, const void* rhs)
{
    const LinkTarget& left = *static_cast<const LinkTarget*>(lhs);
    const LinkTarget& right = *static_cast<const LinkTarget*>(rhs);
    if (left.m_id != right.m_id)
        return left.m_id < right.m_id ? -1 : 1;

    // A target can recur on copies. Prefer the first emitted occurrence.
    const bool leftPrinted = left.m_destination.m_page.value() != 0;
    const bool rightPrinted = right.m_destination.m_page.value() != 0;
    if (leftPrinted != rightPrinted)
        return leftPrinted ? -1 : 1;
    if (left.m_sequence == right.m_sequence)
        return 0;
    return left.m_sequence < right.m_sequence ? -1 : 1;
}

const Destination* Links::findTarget(uint32_t id) const
{
    uint32_t first = 0;
    uint32_t end = m_boundTargets;
    while (first < end) {
        const uint32_t middle = first + (end - first) / 2;
        if (m_targets[middle].m_id < id)
            first = middle + 1;
        else
            end = middle;
    }
    if (first == m_boundTargets || m_targets[first].m_id != id ||
        m_targets[first].m_destination.m_page.value() == 0)
        return nullptr;
    return &m_targets[first].m_destination;
}

MyError Links::write(JobWS& job)
{
    if (m_boundTargets > 1)
        qsort(m_targets.data(), m_boundTargets, sizeof(LinkTarget), compareTargets);

    ObjectTable& objects = job.m_pdfDocument.objectTable();
    for (LinkPage* page = m_pages; page != nullptr; page = page->m_next) {
        for (LinkAnnotation* link = page->m_annotations.head(); link != nullptr; link = link->m_next) {
            if (link->m_box.isEmpty())
                continue;
            const Destination* destination = nullptr;
            if (link->m_targetId != 0) {
                destination = findTarget(link->m_targetId);
                if (destination == nullptr)
                    continue;
            }
            link->m_object = objects.newObject();
            MyError err = link->write(job, destination);
            if (err)
                return err;
        }
        MyError err = page->writeArray(job);
        if (err)
            return err;
    }
    return nullptr;
}

} // namespace PDF
