/* HIL-only GNU ld fragment. Pass before the board's normal -T script.
 * Startup clears [_sbss, _ebss). The C allocator starts at _end. */
SECTIONS
{
    .review_serial (NOLOAD) :
    {
        KEEP(*(.noinit.review_serial))
    }
}
INSERT AFTER .bss;

ASSERT(SIZEOF(.review_serial) == 4192, "Review witness size mismatch")
ASSERT(ADDR(.review_serial) >= _ebss, "Review witness overlaps startup zeroing")
ASSERT(ADDR(.review_serial) + SIZEOF(.review_serial) <= ADDR(._user_heap_stack),
       "Review witness overlaps application heap")
