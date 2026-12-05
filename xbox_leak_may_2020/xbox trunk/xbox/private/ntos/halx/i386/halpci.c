/*++

Module Name:

    halpci.c

Abstract:

    Read-only PCI configuration-space enumeration for native PC mode.
    Uses the HAL's serialized PCI mechanism #1 accessors; never changes
    command registers, BARs, bridge windows, or device state.

--*/

#include "halp.h"

#ifdef ALLOC_PRAGMA
#pragma alloc_text(INIT, HalpEnumeratePcPciDevices)
#endif

#define HALP_PCI_MAX_BUS       0xFF
#define HALP_PCI_MAX_DEVICE    31
#define HALP_PCI_MAX_FUNCTION  7

#define HALP_PCI_VENDOR_DEVICE 0x00
#define HALP_PCI_CLASS_REV     0x08
#define HALP_PCI_HEADER_TYPE   0x0C
#define HALP_PCI_BAR0          0x10
#define HALP_PCI_TYPE0_BAR_COUNT 6
#define HALP_PCI_TYPE1_BAR_COUNT 2
#define HALP_PCI_TYPE2_BAR_COUNT 1

static
BOOLEAN
HalpReadPcPciDword(
    IN ULONG BusNumber,
    IN ULONG DeviceNumber,
    IN ULONG FunctionNumber,
    IN ULONG RegisterNumber,
    OUT PULONG Value
    )
{
    ULONG SlotNumber;

    SlotNumber = (DeviceNumber << 3) | FunctionNumber;
    *Value = 0xFFFFFFFF;

    /*
     * HalReadPCISpace uses mechanism #1 and serializes the CF8/CFC
     * address/data pair against local interrupts.
     */
    HalReadPCISpace(BusNumber, SlotNumber, RegisterNumber, Value, sizeof(ULONG));

    return (*Value != 0xFFFFFFFF);
}

ULONG
HalpEnumeratePcPciDevices(
    VOID
    )
{
    ULONG BusNumber;
    ULONG DeviceNumber;
    ULONG FunctionNumber;
    ULONG FunctionLimit;
    ULONG VendorDevice;
    ULONG ClassRevision;
    ULONG Header;
    ULONG Bar;
    ULONG DeviceCount;
    ULONG BarIndex;
    ULONG BarCount;
    USHORT VendorId;
    USHORT DeviceId;
    UCHAR HeaderType;

    DeviceCount = 0;

    for (BusNumber = 0; BusNumber <= HALP_PCI_MAX_BUS; BusNumber++) {
        for (DeviceNumber = 0;
             DeviceNumber <= HALP_PCI_MAX_DEVICE;
             DeviceNumber++) {

            if (!HalpReadPcPciDword(BusNumber, DeviceNumber, 0,
                                    HALP_PCI_VENDOR_DEVICE, &VendorDevice)) {
                continue;
            }

            VendorId = (USHORT)(VendorDevice & 0xFFFF);
            DeviceId = (USHORT)(VendorDevice >> 16);

            if (VendorId == PCI_INVALID_VENDORID || VendorId == 0) {
                continue;
            }

            if (!HalpReadPcPciDword(BusNumber, DeviceNumber, 0,
                                    HALP_PCI_HEADER_TYPE, &Header)) {
                continue;
            }

            HeaderType = (UCHAR)((Header >> 16) & 0xFF);
            FunctionLimit = (HeaderType & 0x80) ?
                            HALP_PCI_MAX_FUNCTION : 0;

            for (FunctionNumber = 0;
                 FunctionNumber <= FunctionLimit;
                 FunctionNumber++) {

                if (FunctionNumber != 0) {
                    if (!HalpReadPcPciDword(BusNumber, DeviceNumber,
                                            FunctionNumber,
                                            HALP_PCI_VENDOR_DEVICE,
                                            &VendorDevice)) {
                        continue;
                    }

                    VendorId = (USHORT)(VendorDevice & 0xFFFF);
                    DeviceId = (USHORT)(VendorDevice >> 16);

                    if (VendorId == PCI_INVALID_VENDORID || VendorId == 0) {
                        continue;
                    }

                    if (!HalpReadPcPciDword(BusNumber, DeviceNumber,
                                            FunctionNumber,
                                            HALP_PCI_HEADER_TYPE, &Header)) {
                        continue;
                    }

                    HeaderType = (UCHAR)((Header >> 16) & 0xFF);
                }

                if (!HalpReadPcPciDword(BusNumber, DeviceNumber,
                                        FunctionNumber, HALP_PCI_CLASS_REV,
                                        &ClassRevision)) {
                    continue;
                }

                HalDbgPrint(("HAL PCI: %02lx:%02lx.%1lx "
                             "VID=%04x DID=%04x "
                             "Class=%02x Sub=%02x PI=%02x Rev=%02x "
                             "Header=%02x\n",
                             BusNumber, DeviceNumber, FunctionNumber,
                             VendorId, DeviceId,
                             (UCHAR)(ClassRevision >> 24),
                             (UCHAR)(ClassRevision >> 16),
                             (UCHAR)(ClassRevision >> 8),
                             (UCHAR)ClassRevision, HeaderType & 0x7F));

                /*
                 * BAR count depends on the PCI header layout:
                 * type 0 (endpoint) = 6, type 1 (PCI bridge) = 2,
                 * type 2 (CardBus bridge) = 1. Read only the firmware's
                 * current assignments; never probe by writing all ones.
                 */
                switch (HeaderType & 0x7F) {
                case 0:
                    BarCount = HALP_PCI_TYPE0_BAR_COUNT;
                    break;
                case 1:
                    BarCount = HALP_PCI_TYPE1_BAR_COUNT;
                    break;
                case 2:
                    BarCount = HALP_PCI_TYPE2_BAR_COUNT;
                    break;
                default:
                    BarCount = 0;
                    break;
                }

                for (BarIndex = 0; BarIndex < BarCount; BarIndex++) {
                    if (HalpReadPcPciDword(
                            BusNumber, DeviceNumber, FunctionNumber,
                            HALP_PCI_BAR0 + (BarIndex * sizeof(ULONG)),
                            &Bar) && Bar != 0) {
                        HalDbgPrint(("HAL PCI:   BAR%1lx=%08lx\n",
                                     BarIndex, Bar));
                    }
                }

                DeviceCount++;
            }
        }
    }

    HalDbgPrint(("HAL PCI: enumeration complete, %lu functions found\n",
                 DeviceCount));

    return DeviceCount;
}
