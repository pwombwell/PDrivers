#ifndef RLIB_OS_ERROR_H
#define RLIB_OS_ERROR_H

#include <stddef.h>
#include <stdint.h>

// Detect inclusion of <kernel.h>.
#ifdef __kernel_h
#define RO_KERNEL_INCLUDED
#endif

// Detect inclusion of OSLib's os.h.
#ifdef os_H
#define RO_OSLIB_INCLUDED
#endif

// OSLib lets us forward-declare os_error, but the optional namespace
// means it isn't as reliable as you'd like.
#ifdef NAMESPACE_OSLIB
namespace OSLib { struct os_error; }
#define OSLIB_ERROR OSLib::os_error
#else
struct os_error;
#define OSLIB_ERROR os_error
#endif

#if defined(__CC_NORCROFT)
#define nullptr 0
typedef int nullptr_t;
#endif

// Not compatible with old versions of kernel.h as they use an anonymous struct.
struct _kernel_oserror;

namespace riscos {
namespace OS {

// TODO: Rename:
//   MyError to OS::Error.

/// Header of a variable-sized RISC OS error block.
///
/// The error number is immediately followed in memory by a null-terminated
/// message. The complete block occupies at most 256 bytes, but may be smaller.
///
/// Unlike `_kernel_oserror` and `os_error`, this structure does not imply that
/// storage exists beyond the message terminator.
///
/// Use `MyError` to hold a nullable reference to an error block.
/// Use `ErrorBlock` when storage for an error is required.
struct ErrorHeader {
    uint32_t errnum; ///< RISC OS error number.

    /// Returns the null-terminated message following the error number.
    /// @pre The header is part of a valid, complete error block.
    const char* str() const { return (const char*)((&errnum)+1); }

public: // FIXME: Should be private.
    // Copying a header alone would omit the trailing message.
    //ErrorHeader(const ErrorHeader&) = delete; // fixme: norcroft hates
    ErrorHeader& operator=(const ErrorHeader&) = delete;
};

/// Storage for a maximum-sized RISC OS error block.
///
/// Suitable for workspace and for preserving errors across subsequent SWIs
/// which may overwrite OS-owned error buffers.
///
/// Errors stored here should normally have undergone localisation.
/// A `MyError` referring to this block remains valid only for as long as
/// the block exists and its contents are retained.
struct ErrorBlock {
    ErrorHeader header;       ///< Error number.
    char        errmess[252]; ///< Null-terminated error message.

    /// Copies an error number and its associated message into this block.
    /// @param src Header of a complete error block.
    void copyFrom(const ErrorHeader& src);
};

/// Nullable, non-owning reference to a RISC OS error block.
///
/// A null reference represents success; a non-null reference represents
/// failure. The message should normally have undergone localisation.
///
/// Copying or assigning a `MyError` copies the reference, not the contents
/// of the underlying error block.
///
/// @warning MessageTrans-owned error blocks may be overwritten by subsequent
/// SWIs. If an error needs to exist over multiple SWIs, it must be copied,
/// perhaps using `ErrorBlock::copyFrom()`, to a non-stack based block.
class MyError {
public:
    /// Constructs a null error reference (success). Enables `return {};`.
    MyError() : m_ptr(nullptr) {}

    /// Constructs a null error reference (success). Enables `return nullptr;`
    /* explicit */ MyError(nullptr_t) : m_ptr(nullptr) { }

    /// References an existing, complete error block.
    /* explicit */ MyError(const ErrorHeader& ptr) : m_ptr(&ptr) { }

    /// References an error held in caller-owned storage.
    MyError(const ErrorBlock& block) : m_ptr(&block.header) {}

    /// Returns an error representing an allocation failure. Useful for modules
    /// using `malloc()`.
    static MyError OOM();

    /// Returns true if an error is present, false on success.
    /*explicit*/ operator bool() const { return m_ptr != nullptr; }

    /// Returns the underlying error header, or nullptr on success.
    const ErrorHeader* header() const { return m_ptr; }

    /// Returns the error number. Callers must check if there is an error first.
    uint32_t errnum() const { return m_ptr ? m_ptr->errnum : 0; }

    /// Returns the error message, or nullptr on success.
    const char* message() const { return m_ptr ? m_ptr->str() : nullptr; }

    /// Tests whether no error is present.
    bool operator==(nullptr_t) const { return m_ptr == nullptr; }

    /// Tests whether an error is present.
    bool operator!=(nullptr_t) const { return m_ptr != nullptr; }

    // RISC OS `_kernel_oserror*` ----------------------------------------------
    /// Wraps a conventional RISC OS error pointer (`_kernel_oserror*`).
    ///
    /// Unlike `_kernel_oserror`, MyError preserves constness and does not
    /// assume that the underlying error block occupies 256 bytes.
    /// @param error Error block pointer, or nullptr on success.
    /*explicit*/ MyError(const _kernel_oserror* error)
        : m_ptr((const ErrorHeader*)(const void*)error)
    { }

    /// Returns a conventional RISC OS error pointer (`_kernel_oserror*`).
    ///
    /// @warning The underlying block may be smaller than `_kernel_oserror`.
    /// Bytes beyond the message terminator must not be accessed.
    /// The returned pointer must not be used to modify read-only storage.
    _kernel_oserror* toKernelOSError() const { return (_kernel_oserror*)(void*)m_ptr; }

    // OSLib `os_error*` -------------------------------------------------------
    /// Wraps an error returned by OSLib.
    ///
    /// OSLib's `os_error` has the same size and constness limitations
    /// as `_kernel_oserror`.
    /// @param error Error block pointer, or nullptr on success.
    /*explicit*/ MyError(const OSLIB_ERROR* error) : m_ptr((const OS::ErrorHeader*)(const void*)error) {}

    /// Returns the error in the form required by OSLib.
    /// @see `toKernelOSError()`
    OSLIB_ERROR* toOSLib() const { return (OSLIB_ERROR*)(void*)m_ptr; }

private:
    const ErrorHeader* m_ptr; ///< Borrowed error block, or nullptr.
};

} } // namespace riscos::OS

#endif
