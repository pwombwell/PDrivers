#include "swis.h"
#include "PDriver.h"

#include "Device.h"
#include "Job.h"
#include "Workspace.h"
#include "Wrch.h"

#include "RLibX/Utils/ScopedPtr.h"

#include <stdlib.h>
#include <string.h>

const PDriverInfo& PDriver::info(uint32_t& version)
{
    CoreWS& ws = CoreWS::instance();
    CoreJobWS* job = ws.currentJob();

    // If no print job active, use global values, else local
    PDriverInfo* info = job ? &job->info : &ws.globalInfo;

    // The original ARM code effectively initialises the name on whichever
    // info block is being queried, but it only records the length globally.
    // Keep the non-leaking behaviour of setNameToNone(), while updating the
    // queried block consistently.
    if (info->printerName() == nullptr)
        info->setNameToNone(ws.messages);

    version = (PrinterNumber << 16) + VersionNumber;

    return *info;
}

MyError PDriver::setInfo(SetPDriverInfo& info)
{
    CoreWS& ws = CoreWS::instance();
    MyError err;

    if ((err = configure_vetinfo(info)) != nullptr)
        return err;

    // Only allow colour/monochrome bit modification
    PDriverInfo::Features features = info.features;
    info.features &= ~PDriverInfo::Colour_Colour;
    info.features |= features & PDriverInfo::Colour_Colour;

    ws.globalInfo = info;

    return nullptr;
}

MyError PDriver::selectJob(FileHandle fileHandle, const char* title,
                           FileHandle& previousHandle)
{
    CoreWS& ws = CoreWS::instance();

    return ws.jobMgr().selectJob(fileHandle, title, false, previousHandle);
}

FileHandle PDriver::currentJob()
{
    JobManager& jobMgr = CoreWS::instance().jobMgr();

    CoreJobWS* job = jobMgr.current();
    if (!job)
        return 0;

    return job->jobhandle;
}

MyError PDriver::endJob(FileHandle fileHandle)
{
    JobManager& jobMgr = CoreWS::instance().jobMgr();

    return jobMgr.endJob(fileHandle);
}

MyError PDriver::abortJob(FileHandle fileHandle)
{
    JobManager& jobMgr = CoreWS::instance().jobMgr();

    return jobMgr.abortJob(fileHandle);
}

MyError PDriver::reset()
{
    JobManager& jobMgr = CoreWS::instance().jobMgr();

    return jobMgr.reset();
}

MyError PDriver::checkFeatures(OS::Regs& regs)
{
    CoreWS& ws = CoreWS::instance();
    const CoreJobWS* job = ws.currentJob();

    PDriverInfo::Features mask = (PDriverInfo::Features)regs[0];
    PDriverInfo::Features value = (PDriverInfo::Features)regs[1];

    const PDriverInfo* info = job ? &job->info : &ws.globalInfo;

    if ((info->features() & mask) != (value & mask))
        return configure_makeerror(mask, value, info->features(), ws);

    return nullptr;
}

const PDriverPageSize& PDriver::pageSize()
{
    CoreWS& ws = CoreWS::instance();
    CoreJobWS* job = ws.currentJob();

    if (job)
        return job->pageSize;

    return ws.pageSize;
}

void PDriver::setPageSize(const PDriverPageSize& pageSize)
{
    CoreWS& ws = CoreWS::instance();

    ws.pageSize = pageSize;
}


MyError PDriver::giveRectangle(uint32_t id,
                               const Rect<OS::Unit>& box,
                               const Draw::DimensionlessTransform& transform,
                               const Point<OS::Millipoint>& bottomLeft,
                               uint32_t bgColour)
{
    MyError err;
    CoreWS& ws = CoreWS::instance();
    CoreJobWS* job = ws.currentJob();

    if (job == nullptr)
        return ws.messages.lookupError(ErrorBlock_PrintNoJobSelected);

    if (job->hasPersistentError())
        return job->checkPersistentError();

    if (job->copiestodo != 0) {
        err = ws.messages.lookupError(ErrorBlock_PrintPrintingPage);
        return job->makePersistentError(err);
    }

    if (!job->addNewUserRect(id, box, transform, bottomLeft, bgColour))
        return job->makePersistentError(MyError::OOM());

    return nullptr;
}

static MyError getrectangle_shared(Rect<OS::Unit>& rect,
                                   uint32_t& copiesRemaining,
                                   uint32_t& rectId,
                                   ScopedEscapeEnable& esc,
                                   CoreJobWS& job)
{
    MyError err;

    if ((err = pagebox_nextbox(copiesRemaining, rectId, rect, job)) != nullptr)
        return job.makePersistentError(err);

    if ((err = esc.disableAndCheck()) != nullptr)
        return job.makePersistentError(err);

    if (copiesRemaining == 0) {
        job.clearRectangles();

        job.disabled = Disabled_NoPage;
        job.copiestodo = 0;
        copiesRemaining = 0;

        return nullptr;
    }

    if (CoreWS::instance().m_countingPass) {
        job.disabled = Disabled_None;
        job.copiestodo = copiesRemaining;
        copiesRemaining |= (1u<<24);

        return nullptr;
    }

    Offset<OS::Unit> offset = job.usersoffset;
    rect.offsetBy(offset);

    if ((err = wrch_defaultbox(job)) != nullptr)
        return job.makePersistentError(err);

    job.setDefaultDotPattern();
    job.currentsprite = Sprite::Selector(Sprite::AreaValue(-1), nullptr, Sprite::Id());
    if ((err = pagebox_cleartobg(job)) != nullptr)
        return job.makePersistentError(err);

    job.screenVars.bgmode = OS::GCOLAction(0);
    uint32_t gcol = (uint32_t)job.screenVars.bggcol;
    gcol = (gcol & 0x00FFFFFFu) | 0x80000000u;
    job.screenVars.bggcol = gcol;
    job.screenVars.bgrgb = job.usersbg;

    if ((err = job.vdu5().init(job)) != nullptr)
        return job.makePersistentError(err);

    job.disabled = Disabled_None;
    job.copiestodo = copiesRemaining;

    return nullptr;
}

MyError PDriver::drawPage(uint32_t& copiesRemaining,
                          Rect<OS::Unit>& rect,
                          uint32_t sequenceNumber,
                          const char* realPageNumber,
                          uint32_t& rectId)
{
    MyError err;
    CoreWS& ws = CoreWS::instance();

    if (ws.currentJob() == nullptr)
        return ws.messages.lookupError(ErrorBlock_PrintNoJobSelected);

    CoreJobWS& job = *ws.currentJob();
    if (job.hasPersistentError())
        return job.getPersistentError();

    if (job.copiestodo != 0)
        return job.makePersistentError(OS::ErrorView(ErrorBlock_PrintPrintingPage));

    if ((copiesRemaining & 0xfe000000u) != 0)
        return job.makePersistentError(OS::ErrorView(ErrorBlock_PrintInvalidCopies));

    uint32_t flags = copiesRemaining & 0xFF000000u;
    copiesRemaining &= 0x00FFFFFFu;
    ws.m_countingPass = (flags & 0x01000000u) ? true : false;

    uint32_t pages = job.numberofpages + 1;
    job.numberofpages = pages;
    if (pages != 1 && job.illustrationjob)
        return job.makePersistentError(OS::ErrorView(ErrorBlock_PrintNotOnePage));

    ScopedEscapeEnable esc(ws.m_escapeState);
    if ((err = esc.enable()) != nullptr)
        return job.makePersistentError(err);

    if ((err = pagebox_setup(copiesRemaining, sequenceNumber,
                             realPageNumber, job)) != nullptr)
        return job.makePersistentError(err);

    return getrectangle_shared(rect, copiesRemaining, rectId, esc, job);
}

// `getrectangle`
MyError PDriver::getRectangle(Rect<OS::Unit>& rect,
                              uint32_t& copiesRemaining,
                              uint32_t& rectId)
{
    MyError err;
    CoreWS& ws = CoreWS::instance();

    if (ws.currentJob() == nullptr)
        return ws.messages.lookupError(ErrorBlock_PrintNoJobSelected);

    CoreJobWS& job(*ws.currentJob());
    if (job.hasPersistentError())
        return job.getPersistentError();

    if (job.copiestodo == 0)
        return job.makePersistentError(OS::ErrorView(ErrorBlock_PrintNoCurrentPage));

    if ((err = vdu5_flush(job)) != nullptr)
        return job.makePersistentError(err);

    ScopedEscapeEnable esc(ws.m_escapeState);
    if ((err = esc.enable()) != nullptr)
        return job.makePersistentError(err);

    copiesRemaining = job.copiestodo;

    return getrectangle_shared(rect, copiesRemaining, rectId, esc, job);
}

MyError PDriver::cancelJob(OS::Regs& regs)
{
    CoreWS& ws = CoreWS::instance();

    uint32_t handle = regs[0];
    CoreJobWS* job;
    CoreJobWS** link_ptr;

    job = ws.jobMgr().findJob((FileHandle)handle, &link_ptr);
    if (job == nullptr)
        return ws.messages.lookupError(ErrorBlock_PrintNoSuchJob);

    MyError err = ws.messages.lookupError(ErrorBlock_PrintCancelled);
    (void)job->makePersistentNoSuffix(err);

    return nullptr;
}

MyError PDriver::screenDump(OS::Regs& regs)
{
    return screendump_dump((int32_t)regs[0]).toKernelOSError();
}

MyError PDriver::enumerateJobs(FileHandle& prevJobHandle,
                               CoreJobWS*& nextJob)
{
    CoreWS& ws = CoreWS::instance();

    if (prevJobHandle == 0) {
        nextJob = ws.jobMgr().list();
        return nullptr;
    }

    CoreJobWS* prevJob;
    CoreJobWS** link_ptr;

    prevJob = ws.jobMgr().findJob((FileHandle)prevJobHandle, &link_ptr);
    if (prevJob == nullptr)
        return ws.messages.lookupError(ErrorBlock_PrintNoSuchJob);

    nextJob = prevJob->joblink;

    return nullptr;
}

MyError PDriver::cancelJobWithError(FileHandle toCancel, MyError withError)
{
    CoreWS& ws = CoreWS::instance();
    CoreJobWS **link_ptr = nullptr;

    CoreJobWS* job = ws.jobMgr().findJob((FileHandle)toCancel, &link_ptr);
    if (job == nullptr)
        return ws.messages.lookupError(ErrorBlock_PrintNoSuchJob);

    (void)job->makePersistentNoSuffix(withError);

    return nullptr;
}

MyError PDriver::selectIllustration(FileHandle handle,
                                    const char* title,
                                    FileHandle& previous)
{
    CoreWS& ws = CoreWS::instance();

    MyError err = ws.jobMgr().selectJob(handle, title, true, previous);
    if (err != nullptr)
        return err.toKernelOSError();

    return nullptr;
}

MyError PDriver::insertIllustration(FileHandle insertFrom,
                                    const Draw::Path* clipPath,
                                    const Point<OS::Unit>& bottomLeft,
                                    const Point<OS::Unit>& bottomRight,
                                    const Point<OS::Unit>& topLeft)
{
    return picture_insert(insertFrom, clipPath, bottomLeft, bottomRight, topLeft);
}

MyError PDriver::setDriver(CoreSetDriverArgs& args)
{
    return configure_setdriver(args, CoreWS::instance());
}

MyError PDriver::declareFont(uint32_t fontHandle, const char* name,
                             uint32_t flags)
{
    CoreWS& ws = CoreWS::instance();

    if (ws.currentJob() == nullptr)
        return ws.messages.lookupError(ErrorBlock_PrintNoJobSelected);

    CoreJobWS& job = *ws.currentJob();
    if (job.hasPersistentError())
        return job.getPersistentError();

    if (job.copiestodo != 0)
        return ws.messages.lookupError(ErrorBlock_PrintNoCurrentPage);

    debugLog("font_declare %d '%s'", fontHandle, name ? name : "<null>");

    ScopedPtr<char> fontName;

    if (fontHandle != 0) {
        MyError err;
        uint32_t size_bytes = 0;

        if ((err = XFont_ReadDefnSize(fontHandle, 0x4C4C5546u, &size_bytes)) != nullptr)
            return err;

        if (!fontName.allocate(size_bytes))
            return MyError::OOM();

        int32_t size_x = 0;
        int32_t size_y = 0;
        if ((err = XFont_ReadDefn(fontHandle,
                             fontName.get(),
                             0x4C4C5546u,
                             &size_x,
                             &size_y)) != nullptr)
            return err;

        name = (const char *)fontName.get();
        debugLog("font_declare ReadDefn '%s'", name);
    }

    return font_declare(name, flags, job);
}
