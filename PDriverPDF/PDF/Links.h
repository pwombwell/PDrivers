#ifndef PDRIVERPDF_PDF_LINKS_H
#define PDRIVERPDF_PDF_LINKS_H

#include "Destination.h"

#include "RLibX/Utils/Vector.h"

class JobWS;

namespace PDF {

class LinkPage;
class ObjectTable;

struct LinkTarget {
    uint32_t    m_id;
    uint32_t    m_sequence;
    Destination m_destination;
};

class Links
{
public:
    Links();
    ~Links();

    MyError addLink(const Rect<Point>& box, uint32_t targetId,
                    const char* url, size_t urlLength);
    MyError addTarget(uint32_t id, const Rect<Point>& box);
    ObjectId bindPage(PageObjectId page, const Rect<Point>& mediaBox, ObjectTable& objects);
    MyError write(JobWS& job);

private:
    Links(const Links&) = delete;
    Links& operator=(const Links&) = delete;

    const Destination* findTarget(uint32_t id) const;

    RLib::Vector<LinkTarget> m_targets;
    uint32_t                 m_boundTargets;
    LinkPage*                m_pending;
    LinkPage*                m_pages;
};

} // namespace PDF

#endif
