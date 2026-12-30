#include "Core/PDriver.h"
#include "MiscOp.h"

#include "JobWS.h"

#include "Core/MiscOp.h"
#include "Core/Workspace.h"

#include <string.h>

/* Device-specific MiscOp handling for the PDF printer driver.
 * All requests are unsupported, so return the standard bad MiscOp error.
 */

MyError miscop_decode(uint32_t reason, OS::Regs& args, CoreWS& ws)
{
    (void)reason;
    (void)args;
    return ws.messages.lookupError(ErrorBlock_PrintBadMiscOp);
}

static MyError checkState(const CoreJobWS& job)
{
    if (job.hasPersistentError())
        return job.getPersistentError();

    if (job.copiestodo != 0)
        return CoreWS::instance().messages.lookupError(ErrorBlock_PrintPrintingPage);

    return nullptr;
}

static const UserRectangle* findRectangle(const CoreJobWS& job, uint32_t id)
{
    const UserRectangle* target = nullptr;
    for (const UserRectangle* rect = job.rectlist.head(); rect != nullptr; rect = rect->next()) {
        if (rect->rectangleid == id) {
            if (target != nullptr)
                return nullptr;
            target = rect;
        }
    }
    return target;
}

static bool validBox(const Rect<OS::Unit>* box)
{
    return box != nullptr && (reinterpret_cast<uintptr_t>(box) & 3) == 0 && !box->isEmpty();
}

MyError JobWS::addBookmark(uint32_t id, uint32_t rectangleId, uint32_t flags,
                          const Rect<OS::Unit>* box, const char* title,
                           uint32_t parentId, uint32_t order)
{
    MyError err = checkState(*this);
    if (err)
        return err;

    if (id == 0 || id == parentId || flags > MiscOp::Bookmark_DeclareOnly ||
        title == nullptr || *title == '\0')
        return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadMiscOp);

    if (flags == MiscOp::Bookmark_DeclareOnly)
        return m_outline.add(id, parentId, order, title, nullptr);

    const UserRectangle* target = findRectangle(*this, rectangleId);
    if (target == nullptr || (flags == MiscOp::Bookmark_Box && !validBox(box)))
        return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadRectangle);

    const Rect<PDF::Point> destination = flags == MiscOp::Bookmark_Box ?
        PDF::transformBox(*box, *target) : Rect<PDF::Point>();
    return m_outline.add(id, parentId, order, title, &destination);
}

static bool isLetter(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static bool isAbsoluteURL(const char* url, size_t length)
{
    if (length == 0 || !isLetter(url[0]))
        return false;

    size_t i = 1;
    for (; i < length && url[i] != ':'; ++i) {
        const char c = url[i];
        if (!isLetter(c) && !(c >= '0' && c <= '9') && c != '+' && c != '-' && c != '.')
            return false;
    }
    if (i == length)
        return false;

    for (++i; i < length; ++i) {
        const uint8_t c = uint8_t(url[i]);
        if (c <= ' ' || c >= 127)
            return false;
    }
    return true;
}

MyError JobWS::addLink(uint32_t targetId, uint32_t rectangleId, uint32_t flags,
                      const Rect<OS::Unit>* box, const char* url)
{
    MyError err = checkState(*this);
    if (err)
        return err;

    if (flags > MiscOp::Link_URL)
        return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadMiscOp);

    size_t urlLength = 0;
    if (flags == MiscOp::Link_Internal) {
        if (targetId == 0 || url != nullptr)
            return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadMiscOp);
    } else {
        if (targetId != 0 || url == nullptr)
            return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadMiscOp);

        urlLength = strlen(url);
        if (!isAbsoluteURL(url, urlLength))
            return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadMiscOp);
    }

    const UserRectangle* rectangle = findRectangle(*this, rectangleId);
    if (rectangle == nullptr || !validBox(box))
        return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadRectangle);

    return m_links.addLink(PDF::transformBox(*box, *rectangle), targetId, url, urlLength);
}

MyError JobWS::addLinkTarget(uint32_t id, uint32_t rectangleId, uint32_t flags,
                            const Rect<OS::Unit>* box)
{
    MyError err = checkState(*this);
    if (err)
        return err;

    if (id == 0 || flags > MiscOp::LinkTarget_Page)
        return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadMiscOp);

    const UserRectangle* rectangle = findRectangle(*this, rectangleId);
    if (rectangle == nullptr)
        return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadRectangle);

    if (flags == MiscOp::LinkTarget_Page)
        return m_links.addTarget(id, Rect<PDF::Point>());

    if (!validBox(box))
        return CoreWS::instance().messages.lookupError(ErrorBlock_PrintBadRectangle);

    return m_links.addTarget(id, PDF::transformBox(*box, *rectangle));
}
