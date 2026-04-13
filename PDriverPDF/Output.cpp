#include "Core/PDriver.h"
#include "Output.h"

#include "GlobalWS.h"
#include "JobWS.h"

#include "RLibX/OSArgs.h"

Output::Output(PDriverWS& ws)
    : OutputBuffer(ws.currentws->jobhandle)
{
}

Output::Output(JobWS& job)
    : OutputBuffer(job.jobhandle)
{
}

MyError Output::filePosition(uint32_t& position)
{
    MyError err = flush();
    if (err)
        return err;

    return OSArgs::xargs(OSArgs::Reason_ReadPtr, file(), 0, position);
}

MyError Output::writeRGBcomponent(uint8_t v)
{
    if (v == 255)
        return write('1');
    else if (v == 0)
        return write('0');

    uint32_t scaled = (uint32_t)v * 1000u + 127u;
    scaled /= 255u;

    char buf[6];
    buf[0] = '0';
    buf[1] = '.';
    buf[2] = '0' + (scaled / 100u) % 10u;
    buf[3] = '0' + (scaled / 10u) % 10u;
    buf[4] = '0' + (scaled % 10u);
    buf[5] = '\0';

    return write(buf);
}

MyError Output::writeGrey(uint8_t grey)
{
    MyError err;
    if ((err = writeRGBcomponent(grey)) != nullptr)
        return err;
    if ((err = write(" G\n")) != nullptr)
        return err;
    if ((err = writeRGBcomponent(grey)) != nullptr)
        return err;
    return write(" g\n");
}

MyError Output::writeRGB(uint32_t bbggrr00)
{
    uint8_t red   = (uint8_t)((bbggrr00 >> 8) & 0xFF);
    uint8_t green = (uint8_t)((bbggrr00 >> 16) & 0xFF);
    uint8_t blue  = (uint8_t)((bbggrr00 >> 24) & 0xFF);

    MyError err;
    if ((err = writeRGBcomponent(red)) != nullptr)
        return err;
    if ((err = write(' ')) != nullptr)
        return err;
    if ((err = writeRGBcomponent(green)) != nullptr)
        return err;
    if ((err = write(' ')) != nullptr)
        return err;
    if ((err = writeRGBcomponent(blue)) != nullptr)
        return err;
    if ((err = write(" RG\n")) != nullptr)
        return err;

    if ((err = writeRGBcomponent(red)) != nullptr)
        return err;
    if ((err = write(' ')) != nullptr)
        return err;
    if ((err = writeRGBcomponent(green)) != nullptr)
        return err;
    if ((err = write(' ')) != nullptr)
        return err;
    if ((err = writeRGBcomponent(blue)) != nullptr)
        return err;
    return write(" rg\n");
}

MyError Output::writeRect(const Rect<OS::Unit>& rect)
{
    MyError err;
    if ((err = writeSpace(rect.x0)) != nullptr)
        return err;
    if ((err = writeSpace(rect.y0)) != nullptr)
        return err;
    if ((err = writeSpace(rect.width())) != nullptr)
        return err;
    if ((err = writeSpace(rect.height())) != nullptr)
        return err;

    return write("re\n");
}
