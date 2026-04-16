#include "swis.h"
#include "PDriver.h"

#include "Device.h"
#include "Job.h"
#include "Workspace.h"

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

CoreJobWS* PDriver::currentJob()
{
    JobManager& jobMgr = CoreWS::instance().jobMgr();

    return jobMgr.current();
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
        return ws.messages.lookupSingle(ErrorBlock_PrintNoJobSelected);

    if (job->hasPersistentError())
        return job->checkPersistentError();

    if (job->copiestodo != 0) {
        err = ws.messages.lookupSingle(ErrorBlock_PrintPrintingPage);
        return job->makePersistentError(err, ws);
    }

    if (!job->addNewUserRect(id, box, transform, bottomLeft, bgColour))
        return job->makePersistentError(MyError::OOM(), ws);

    return nullptr;
}
