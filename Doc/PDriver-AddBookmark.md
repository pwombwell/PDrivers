# PDriver_MiscOp 3 · AddBookmark

This call adds an entry to the PDF viewer's outline. For clickable text in
printed contents or index pages, see [AddLink and AddLinkTarget](PDriver-AddLink.md).

Call `XPDriver_MiscOp` (&A015A). Success returns V clear and preserves R0–R7.
The driver copies the title and box during the call.

| Register | Value |
| --- | --- |
| R0 | 3 |
| R1 | Nonzero bookmark ID unique within this print job |
| R2 | Rectangle ID passed in R0 to `PDriver_GiveRectangle`, or zero in declaration mode |
| R3 | Flags. Bits 0–1 select the mode. Bits 2–31 must be zero. |
| R4 | Pointer to a word-aligned box of four signed words `x0, y0, x1, y1` in source OS units in mode 1, otherwise zero |
| R5 | Pointer to a nonempty, NUL-terminated UTF-8 title |
| R6 | Parent bookmark ID, or zero for a top-level entry |
| R7 | Outline order, lowest first. Ties are ordered by ID. |

An ID can be any nonzero 32-bit word, including an application's pointer to a
bookmark record. The driver uses the value as a key and never dereferences it.
Keep it stable and avoid reusing it for another bookmark in the same job.
For a flat outline, set R6 to zero and use the document's bookmark index in R7.

| Mode | Meaning |
| ---: | --- |
| 0 | Bookmark opens the whole output page. |
| 1 | Bookmark opens the target box on the output page. |
| 2 | Declare the bookmark's outline metadata for resolving parent IDs. The rectangle fields are ignored. |
| 3 | Reserved. |

## Calling sequence

1. Select the print job with `PDriver_SelectJob`.
2. For each output page, call `PDriver_GiveRectangle` as usual. Submit each
   bookmark after its matching rectangle has been queued and before
   `PDriver_DrawPage`. The rectangle ID must occur once among the queued
   rectangles, including when flags = 0.
3. Draw the page and exhaust the `PDriver_GetRectangle` loop as usual. Submit
   bookmarks once per page, outside that loop. End the job normally.

With flags = 1 the box uses the same coordinate system as the box passed to
`PDriver_GiveRectangle`. Both axes must have a positive extent. The driver
applies that rectangle's placement and transform. It uses the bounding box of
the transformed corners as the PDF destination.

The same bookmark ID can appear again when printing copies. Its first
submission defines the title, order and parent. Its first emitted destination
wins. Parents may arrive in any order.

Mode 2 is optional. It lets the driver follow the parent chain through a
bookmark on a skipped page. For example, suppose the outline is
`Chapter → Section → Detail` and only Chapter and Detail are printed. Declare
Section with Parent ID set to Chapter's ID. Detail then appears under Chapter
in the PDF. A declaration by itself has no destination or visible outline
entry. Submit declarations between pages in the selected job. Apps can use
just modes 0 and 1. If a parent was never submitted, its children appear at
the top level.

If the selected driver returns `PrintBadMiscOp` (&5D1), it does not support bookmarks. This can be safely ignored. PDriverPDF also uses PrintBadMiscOp for
invalid arguments and PrintBadRectangle for an invalid box or a missing or ambiguous
rectangle ID.
