# OpenNT + Original Xbox Kernel Integration

This branch pins OpenNT beside the original Xbox kernel source so the hardware layer can be ported from OpenNT's standard x86 HAL while retaining the Xbox kernel/ABI.

## Pinned source trees

- OpenNT: `external/OpenNT`, upstream `Paolo-Maffei/OpenNT`, commit `5c5b979ec08c17d3ca2eb70e8aad62d26515d01c`.
- Original Xbox source: `xbox_leak_may_2020/xbox trunk/xbox/private/ntos`.

## Requested architecture

- Keep the original Xbox kernel executive and Xbox kernel exports as the target backend.
- Replace Xbox-only hardware initialization and hardware access with a PC HAL derived from OpenNT `base/hals/halx86`.
- The resulting target is one 32-bit IA-32 kernel image, not a separate host harness plus Xbox payload.
- The PC loader must enter the real kernel image through a validated PE32 entry/handoff. Do not fake Xbox ROM/MCPX keys or report the archived Multiboot harness as the Xbox kernel.

## Xbox header selection shim (added)

`integration/opennt_xbox_headers.h` is the first integration artifact. It selects the Xbox kernel headers (`ntos.h` and Xbox private HAL `halp.h`) for an imported OpenNT HAL translation unit. The Xbox include directories must precede OpenNT's include directories.

This shim establishes which declarations/layouts the port must target; it also selects `PC_COMPAT_NATIVE`, the existing native-PC branch in Xbox `xxhal.c`, and rejects simultaneous `PC_COMPAT_GUEST`. Force-include it in imported OpenNT HAL translation units and place the Xbox include directories first. It does **not** make OpenNT code automatically ABI-compatible. Do not include OpenNT's private `halp.h` after the shim. OpenNT HAL source files still require per-file adaptation where they reference OpenNT-only structures, fields, routines, or initialization contracts.

## PC-native HAL port profile (added)

Added `xbox trunk/xbox/private/ntos/halx/sources.pc` as a dedicated 32-bit PC-native HAL source profile. It defines `PC_COMPAT_NATIVE` and deliberately excludes the Xbox MCPX/SMC/SMBus/SCI/SuperIO modules (`smbussci.c`, `sciinta.asm`, `smbinta.asm`, `superio.asm`, `mcupdate.asm`). It retains the Xbox HAL's NT ABI while using the existing x86 PIC, CMOS/RTC, PIT clock, interrupt, PCI mechanism #1 and generic I/O routines. The existing `xxhal.c` and `pcisetup.c` already have `PC_COMPAT_NATIVE` branches that avoid Xbox LPC/MCPX initialization and fixed Xbox PCI assignments.

This is a first usable legacy-PC HAL profile for QEMU machines exposing 8259 PIC + PIT/RTC. It is **not** a full modern-PC HAL: LAPIC/IOAPIC routing, ACPI MADT integration, HPET, AP startup and DMA/IOMMU support remain outstanding. OpenNT HAL code has not been wholesale copied; its x86 behavior is the reference for subsequent per-routine ports.

## HAL source audit (verified)

OpenNT has a genuine x86 HAL under `base/hals/halx86`, including PIC/IRQ, clock, CMOS, PCI, processor and low-level assembly sources. The Xbox HAL is under `xbox trunk/xbox/private/ntos/halx/i386`.

These are related NT x86 HALs, but **not a safe drop-in replacement yet**:

- OpenNT's private HAL header includes `nthal.h`, OpenNT `hal.h` and `hali.h`; Xbox `halp.h` includes Xbox `ntos.h`, `hal.h`, `pci.h` and `smcdef.h`.
- OpenNT's 8259 definitions use `HIGHEST_LEVEL_FOR_8259 = 27`; the Xbox copy uses 26 and additionally defines SMBus/SCI vectors. Interrupt-level/vector assumptions must be reconciled with the Xbox kernel's dispatcher and IDT before using OpenNT interrupt assembly.
- OpenNT `hal.src` exports the NT HAL ABI (including IRQL, interrupt, port I/O and DMA routines). The Xbox kernel has its own internal HAL declarations and initialization phases (`HalInitSystemPhase0/Phase1`), so exports and calling conventions must be mapped explicitly.
- OpenNT's x86 HAL build is a legacy Microsoft `SOURCES`/DDK HAL target. The Xbox `halx` component is a library target built with Xbox-specific headers and libraries. A source-list substitution alone cannot produce a valid linked kernel.
- Xbox `xxhal.c` still contains the native Xbox initialization path: MCPX/southbridge PCI setup, SMC/SMBus/SCI handling and Xbox hardware-monitor writes. Those paths must not run on a PC.

## Required HAL replacement work

1. Freeze the Xbox kernel's actual HAL ABI: enumerate every imported HAL symbol, prototype, structure layout, IRQL value, interrupt vector and initialization phase.
2. Port/adapt OpenNT x86 implementations to that ABI. Do not copy OpenNT's `halp.h` or interrupt assembly blindly.
3. Implement PC platform discovery and routing (ACPI MADT, LAPIC/IOAPIC with PIC fallback), PCI config access, PIT/HPET timer selection, CMOS/RTC, physical-memory map and DMA mapping.
4. Remove Xbox-only MCPX, SMC, SMBus, SCI, LPC and board-specific calls from the PC build. Fail explicitly for unsupported Xbox-only services rather than returning fake success.
5. Link the Xbox kernel executive against this PC HAL, produce `xboxkrnl.exe`, inspect it as PE32/i386, and boot that exact image in QEMU with serial/debug evidence.

## Other verified blockers

- Xbox `ntos/init/sources.inc` declares `TARGETTYPE=LIBRARY` and builds `init.lib`; it is not the final kernel link target.
- Its link inputs include many Xbox-only libraries and legacy Microsoft build-environment variables/tooling.
- OpenNT's `base/ntos` is a complete NT executive tree, not a frontend library. Do not link its duplicate executive subsystems into the Xbox executive.
- The archived PC harness is deliberately not used as the kernel image.

## Status

OpenNT is pinned as a Git submodule on this integration branch. The Xbox-header shim selects Xbox declarations; `sources.pc` defines a reduced native-PC HAL build profile that excludes Xbox-only board services and reuses the Xbox HAL's standard x86 routines. This profile has not yet been compiled. It supports only the legacy PIC/PIT/RTC path; ACPI/APIC support is not complete. No `xboxkrnl.exe` has been produced and no combined kernel has been boot-tested.
