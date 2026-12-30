# PDriver_MiscOp 4 and 5 · Clickable links

Use these calls for links on a printed page, including index entries and
external URLs. The app draws the text and supplies the clickable box. The
driver adds an invisible link annotation over that box.

Both calls use `XPDriver_MiscOp` (&A015A). Success returns V clear and
preserves the input registers. The driver copies the box and any URL during
the call.

| Register | Reason 4 · AddLink | Reason 5 · AddLinkTarget |
| --- | --- | --- |
| R0 | 4 | 5 |
| R1 | Nonzero target ID for an internal link, or zero for a URL | Nonzero target ID |
| R2 | Rectangle ID passed to `PDriver_GiveRectangle` for the clickable box | Rectangle ID passed to `PDriver_GiveRectangle` for the destination |
| R3 | 0 for an internal link, 1 for an external URL | 0 to fit the target box, 1 to fit the whole output page |
| R4 | Pointer to the clickable box | Pointer to the target box in mode 0, otherwise zero |
| R5 | Pointer to a NUL-terminated absolute URL in mode 1, otherwise zero | Unused |

Bits 1–31 of R3 must be zero. A box is four word-aligned signed words
`x0, y0, x1, y1` in source OS units. Supply URLs in ASCII form, with
percent-encoding where needed.

Use the same target ID in R1 for the target and every link to it. A target ID
can be any nonzero 32-bit word, including the address of a record in the app's
links database. The driver uses the value as a key and never dereferences it.
Keep the ID stable and avoid reusing it for another target in the same job.
For a link that spans several lines, submit a box for each line with the same
target ID or URL.

## When to call

On each page, queue its rectangles with `PDriver_GiveRectangle`, submit the
links and targets on that page, then call `PDriver_DrawPage` and redraw as usual.
Every Rectangle ID used by a link or target must identify exactly one rectangle
queued for the upcoming output page. Both boxes use the same coordinate system
as that rectangle's source box and must have positive width and height when used.
The driver applies each rectangle's print transform and takes the bounding box
of its transformed corners. It also clips clickable boxes to the output page.

For example, submit an index entry's clickable box with Target ID 42 when
printing the index page. Submit target 42 when printing the page containing
the referenced heading. Either page can print first, and the same ID works
when both boxes are on one page. If the target page is skipped, the index
entry prints as ordinary text. If the target recurs, links open its first
printed location.

Target IDs are local to the selected job. To expose the same location in the
PDF viewer's outline as well, submit an [AddBookmark](PDriver-AddBookmark.md) call for it.

If the selected driver returns `PrintBadMiscOp` (&5D1), it does not support bookmarks. This can be safely ignored. PDriverPDF also uses PrintBadMiscOp for
invalid arguments or an invalid URL and PrintBadRectangle for an invalid box or a missing
or ambiguous rectangle ID.
