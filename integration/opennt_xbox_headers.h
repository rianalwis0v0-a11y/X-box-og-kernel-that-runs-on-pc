/*
 * OpenNT -> original Xbox header selection shim.
 *
 * Compile imported OpenNT x86 HAL translation units with this header forced
 * first (/FI on MSVC, -include on GCC/Clang). The Xbox tree must be first on
 * the include path:
 *   xbox trunk/xbox/private/ntos/inc
 *   xbox trunk/xbox/private/ntos/halx
 *   xbox trunk/xbox/private/ntos/halx/i386
 *
 * This selects the Xbox kernel's type/layout/prototype authority. It does not
 * make arbitrary OpenNT executive sources ABI-compatible with the Xbox kernel.
 */
#ifndef OPENNT_XBOX_HEADER_SHIM_H
#define OPENNT_XBOX_HEADER_SHIM_H

#ifndef _X86_
#define _X86_ 1
#endif

/*
 * Select the native-PC HAL path already present in the Xbox x86 HAL's
 * xxhal.c. This avoids the Xbox MCPX/LPC/SMC initialization path.
 * Do not combine this with PC_COMPAT_GUEST.
 */
#if defined(PC_COMPAT_GUEST)
#error "Choose native PC HAL or PC guest HAL, not both"
#endif
#ifndef PC_COMPAT_NATIVE
#define PC_COMPAT_NATIVE 1
#endif

/* Xbox NT kernel public + executive-private declarations. */
#include <ntos.h>

/*
 * Xbox HAL private header owns private structures, interrupt constants and
 * prototypes. Never include OpenNT's private halp.h after this.
 */
#include <halp.h>

#endif /* OPENNT_XBOX_HEADER_SHIM_H */
