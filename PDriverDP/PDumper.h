#pragma once

#include "RLib/RLib.h"
#include "RLibX/Utils/List.h"

/* PDumper record layout (mirrors PDriverDP/Constants.s). */
class PDumper {
public:
    PDumper* next() const { return m_next; }

    template<size_t N>
    static MyError lookupError(const OS::ErrorBlock<N>& error,
                        const char* param0 = nullptr,
                        const char* param1 = nullptr,
                        const char* param2 = nullptr,
                        const char* param3 = nullptr)
    { // FIXME: Unnecessary fn if ErrorView constructs from ErrorBlock.
        return lookupError((const OS::ErrorView&)error,
                           param0, param1, param2, param3);
    }

private:
    static MyError lookupError(const OS::ErrorView& error,
                               const char* param0, const char* param1,
                               const char* param2, const char* param3);

public:
    uint32_t    number;
    uint32_t    version;
    void*       workspace;
    void*       branch_table;
    uint32_t    branches;
    uint32_t    striptypemask;

public: // FIXME: Norcroft - can't friend List due to namespaces?
    PDumper* m_next;
};

typedef riscos::Utils::List<PDumper> PDumperList;

