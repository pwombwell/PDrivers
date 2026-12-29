        AREA    |EscapeState$$code|, CODE, READONLY

        EXPORT  |escape_handler|

; Escape state needs a handler that does nothing. Older versions of cmunge
; (0.76) have a bug in their return handling of generic-veneers in 32-bit mode.
; If the veneer is entered in IRQ mode, it pushes registers onto the IRQ stack,
; but its return doesn't restore processor mode so pops them from the SVC stack.
;
; Given the bug, and since the escape handler is a single instruction, the
; overhead of setting up the C environment seems overkill.

escape_handler
        MOV     pc, lr

        END
