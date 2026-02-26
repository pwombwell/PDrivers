#ifndef PDRIVERDP_CONSTANTS_H
#define PDRIVERDP_CONSTANTS_H

#include <stdint.h>

/* PDriverDP.Constants -> C */

/* Offset from dump depth to the start of the string info block. */
#define dp_data_dlm 12u

/* Pixels are represented at 2x OS units. */
#define bufferpix_l2size 1u
#define bufferpix_mask ((1u << bufferpix_l2size) - 1u)

/* PDumper record layout (mirrors PDriverDP/Constants.s). */
typedef struct PDumperRecord {
    struct PDumperRecord *next;
    uint32_t number;
    uint32_t version;
    void *workspace;
    void *branch_table;
    uint32_t branches;
    uint32_t striptypemask;
} PDumperRecord;

#endif
