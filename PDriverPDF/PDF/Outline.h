#ifndef PDRIVERPDF_PDF_OUTLINE_H
#define PDRIVERPDF_PDF_OUTLINE_H

#include "Destination.h"

class JobWS;

namespace PDF {

class OutlineEntry;

class Outline
{
public:
    Outline();
    ~Outline();

    MyError add(uint32_t id, uint32_t parentId, uint32_t order, const char* title,
                const Rect<Point>* destinationBox);
    void bindPage(PageObjectId page);
    MyError write(JobWS& job, ObjectId& root);

private:
    Outline(const Outline&) = delete;
    Outline& operator=(const Outline&) = delete;

    OutlineEntry* find(uint32_t id) const;

    OutlineEntry* m_entries;
    OutlineEntry* m_pending;
};

} // namespace PDF

#endif
