/* RibOS - virtio network card driver, as a kernel-mode PE driver (.sys).
 * The kernel loads it from C:\Windows\System32\drivers at start-up. */
#include <ntddk.h>

#define F_MAC    (1ULL << 5)
#define F_STATUS (1ULL << 16)
#define NRX 32
#define NTX 16
#define BUF 2048
#define TAG 'tenV'

typedef struct {
    PRIB_VIRTIO dev;
    PRIB_VIRTQ rx, tx;
    UCHAR *rx_buf[NRX], *tx_buf[NTX];
    BOOLEAN tx_busy[NTX];
    ULONG hdr_len;
    PVOID handle;
    RIB_NET_CARD card;
} VNET;

static VNET *vn;

static void reclaim_tx(void)
{
    ULONG id, len;
    while (RibVirtqPop(vn->tx, &id, &len))
        if (id < NTX)
            vn->tx_busy[id] = FALSE;
}

static LONG vnet_send(PVOID ctx, const VOID *frame, ULONG len)
{
    if (len + vn->hdr_len > BUF)
        return -1;
    reclaim_tx();
    int slot = -1;
    for (int i = 0; i < RibVirtqSize(vn->tx) && i < NTX; i++)
        if (!vn->tx_busy[i]) {
            slot = i;
            break;
        }
    if (slot < 0)
        return -1;
    RtlZeroMemory(vn->tx_buf[slot], vn->hdr_len);
    RtlCopyMemory(vn->tx_buf[slot] + vn->hdr_len, frame, len);
    RibVirtqSetBuffer(vn->tx, slot, vn->tx_buf[slot], vn->hdr_len + len, FALSE);
    vn->tx_busy[slot] = TRUE;
    RibVirtqPush(vn->tx, slot);
    RibVirtqNotify(vn->dev, vn->tx);
    return 0;
}

static VOID vnet_poll(PVOID ctx)
{
    ULONG id, len;
    BOOLEAN any = FALSE;
    while (RibVirtqPop(vn->rx, &id, &len)) {
        if (id < NRX && len > vn->hdr_len)
            RibNetReceive(vn->handle, vn->rx_buf[id] + vn->hdr_len, len - vn->hdr_len);
        RibVirtqPush(vn->rx, id);
        any = TRUE;
    }
    if (any)
        RibVirtqNotify(vn->dev, vn->rx);
    reclaim_tx();
}

static BOOLEAN vnet_link(PVOID ctx)
{
    if (!(RibVirtioFeatures(vn->dev) & F_STATUS))
        return TRUE;
    return RibVirtioReadConfig8(vn->dev, 6) & 1;
}

NTSTATUS DriverEntry(PDRIVER_OBJECT driver, PUNICODE_STRING registry)
{
    driver->Description = "virtio network card";
    PRIB_VIRTIO d = RibVirtioFindDevice(RIB_VIRTIO_NET, 0);
    if (!d) {
        DbgPrint("virtio_net: no virtio network card\n");
        return STATUS_NO_SUCH_DEVICE;
    }
    if (!RibVirtioStart(d, F_MAC | F_STATUS))
        return STATUS_UNSUCCESSFUL;
    vn = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof *vn, TAG);
    if (!vn)
        return STATUS_INSUFFICIENT_RESOURCES;
    RtlZeroMemory(vn, sizeof *vn);
    vn->dev = d;
    vn->hdr_len = RibVirtioVersion(d) >= 2 ? 12 : 10;
    vn->rx = RibVirtqCreate(d, 0, NRX);
    vn->tx = RibVirtqCreate(d, 1, NTX);
    if (!vn->rx || !vn->tx)
        return STATUS_UNSUCCESSFUL;
    PHYSICAL_ADDRESS any = { .QuadPart = -1 };
    for (int i = 0; i < RibVirtqSize(vn->rx) && i < NRX; i++) {
        vn->rx_buf[i] = MmAllocateContiguousMemory(BUF, any);
        RibVirtqSetBuffer(vn->rx, i, vn->rx_buf[i], BUF, TRUE);
        RibVirtqPush(vn->rx, i);
    }
    for (int i = 0; i < RibVirtqSize(vn->tx) && i < NTX; i++)
        vn->tx_buf[i] = MmAllocateContiguousMemory(BUF, any);

    if (RibVirtioFeatures(d) & F_MAC) {
        for (int i = 0; i < 6; i++)
            vn->card.Mac[i] = RibVirtioReadConfig8(d, i);
    } else {
        ULONG seed = 0x52696221;
        ULONG r = RtlRandomEx(&seed);
        UCHAR mac[6] = { 0x02, 0x52, 0x69, (UCHAR)(r >> 16), (UCHAR)(r >> 8), (UCHAR)r };   /* locally administered */
        RtlCopyMemory(vn->card.Mac, mac, 6);
    }
    RibVirtioReady(d);
    RibVirtqNotify(d, vn->rx);

    strncpy(vn->card.Name, "virtio network card", sizeof vn->card.Name - 1);
    vn->card.Context = vn;
    vn->card.Send = vnet_send;
    vn->card.Poll = vnet_poll;
    vn->card.LinkUp = vnet_link;
    vn->handle = RibNetRegister(&vn->card);
    DbgPrint("virtio_net: ready, MAC %02x:%02x:%02x:%02x:%02x:%02x\n", vn->card.Mac[0], vn->card.Mac[1],
             vn->card.Mac[2], vn->card.Mac[3], vn->card.Mac[4], vn->card.Mac[5]);
    return STATUS_SUCCESS;
}
