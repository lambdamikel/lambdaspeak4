/*  LS4_HOT -- pin a function in SRAM on the card, a no-op on the host.  GPL-3.
 *
 *  The card executes from flash through an XIP cache that core 1 thrashes
 *  with DECtalk -- and, since the disc emulation, that the disc image in PSRAM
 *  streams through as well. Anything on a bus-timed path has to stay out of
 *  it. Guarded because most of these files also build for the host tests,
 *  where there is no such thing as flash. */
#ifndef LS4_HOT_H
#define LS4_HOT_H
#ifdef PICO_ON_DEVICE
#include "pico.h"
#define LS4_HOT(f) __not_in_flash_func(f)
#else
#define LS4_HOT(f) f
#endif

/*  And for DATA that hot code reads: a table it looks things up in.
 *
 *  Leaving `const` off is not enough. GCC sees a static array that nothing
 *  writes, promotes it to .rodata on its own, and .rodata is flash -- so the
 *  code runs from SRAM and fetches its answer through the XIP cache anyway.
 *  upd765_msr() did exactly that, twice: once as a switch GCC turned into a
 *  table, and again as the table written out to replace it. A section of its
 *  own is the only thing the compiler cannot second-guess. */
#ifdef PICO_ON_DEVICE
#define LS4_HOT_DATA __attribute__((section(".data.ls4_hot")))
#else
#define LS4_HOT_DATA
#endif
#endif
