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
    BOOLEAN OverrideFound;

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
    OverrideFound = FALSE;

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
            OverrideFound = TRUE;
        }

        Offset += EntryLength;
    }

    UNREFERENCED_PARAMETER(OverrideFound);

    /* The Local APIC is memory-mapped and its base must be page-aligned. */
    if (Address == 0 || (Address & 0xFFF) != 0) {
        return FALSE;
    }

    *LocalApicAddress = Address;
    return TRUE;
}
