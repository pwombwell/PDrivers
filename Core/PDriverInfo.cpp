#include "PDriverInfo.h"

#include "MsgCode.h"

#include "RLibX/Utils/CtrlStringView.h"

PDriverInfo::PDriverInfo(const PDriverInfo& rhs)
    : m_pixelResX(rhs.m_pixelResX)
    , m_pixelResY(rhs.m_pixelResY)
    , m_features(rhs.m_features)
    , m_printerName(rhs.m_printerName)
    , m_htoneResX(rhs.m_htoneResX)
    , m_htoneResY(rhs.m_htoneResY)
    , m_printer(rhs.m_printer)
{
}

PDriverInfo::~PDriverInfo()
{
}

PDriverInfo& PDriverInfo::operator=(const SetPDriverInfo& rhs)
{
    m_pixelResX = rhs.pixelResX;
    m_pixelResY = rhs.pixelResY;
    m_features = rhs.features;
    m_htoneResX = rhs.htoneResX;
    m_htoneResY = rhs.htoneResY;
    m_printer = rhs.printer;

    // Could fail to set the name if low on memory. Not important enough.
    (void)setName(rhs.printerName);

    return *this;
}

const char*
PDriverInfo::setName(const char* name)
{
    if (!m_printerName.init(Utils::CtrlStringView(name)))
        return nullptr;

    return m_printerName.text();
}

uint32_t
PDriverInfo::setNameToNone(MsgCode& msgs)
{
    m_printerName.clear();

    const char* result;
    uint32_t len;
    if (!msgs.lookupToken("none", result, len))
        return 0;

    if (!m_printerName.init(Utils::CtrlStringView(result, len)))
        return 0;

    return len;
}
