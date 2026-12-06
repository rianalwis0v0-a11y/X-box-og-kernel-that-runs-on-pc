/*
 * OpenNT -> original Xbox header selection shim.
 *
 * Include this before compiling any imported OpenNT x86 HAL translation unit.
 * The Xbox tree must be first on the include path:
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

/* Xbox NT kernel public + executive-private declarations. */
#include <ntos.h>

/*
 * The Xbox HAL private header owns the HAL's private structures, interrupt
 * constants and prototypes. Do not include OpenNT's private halp.h after this.
 */
#include <halp.h>

#endif /* OPENNT_XBOX_HEADER_SHIM_H */
