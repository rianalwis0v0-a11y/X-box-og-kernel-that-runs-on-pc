/*++
 
Module Name:
 
    halacpi.c
 
Abstract:
 
    Minimal ACPI MADT parser for discovering the processor Local APIC
    physical base address. The caller must supply a readable, already-mapped
    MADT table and its available byte length. This routine does not map
    physical memory, enable the APIC, or alter interrupt routing.
 
--*/

#include "halp.h"

#define HALP_ACPI_MADT_HEADER_SIZE       44
#define HALP_ACPI_MADT_TYPE_LAPIC_ADDR   5
#define HALP_ACPI_MADT_LAPIC_ADDR_SIZE   12
#define HALP_ACPI_MAX_TABLE_LENGTH       0x00100000

static ULONG
HalpAcpiReadUlong(
    IN const UCHAR *Bytes
    )
{
    return ((ULONG)Bytes[0]) |
           ((ULONG)Bytes[1] << 8) |
           ((ULONG)Bytes[2] << 16) |
           ((ULONG)Bytes[3] << 24);
}

static ULONGLONG
HalpAcpiReadUlonglong(
    IN const UCHAR *Bytes
    )
{
    return ((ULONGLONG)HalpAcpiReadUlong(Bytes)) |
           ((ULONGLONG)HalpAcpiReadUlong(Bytes + 4) << 32);
}

static BOOLEAN
HalpAcpiChecksumValid(
    IN const UCHAR *Bytes,
    IN ULONG Length
    )
{
    ULONG Index;
    UCHAR Sum;

    Sum = 0;
    for (Index = 0; Index < Length; Index++) {
        Sum = (UCHAR)(Sum + Bytes[Index]);
    }

    return (BOOLEAN)(Sum == 0);
}

/*
 * Parse an ACPI Multiple APIC Description Table (MADT).
 *
 * MadtTable must point to the beginning of the MADT (the "APIC" signature),
 * not to its first interrupt-controller entry. AvailableLength is the
 * number of readable bytes at that address.
 *
 * The MADT fixed header supplies a 32-bit Local APIC address. A type-5
 * Processor Local APIC Address Override entry, when present, supersedes it.
 * This Xbox x86 HAL interface returns a 32-bit physical address, so an
 * override above 4 GB is rejected rather than truncated.
 */
BOOLEAN
HalpParseMadtForLocalApicAddress(
    IN PVOID MadtTable,
    IN ULONG AvailableLength,
    OUT PULONG LocalApicAddress
    )
{
    const UCHAR *Table;
    ULONG TableLength;
    ULONG Offset;
    ULONG Address;
    ULONGLONG OverrideAddress;

    if (MadtTable == NULL || LocalApicAddress == NULL) {
        return FALSE;
    }

    *LocalApicAddress = 0;
    Table = (const UCHAR *)MadtTable;

    if (AvailableLength < HALP_ACPI_MADT_HEADER_SIZE) {
        return FALSE;
    }

    /* ACPI System Description Table signature: "APIC". */
    if (Table[0] != 'A' || Table[1] != 'P' ||
        Table[2] != 'I' || Table[3] != 'C') {
        return FALSE;
    }

    TableLength = HalpAcpiReadUlong(Table + 4);
    if (TableLength < HALP_ACPI_MADT_HEADER_SIZE ||
        TableLength > AvailableLength) {
        return FALSE;
    }

    if (!HalpAcpiChecksumValid(Table, TableLength)) {
        return FALSE;
    }

    Address = HalpAcpiReadUlong(Table + 36);

    Offset = HALP_ACPI_MADT_HEADER_SIZE;
    while (Offset < TableLength) {
        ULONG EntryLength;
        UCHAR EntryType;

        /* Every MADT entry begins with Type and Length bytes. */
        if (TableLength - Offset < 2) {
            return FALSE;
        }

        EntryType = Table[Offset];
        EntryLength = (ULONG)Table[Offset + 1];

        if (EntryLength < 2 || EntryLength > TableLength - Offset) {
            return FALSE;
        }

        if (EntryType == HALP_ACPI_MADT_TYPE_LAPIC_ADDR) {
            if (EntryLength < HALP_ACPI_MADT_LAPIC_ADDR_SIZE) {
                return FALSE;
            }

            OverrideAddress = HalpAcpiReadUlonglong(Table + Offset + 4);
            if ((OverrideAddress >> 32) != 0) {
                return FALSE;
            }

            Address = (ULONG)OverrideAddress;
        }

        Offset += EntryLength;
    }

    /* The Local APIC is memory-mapped and its base must be page-aligned. */
    if (Address == 0 || (Address & 0xFFF) != 0) {
        return FALSE;
    }

    *LocalApicAddress = Address;
    return TRUE;
}


/*
 * Discover and validate the firmware's MADT during native-PC HAL startup.
 * The MADT mapping returned by HalpFindMadt is released here after extracting
 * the Local APIC physical base. Interrupt routing is deliberately unchanged.
 */
BOOLEAN
HalpDiscoverPcLocalApicAddress(
    OUT PULONG LocalApicAddress
    )
{
    PUCHAR Madt;
    ULONG MadtLength;
    BOOLEAN Valid;

    if (LocalApicAddress == NULL) {
        return FALSE;
    }

    *LocalApicAddress = 0;
    Madt = (PUCHAR)HalpFindMadt();
    if (Madt == NULL) {
        return FALSE;
    }

    MadtLength = HalpAcpiReadUlong(Madt + 4);
    if (MadtLength < HALP_ACPI_MADT_HEADER_SIZE ||
        MadtLength > HALP_ACPI_MAX_TABLE_LENGTH) {
        MmUnmapIoSpace(Madt, MadtLength);
        return FALSE;
    }

    Valid = HalpParseMadtForLocalApicAddress(
        Madt,
        MadtLength,
        LocalApicAddress
        );

    MmUnmapIoSpace(Madt, MadtLength);
    return Valid;
}

#define HALP_ACPI_RSDP_SCAN_BASE       0x000E0000
#define HALP_ACPI_RSDP_SCAN_LENGTH     0x00020000
#define HALP_ACPI_RSDP_V1_LENGTH       20
#define HALP_ACPI_RSDP_V2_MIN_LENGTH   36
#define HALP_ACPI_SDT_HEADER_LENGTH   36

static BOOLEAN
HalpAcpiSignatureEquals(
    IN const UCHAR *Bytes,
    IN const CHAR *Signature,
    IN ULONG Length
    )
{
    ULONG Index;

    for (Index = 0; Index < Length; Index++) {
        if (Bytes[Index] != (UCHAR)Signature[Index]) {
            return FALSE;
        }
    }

    return TRUE;
}

/*
 * Locate the MADT through the firmware RSDP and its XSDT/RSDT.
 *
 * The returned MADT remains mapped with MmMapIoSpace; the caller owns
 * that mapping and must eventually release it with MmUnmapIoSpace.
 * This routine only discovers the table. It does not enable the APIC.
 */
PVOID
HalpFindMadt(
    VOID
    )
{
    PHYSICAL_ADDRESS PhysicalAddress;
    PUCHAR BiosWindow;
    PUCHAR Rsdp;
    PUCHAR RootTable;
    PUCHAR RootHeader;
    PUCHAR CandidateHeader;
    PUCHAR CandidateTable;
    PVOID Madt;
    ULONG Offset;
    ULONG RsdpLength;
    ULONG RootLength;
    ULONG EntrySize;
    ULONG EntryOffset;
    ULONG CandidateLength;
    ULONG RootAddress32;
    ULONGLONG RootAddress64;
    ULONGLONG CandidateAddress;
    BOOLEAN UseXsdt;
    BOOLEAN FoundRsdp;

    PhysicalAddress.QuadPart = HALP_ACPI_RSDP_SCAN_BASE;
    BiosWindow = (PUCHAR)MmMapIoSpace(
        PhysicalAddress,
        HALP_ACPI_RSDP_SCAN_LENGTH,
        MmCached
        );

    if (BiosWindow == NULL) {
        return NULL;
    }

    Rsdp = NULL;
    FoundRsdp = FALSE;

    /* The BIOS ACPI search window is scanned on 16-byte boundaries. */
    for (Offset = 0;
         Offset <= HALP_ACPI_RSDP_SCAN_LENGTH - HALP_ACPI_RSDP_V1_LENGTH;
         Offset += 16) {

        PUCHAR Probe;

        Probe = BiosWindow + Offset;
        if (!HalpAcpiSignatureEquals(
                Probe,
                "RSD PTR ",
                8)) {
            continue;
        }

        if (!HalpAcpiChecksumValid(
                Probe,
                HALP_ACPI_RSDP_V1_LENGTH)) {
            continue;
        }

        Rsdp = Probe;
        FoundRsdp = TRUE;
        break;
    }

    if (!FoundRsdp) {
        MmUnmapIoSpace(BiosWindow, HALP_ACPI_RSDP_SCAN_LENGTH);
        return NULL;
    }

    RootAddress32 = HalpAcpiReadUlong(Rsdp + 16);
    RootAddress64 = 0;
    UseXsdt = FALSE;

    if (Rsdp[15] >= 2) {
        RsdpLength = HalpAcpiReadUlong(Rsdp + 20);

        if (RsdpLength >= HALP_ACPI_RSDP_V2_MIN_LENGTH &&
            RsdpLength <= 4096 &&
            Offset + RsdpLength <= HALP_ACPI_RSDP_SCAN_LENGTH &&
            HalpAcpiChecksumValid(Rsdp, RsdpLength)) {

            RootAddress64 = HalpAcpiReadUlonglong(Rsdp + 24);
            if (RootAddress64 != 0 &&
                (RootAddress64 >> 32) == 0) {
                UseXsdt = TRUE;
            }
        }
    }

    MmUnmapIoSpace(BiosWindow, HALP_ACPI_RSDP_SCAN_LENGTH);

    if (UseXsdt) {
        CandidateAddress = RootAddress64;
        EntrySize = 8;
    } else {
        CandidateAddress = (ULONGLONG)RootAddress32;
        EntrySize = 4;
    }

    if (CandidateAddress == 0) {
        return NULL;
    }

    /*
     * Map the root table header first so its length can be bounded before
     * mapping the complete table.
     */
    PhysicalAddress.QuadPart = CandidateAddress;
    RootHeader = (PUCHAR)MmMapIoSpace(
        PhysicalAddress,
        HALP_ACPI_SDT_HEADER_LENGTH,
        MmCached
        );

    if (RootHeader == NULL) {
        return NULL;
    }

    if ((UseXsdt &&
         !HalpAcpiSignatureEquals(RootHeader, "XSDT", 4)) ||
        (!UseXsdt &&
         !HalpAcpiSignatureEquals(RootHeader, "RSDT", 4))) {
        MmUnmapIoSpace(RootHeader, HALP_ACPI_SDT_HEADER_LENGTH);
        return NULL;
    }

    RootLength = HalpAcpiReadUlong(RootHeader + 4);
    MmUnmapIoSpace(RootHeader, HALP_ACPI_SDT_HEADER_LENGTH);

    if (RootLength < HALP_ACPI_SDT_HEADER_LENGTH ||
        RootLength > HALP_ACPI_MAX_TABLE_LENGTH ||
        ((RootLength - HALP_ACPI_SDT_HEADER_LENGTH) % EntrySize) != 0) {
        return NULL;
    }

    PhysicalAddress.QuadPart = CandidateAddress;
    RootTable = (PUCHAR)MmMapIoSpace(
        PhysicalAddress,
        RootLength,
        MmCached
        );

    if (RootTable == NULL) {
        return NULL;
    }

    if (!HalpAcpiChecksumValid(RootTable, RootLength)) {
        MmUnmapIoSpace(RootTable, RootLength);
        return NULL;
    }

    Madt = NULL;
    for (EntryOffset = HALP_ACPI_SDT_HEADER_LENGTH;
         EntryOffset < RootLength;
         EntryOffset += EntrySize) {

        if (EntrySize == 8) {
            CandidateAddress =
                HalpAcpiReadUlonglong(RootTable + EntryOffset);
        } else {
            CandidateAddress =
                (ULONGLONG)HalpAcpiReadUlong(RootTable + EntryOffset);
        }

        /* This 32-bit HAL cannot map ACPI tables above 4 GB. */
        if (CandidateAddress == 0 ||
            (CandidateAddress >> 32) != 0) {
            continue;
        }

        PhysicalAddress.QuadPart = CandidateAddress;
        CandidateHeader = (PUCHAR)MmMapIoSpace(
            PhysicalAddress,
            HALP_ACPI_SDT_HEADER_LENGTH,
            MmCached
            );

        if (CandidateHeader == NULL) {
            continue;
        }

        if (!HalpAcpiSignatureEquals(CandidateHeader, "APIC", 4)) {
            MmUnmapIoSpace(
                CandidateHeader,
                HALP_ACPI_SDT_HEADER_LENGTH
                );
            continue;
        }

        CandidateLength = HalpAcpiReadUlong(CandidateHeader + 4);
        MmUnmapIoSpace(
            CandidateHeader,
            HALP_ACPI_SDT_HEADER_LENGTH
            );

        if (CandidateLength < HALP_ACPI_SDT_HEADER_LENGTH ||
            CandidateLength > HALP_ACPI_MAX_TABLE_LENGTH) {
            continue;
        }

        PhysicalAddress.QuadPart = CandidateAddress;
        CandidateTable = (PUCHAR)MmMapIoSpace(
            PhysicalAddress,
            CandidateLength,
            MmCached
            );

        if (CandidateTable == NULL) {
            continue;
        }

        if (HalpAcpiChecksumValid(CandidateTable, CandidateLength)) {
            Madt = CandidateTable;
            break;
        }

        MmUnmapIoSpace(CandidateTable, CandidateLength);
    }

    MmUnmapIoSpace(RootTable, RootLength);
    return Madt;
}
