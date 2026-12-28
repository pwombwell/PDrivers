#ifndef RLIB_MESSAGETRANS_H
#define RLIB_MESSAGETRANS_H

#include "RLib.h"

namespace riscos {
namespace MessageTrans {

/// Workspace block containing file handle.
struct Block {
    uint32_t block[4];
};

// A block with simple flag.
struct BlockState : Block {
    BlockState() : open(false) {}

    bool  open;
};

/// Header of an error block intended for MessageTrans localisation.
///
/// Has the same binary representation as ErrorHeader, but identifies
/// an error whose message is a token rather than a localised message.
struct Error : public OS::ErrorHeader {};

/// Storage for an untranslated, variable-sized error block.
///
/// Contains an error number immediately followed by a null-terminated
/// MessageTrans token. Normally defined statically using
/// `MAKE_INTERNAT_ERROR_BLOCK()`.
///
/// Its binary representation is compatible with a conventional RISC OS
/// error block, allowing the original token to be reported if localisation
/// is unavailable.
///
/// @tparam N Size of the token storage in bytes, including its terminator.
template<size_t N>
struct ErrorBlock {
    Error header;     ///< Error number.
    char  errmess[N]; ///< Null-terminated MessageTrans token.

    /// Returns a reference to the token header without copying the block.
    operator const Error&() const { return header; }

    static_assert(N <= 252, "Error block string too long.");
};

// Opens a message file
//
// In:      r0 - block
//          r1 - filename
//          r2 - buffer [optional]
//
// Calls SWI MessageTrans_OpenFile (0x41501)

MyError openFile(const Block& block, const char* filename, char* buffer);
MyError openFile(const Block& block, const char* filename);

// Translates a message token into a string
//
// In:      r0 - block
//          r1 - token
//          r2 - buffer [optional]
//          r3 - size   [optional]
//          r4 - arg0
//          r5 - arg1
//          r6 - arg2
//          r7 - arg3
//
// Out:     r3 - used
//
// Calls SWI MessageTrans_Lookup (0x41502)

MyError lookup(const Block& block, char const* token, char* buffer, int size,
               int& used,
               const char* param0 = nullptr, const char* param1 = nullptr,
               const char* param2 = nullptr, const char* param3 = nullptr);

MyError lookup(const Block& block, char const* token, char* buffer, int size,
               const char* param0 = nullptr, const char* param1 = nullptr,
               const char* param2 = nullptr, const char* param3 = nullptr);

// Translates a message token into a string (no substition)
//
// resultLen does not include terminator, which is '\n', not '\0'.
//
// In:      r0 - block
//          r1 - token
//          r2-r7 - 0
//
// Out:     r2 - result
//          r3 - used
//
// Calls SWI MessageTrans_Lookup (0x41502)
MyError lookup(const Block& block, char const* token,
               const char*& result, uint32_t& resultLen);

// Closes a message file
//
// In:      r0 - block
//
// Calls SWI MessageTrans_CloseFile (0x41504)

MyError closeFile(const Block& block);

// Translates a message token from an error-token view.
//
// In:      r0 - error token block (size dependent on errmess)
//          r1 - block
//          r2 - buffer (return buffer, must be max size)
//          r3 - size    =sizeof(_kernel_oserror) = 256
//          r4 - arg0
//          r5 - arg1
//          r6 - arg2
//          r7 - arg3
//
// Calls SWI MessageTrans_ErrorLookup (0x41506)

MyError errorLookup(const Error& error,
                    const Block& block,
                    OS::ErrorBlock& buffer,
                    const char* param0 = nullptr, const char* param1 = nullptr,
                    const char* param2 = nullptr, const char* param3 = nullptr);

/// Defines a constant MessageTrans error block.
///
/// Corresponds to the ObjAsm MakeInternatErrorBlock macro.
/// Creates `ErrorBlock_Name` as the storage object, using `ErrorNumber_Name`
/// as its error number.
///
/// @param Name Symbolic error name.
/// @param Tag MessageTrans token, specified as a string literal.
#define MAKE_INTERNAT_ERROR_BLOCK(Name,Tag) \
    const riscos::MessageTrans::ErrorBlock<sizeof(Tag)> \
        ErrorBlock_##Name = { { ErrorNumber_##Name }, Tag }

/// Declares a MessageTrans error block defined in another translation unit.
///
/// @param Name Symbolic error name.
/// @param Tag The same token literal used in the corresponding definition.
/// @see `MAKE_INTERNAT_ERROR_BLOCK()`
#define DECLARE_INTERNAT_ERROR_BLOCK(Name,Tag) \
    extern const riscos::MessageTrans::ErrorBlock<sizeof(Tag)> ErrorBlock_##Name

// Verify compatibility with the RISC OS error block ABI.
static_assert(offsetof(ErrorBlock<8>, header) == 0, "header not first");
static_assert(offsetof(ErrorBlock<8>, errmess) == 4, "errmess not at +4");

} } // namespace riscos::MessageTrans

#endif
