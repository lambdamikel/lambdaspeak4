# Vendored SP0256 core

These files come from **[GmEsoft/SP0256_CTS256A-AL2](https://github.com/GmEsoft/SP0256_CTS256A-AL2)**
(GPL-3.0), whose LPC engine derives from **Joe Zbiciak's** Intellivoice
emulator in jzIntv (GPL-2.0-or-later). Both are compatible with LambdaSpeak's
GPL-3.

| File | What it is |
|---|---|
| `sp0256.c` / `sp0256.h` | the 12-pole LPC engine and SP0256 microsequencer |
| `sp0256_al2.cpp` / `.h` | the SP0256-AL2 mask ROM image and allophone labels |
| `types.h` | fixed-width integer typedefs |

The emulation is a real LPC reconstruction, not recorded samples, so pitch and
timing behave like the chip rather than like a sampler.

## Local changes

Kept to the minimum, each marked in the source:

1. **`types.h` — 64-bit correctness.** The fallback typedefs used
   `unsigned long` for `uint64_t`. That is 64 bits on a typical Linux host but
   **32 bits on RP2350 and every other 32-bit target**, which would silently
   truncate `ivoice_t::now` and `sound_current`. Any C99 compiler is now sent to
   `<stdint.h>` instead.

2. **`sp0256.c` — stack.** The interactive single-step debug block holds a
   1 KB buffer, which cost `sp0256_micro()` a **1112-byte stack frame** even
   though the code is unreachable on an embedded target — more than half of a
   Pico core's default 2 KB stack. Firmware builds define
   `SP0256_NO_STDIN_DEBUG` to compile it out; the host build keeps it.
   Verified not to change a single sample: the rendered WAVs are byte-identical
   before and after.

Nothing else is modified, so tracking upstream stays easy.
