# OpenNT + Original Xbox Kernel Integration

This branch pins OpenNT beside the original Xbox kernel source so the two codebases can be compared and integrated deliberately.

## Pinned source trees

- OpenNT: `external/OpenNT`, upstream `Paolo-Maffei/OpenNT`, commit `5c5b979ec08c17d3ca2eb70e8aad62d26515d01c`.
- Original Xbox source: `xbox_leak_may_2020/xbox trunk/xbox/private/ntos`, retained in this repository at the parent baseline.

## Integration rule

This is **not** a direct source concatenation. Both trees implement overlapping NT executive subsystems (executive, object manager, memory manager, scheduler/process manager, and I/O manager). Linking both implementations wholesale would create duplicate symbols and incompatible internal structures/boot assumptions.

The intended result is one 32-bit IA-32 kernel image with:
1. One selected executive implementation and one set of kernel object/dispatcher/memory-manager internals.
2. The original Xbox kernel ABI and Xbox-specific exports retained where compatible.
3. A PC HAL implementation behind the selected kernel's HAL contract (ACPI, PCI, interrupt controller, timer, DMA and platform memory map).
4. A PC boot path that enters the real kernel image using its documented entry contract. Xbox ROM/MCPX boot assumptions and cryptographic boot keys must not be faked.

## Verified blockers before a real link

- Xbox `ntos/init/sources.inc` declares `TARGETTYPE=LIBRARY` and builds `init.lib`; it is not the final kernel link target.
- Its link inputs include many Xbox-only libraries and legacy Microsoft build-environment variables/tooling.
- OpenNT's `base/ntos` has its own NT executive source tree and its own HAL family under `base/hals`; it is not a drop-in frontend library.
- The archived PC harness is deliberately not used as the kernel image.

## Required next engineering steps

1. Diff the Xbox and OpenNT public/internal kernel headers and select a single owner for each overlapping subsystem.
2. Establish the exact Xbox PE32 image layout, entry point, relocations, exports and boot handoff from matching build metadata.
3. Build the selected kernel objects with a reproducible IA-32 toolchain and resolve all non-platform dependencies explicitly.
4. Implement the PC HAL against the selected kernel's actual HAL ABI; do not silently stub Xbox-required services.
5. Produce `xboxkrnl.exe`, inspect it as PE32/i386, then boot it under QEMU with serial/debug output and report the actual result.

## Status

OpenNT is pinned as a Git submodule on this integration branch. No merged kernel executable has been produced or boot-tested yet. A successful QEMU test must execute the linked kernel entry point, not the archived Multiboot harness.
