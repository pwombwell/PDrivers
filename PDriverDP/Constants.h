#ifndef PDRIVERDP_CONSTANTS_H
#define PDRIVERDP_CONSTANTS_H

#include "RLibX/Utils/List.h"

/* PDriverDP.Constants -> C */

/* Offset from dump depth to the start of the string info block. */
#define dp_data_dlm 12u

/* Pixels are represented at 2x OS units. */
#define bufferpix_l2size 1u
#define bufferpix_mask ((1u << bufferpix_l2size) - 1u)

/* PDumper record layout (mirrors PDriverDP/Constants.s). */
class PDumperRecord {
public:
    PDumperRecord* next() const { return m_next; }

    uint32_t number;
    uint32_t version;
    void *workspace;
    void *branch_table;
    uint32_t branches;
    uint32_t striptypemask;

public: // FIXME: Norcroft bug - can't friend namespaces
    PDumperRecord* m_next;
};

typedef riscos::Utils::List<PDumperRecord> PDumperRecordList;

#endif
