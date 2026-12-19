/* seam_sect.h (audit harness, --selftest-seam): every mutable static of the per-tank modules (progression, notice,
   setup, collection, shelf) goes into two sections of their own, so the harness can run TWO tanks each with its own
   progression by swapping the sections' bytes (as a reboot would zero them). Force-included for those files only. */
#if defined(__APPLE__) && defined(__clang__) && __clang_major__ >= 14
/* #pragma clang section is only defined for ELF; Apple clang 13 (Xcode 13 on
   macOS 12) mishandles it on Mach-O and aborts with an empty section
   specifier. On that compiler the two-progression harness is skipped. */
#pragma clang section bss="__DATA,__ptseamb" data="__DATA,__ptseamd"
#endif
