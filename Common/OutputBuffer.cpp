#include "Core/PDriver.h"

#include "OutputBuffer.h"
#include "Core/Workspace.h"

#include "RLibX/OSGBPB.h"

char    OutputBuffer::s_bytes[93];
uint8_t OutputBuffer::s_col;

OutputBuffer::OutputBuffer(CoreWS& ws)
    : m_file(ws.currenthandle)
{ }

MyError OutputBuffer::flush()
{
    if (s_col == 0)
        return nullptr;

    uint8_t count = s_col;
    s_col = 0;
 
    uint32_t unwritten;
    return OSGBPB::xwrite(m_file, s_bytes, count, unwritten);
}

// `output_immstring`
MyError OutputBuffer::write(const char *s)
{
    MyError err = nullptr;

    while (*s && !err)
        err = bput(*s++);

    return err;
}

// `output_character`
MyError OutputBuffer::write(char c)
{
    return bput(c);
}

MyError OutputBuffer::bput(char c)
{
    append(c);

#if PSFlushAtEOL
    if (c != '\n' && col() < 90) {
#else
    if (col() < 90) {
#endif
        return nullptr;
    }

    return flush();
}
