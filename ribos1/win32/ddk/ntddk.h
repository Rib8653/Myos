/* RibOS - the kernel API for drivers (.sys files), for building them with
 * clang (see win32/README.md). The first half is the usual Windows kernel
 * names and types (DriverEntry, DbgPrint, ExAllocatePoolWithTag, ...); the
 * second half is RibOS's own, for the devices RibOS's machines have (virtio)
 * and for joining RibOS's network stack. Drivers import all of it from
 * ntoskrnl.exe, which is the RibOS kernel itself.
 *
 * RibOS's DRIVER_OBJECT is a cut-down one: it has the fields below and no
 * others, so a driver written for Windows has to be ported, not just rebuilt. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NTKERNELAPI __declspec(dllimport)
#define NTAPI
#define IN
#define OUT
#define OPTIONAL
#define VOID void

typedef void *PVOID;
typedef char CHAR, *PCHAR;
typedef const char *PCSTR;
typedef unsigned char UCHAR, *PUCHAR, BOOLEAN;
typedef short SHORT, CSHORT;
typedef unsigned short USHORT, WCHAR, *PWSTR;
typedef const unsigned short *PCWSTR;
typedef int LONG, NTSTATUS;
typedef unsigned int ULONG, *PULONG;
typedef long long LONGLONG;
typedef unsigned long long ULONGLONG, ULONG64, SIZE_T, ULONG_PTR;
typedef union { struct { ULONG LowPart; LONG HighPart; }; LONGLONG QuadPart; } LARGE_INTEGER, PHYSICAL_ADDRESS;

#define TRUE  1
#define FALSE 0
#define STATUS_SUCCESS              ((NTSTATUS)0x00000000)
#define STATUS_UNSUCCESSFUL         ((NTSTATUS)0xC0000001)
#define STATUS_NO_SUCH_DEVICE       ((NTSTATUS)0xC000000E)
#define STATUS_INSUFFICIENT_RESOURCES ((NTSTATUS)0xC000009A)
#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)

typedef struct _UNICODE_STRING {
    USHORT Length, MaximumLength;       /* in bytes */
    PWSTR  Buffer;
} UNICODE_STRING, *PUNICODE_STRING;

struct _DRIVER_OBJECT;
typedef VOID DRIVER_UNLOAD(struct _DRIVER_OBJECT *DriverObject);
typedef struct _DRIVER_OBJECT {
    CSHORT         Type, Size;
    ULONG          Flags;
    PVOID          DriverStart;         /* where the .sys was loaded */
    ULONG          DriverSize;
    ULONG          Reserved;
    UNICODE_STRING DriverName;          /* \Driver\<name> */
    DRIVER_UNLOAD *DriverUnload;
    PCSTR          Description;         /* RibOS: set this, and driverquery shows it */
} DRIVER_OBJECT, *PDRIVER_OBJECT;

typedef enum _POOL_TYPE { NonPagedPool = 0, NonPagedPoolNx = 512 } POOL_TYPE;
#define POOL_FLAG_NON_PAGED 0x40ULL

NTKERNELAPI ULONG  DbgPrint(PCSTR Format, ...);
NTKERNELAPI PVOID  ExAllocatePoolWithTag(POOL_TYPE PoolType, SIZE_T Bytes, ULONG Tag);
NTKERNELAPI PVOID  ExAllocatePool2(ULONG64 Flags, SIZE_T Bytes, ULONG Tag);
NTKERNELAPI VOID   ExFreePoolWithTag(PVOID P, ULONG Tag);
NTKERNELAPI VOID   ExFreePool(PVOID P);
NTKERNELAPI PVOID  MmAllocateContiguousMemory(SIZE_T Bytes, PHYSICAL_ADDRESS Highest);
NTKERNELAPI PHYSICAL_ADDRESS MmGetPhysicalAddress(PVOID Address);
NTKERNELAPI VOID   KeStallExecutionProcessor(ULONG Microseconds);
NTKERNELAPI VOID   KeQuerySystemTime(LARGE_INTEGER *Time);
NTKERNELAPI ULONG  KeQueryTimeIncrement(void);
NTKERNELAPI VOID   RtlInitUnicodeString(PUNICODE_STRING Dest, PCWSTR Source);
NTKERNELAPI ULONG  RtlRandomEx(PULONG Seed);
NTKERNELAPI int    _snprintf(char *Buffer, SIZE_T Count, const char *Format, ...);
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int   memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
char *strncpy(char *d, const char *s, size_t n);
#define RtlZeroMemory(d, n)    memset((d), 0, (n))
#define RtlCopyMemory(d, s, n) memcpy((d), (s), (n))

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath);

/* ---- RibOS: virtio devices --------------------------------------------------- */
#define RIB_VIRTIO_NET   1
#define RIB_VIRTIO_BLOCK 2
#define RIB_VIRTIO_INPUT 18
typedef struct _RIB_VIRTIO *PRIB_VIRTIO;    /* a device */
typedef struct _RIB_VIRTQ  *PRIB_VIRTQ;     /* one of its queues */

/* the Index'th device of a kind that no driver has claimed yet, or NULL */
NTKERNELAPI PRIB_VIRTIO RibVirtioFindDevice(ULONG DeviceId, ULONG Index);
/* claims the device and agrees on features (the ones wanted that it has) */
NTKERNELAPI BOOLEAN  RibVirtioStart(PRIB_VIRTIO Dev, ULONG64 WantedFeatures);
NTKERNELAPI ULONG64  RibVirtioFeatures(PRIB_VIRTIO Dev);
NTKERNELAPI ULONG    RibVirtioVersion(PRIB_VIRTIO Dev);     /* 1 legacy, 2 virtio 1.0 */
NTKERNELAPI UCHAR    RibVirtioReadConfig8(PRIB_VIRTIO Dev, ULONG Offset);
NTKERNELAPI VOID     RibVirtioReady(PRIB_VIRTIO Dev);
NTKERNELAPI PRIB_VIRTQ RibVirtqCreate(PRIB_VIRTIO Dev, USHORT Index, USHORT Size);
NTKERNELAPI USHORT   RibVirtqSize(PRIB_VIRTQ Q);
NTKERNELAPI VOID     RibVirtqSetBuffer(PRIB_VIRTQ Q, USHORT Slot, PVOID Buffer, ULONG Length, BOOLEAN DeviceWrites);
NTKERNELAPI VOID     RibVirtqPush(PRIB_VIRTQ Q, USHORT Slot);
NTKERNELAPI BOOLEAN  RibVirtqPop(PRIB_VIRTQ Q, PULONG Slot, PULONG Length);
NTKERNELAPI VOID     RibVirtqNotify(PRIB_VIRTIO Dev, PRIB_VIRTQ Q);

/* ---- RibOS: network cards -------------------------------------------------------- */
typedef struct _RIB_NET_CARD {
    CHAR    Name[40];
    UCHAR   Mac[6];
    PVOID   Context;
    LONG    (*Send)(PVOID Context, const VOID *Frame, ULONG Length);   /* 0 if sent */
    VOID    (*Poll)(PVOID Context);       /* hand received frames to RibNetReceive */
    BOOLEAN (*LinkUp)(PVOID Context);
} RIB_NET_CARD, *PRIB_NET_CARD;

/* adds the card to RibOS's network stack; the card must stay allocated */
NTKERNELAPI PVOID    RibNetRegister(PRIB_NET_CARD Card);
NTKERNELAPI VOID     RibNetReceive(PVOID Handle, const VOID *Frame, ULONG Length);

#ifdef __cplusplus
}
#endif
