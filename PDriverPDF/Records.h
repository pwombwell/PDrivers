#pragma once

#include "RLib/List.h"

class PdfImageRecord {
    template <typename T>
    friend class List;

public:
    PdfImageRecord* next() const { return m_next; }

    uint32_t objId() const { return m_obj_id; }
    void setObjId(uint32_t value) { m_obj_id = value; }

    uint32_t width() const { return m_width; }
    void setWidth(uint32_t value) { m_width = value; }

    uint32_t height() const { return m_height; }
    void setHeight(uint32_t value) { m_height = value; }

    uint32_t length() const { return m_length; }
    void setLength(uint32_t value) { m_length = value; }

    uint32_t flags() const { return m_flags; }
    void setFlags(uint32_t value) { m_flags = value; }

    uint8_t* data() { return m_data; }
    const uint8_t* data() const { return m_data; }

    static uint32_t sizeForData(uint32_t length)
    {
        return (uint32_t)offsetof(PdfImageRecord, m_data) + length;
    }

private:
    PdfImageRecord* m_next;
    uint32_t m_obj_id;
    uint32_t m_width;
    uint32_t m_height;
    uint32_t m_length;
    uint32_t m_flags;
    /* Norcroft C++ front-end does not accept flexible array members. */
    uint8_t m_data[1];
};

class PdfFontRecord {
    template <typename T>
    friend class List;

public:
    PdfFontRecord* next() const { return m_next; }

    uint32_t objId() const { return m_obj_id; }
    void setObjId(uint32_t value) { m_obj_id = value; }

    uint32_t resourceId() const { return m_resource_id; }
    void setResourceId(uint32_t value) { m_resource_id = value; }

    uint32_t flags() const { return m_flags; }
    void setFlags(uint32_t value) { m_flags = value; }

    char* name() { return m_name; }
    const char* name() const { return m_name; }

    static uint32_t sizeForName(uint32_t length)
    {
        return (uint32_t)offsetof(PdfFontRecord, m_name) + length + 1u;
    }

private:
    PdfFontRecord* m_next;
    uint32_t m_obj_id;
    uint32_t m_resource_id;
    uint32_t m_flags;
    /* Norcroft C++ front-end does not accept flexible array members. */
    char m_name[1];
};

typedef List<PdfImageRecord> PdfImageRecordList;
typedef List<PdfFontRecord> PdfFontRecordList;
