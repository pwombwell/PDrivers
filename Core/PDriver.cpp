#include "swis.h"
#include "PDriver.h"

#include "Device.h"
#include "Job.h"
#include "Workspace.h"
#include "Wrch.h"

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
        return job->makePersistentError(err, ws);
    }

    if (!job->addNewUserRect(id, box, transform, bottomLeft, bgColour))
        return job->makePersistentError(MyError::OOM(), ws);

    return nullptr;
}

static MyError getrectangle_shared(CoreWS& ws,
                                   CoreJobWS& job,
                                   OS::Regs& regs,
                                   MyError err)
{
    uint32_t copies = regs[0];
    uint32_t rectId = 0;

    Geometry::Rect<OS::Unit> box;

    if (!err)
        err = pagebox_nextbox(copies, rectId, box, ws);

    MyError escape_err = ws.m_escapeState.disableAndCheck();
    if (escape_err)
        err = escape_err;

    if (err)
        return job.makePersistentError(err, ws);

    if (copies == 0) {
        job.clearRectangles();

        job.disabled = Disabled_NoPage;
        job.copiestodo = 0;
        regs[0] = 0;

        return nullptr;
    }

    if (!ws.m_countingPass) {
        int32_t *out = (int32_t *)(uintptr_t)regs[1];
        if (out) {
            out[0] = box.x0.raw();
            out[1] = box.y0.raw();
            out[2] = box.x1.raw();
            out[3] = box.y1.raw();
        }
        job.disabled = Disabled(0);
        job.copiestodo = (uint32_t)copies;
        regs[0] = copies | (1u<<24);
        regs[2] = rectId;
        return nullptr;
    }

    Offset<OS::Unit> offset = job.usersoffset;
    box.offsetBy(offset);

    int32_t *out = (int32_t *)(uintptr_t)regs[1];
    if (out) {
        out[0] = box.x0.raw();
        out[1] = box.y0.raw();
        out[2] = box.x1.raw();
        out[3] = box.y1.raw();
    }

    err = wrch_defaultbox(ws);
    if (!err) {
        job.setDefaultDotPattern();
        job.currentsprite = Sprite::Selector(Sprite::AreaValue(-1), nullptr, Sprite::Id());
        err = pagebox_cleartobg(ws);
    }
    if (!err) {
        job.screenVars.bgmode = OS::GCOLAction(0);
        uint32_t gcol = (uint32_t)job.screenVars.bggcol;
        gcol = (gcol & 0x00FFFFFFu) | 0x80000000u;
        job.screenVars.bggcol = (int32_t)gcol;
        job.screenVars.bgrgb = (int32_t)job.usersbg;

        err = job.vdu5().init(job.m_cursorControl, ws);
    }

    if (err) {
        return job.makePersistentError(err, ws);
    }

    job.disabled = Disabled(0);
    job.copiestodo = (uint32_t)copies;
    regs[0] = (uint32_t)copies;
    regs[2] = rectId;
    return nullptr;
}

MyError PDriver::drawPage(OS::Regs& regs)
{ // TODO: niceify args
    MyError err;
    CoreWS& ws = CoreWS::instance();

    if (ws.currentJob() == nullptr)
        return ws.messages.lookupError(ErrorBlock_PrintNoJobSelected);

    CoreJobWS& job = *ws.currentJob();

    if (job.hasPersistentError())
        return job.getPersistentError();

    if (job.copiestodo != 0)
        err = ws.messages.lookupError(ErrorBlock_PrintPrintingPage);

    if (!err && (regs[0] & 0xfe000000u) != 0)
        err = ws.messages.lookupError(ErrorBlock_PrintInvalidCopies);

    if (!err) {
        uint32_t flags = regs[0] & 0xFF000000u;
        regs[0] -= flags;
        ws.m_countingPass = (flags & 0x01000000u) ? true : false;
    }

    if (!err) {
        uint32_t pages = job.numberofpages + 1;
        job.numberofpages = pages;
        if (pages != 1 && job.illustrationjob) {
            err = ws.messages.lookupError(ErrorBlock_PrintNotOnePage);
        }
    }

    {
        MyError escape_err = ws.m_escapeState.enable();
        if (!err && escape_err) {
            err = escape_err;
        }
    }

    if (!err) {
        err = pagebox_setup((int32_t)regs[0],
                            (int32_t)regs[2],
                            (const char *)(uintptr_t)regs[3],
                            ws);
    }

    return getrectangle_shared(ws, job, regs, err);
}

// `getrectangle`
MyError PDriver::getRectangle(OS::Regs& regs)
{ // TODO: Fix regs
    MyError err;
    CoreWS& ws = CoreWS::instance();

    if (ws.currentJob() == nullptr)
        return ws.messages.lookupError(ErrorBlock_PrintNoJobSelected);

    CoreJobWS& job(*ws.currentJob());
    if (job.hasPersistentError())
        return job.getPersistentError();

    if (job.copiestodo == 0)
        err = ws.messages.lookupError(ErrorBlock_PrintNoCurrentPage);

    if (!err)
        err = vdu5_flush(ws);

    {
        MyError escape_err = ws.m_escapeState.enable();
        if (!err && escape_err) {
            err = escape_err;
        }
    }

    regs[0] = job.copiestodo;

    return getrectangle_shared(ws, job, regs, err);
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
