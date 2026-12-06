#include "twlwifi.h"
#include <nitro/exi/ARM7/genPort.h>
#include <nitro/rtc/ARM7/gpio.h>

#define SDIO_BASE 0x04004A00

#define SDIO_CMD            0x000
#define SDIO_PORT_SEL       0x002
#define SDIO_PARAM0         0x004
#define SDIO_PARAM1         0x006
#define SDIO_STOP           0x008
#define SDIO_DATA16_BLK_CNT 0x00A
#define SDIO_RESP0          0x00C
#define SDIO_STAT0          0x01C
#define SDIO_STAT1          0x01E
#define SDIO_MASK           0x020
#define SDIO_CLK_CNT        0x024
#define SDIO_DATA16_BLK_LEN 0x026
#define SDIO_CARD_OPT       0x028
#define SDIO_DATA16_CNT     0x0D8
#define SDIO_RESET          0x0E0
#define SDIO_IRQ32          0x100
#define SDIO_DATA32_BLK_LEN 0x104
#define SDIO_DATA32_BLK_CNT 0x108
#define SDIO_DATA32_FIFO    0x10C

#define STAT0_CMDRESPEND 0x0001
#define STAT0_DATAEND    0x0004
#define STAT1_TXRQ       0x0200
#define STAT1_CMD_BUSY   0x4000
#define STAT1_ERRORS     0x807F

#define CMD_RESP_NONE 3

#define CMD52              0x0434
#define CMD53_READ         0x7C35
#define CMD53_READ_SINGLE  0x5C35
#define CMD53_WRITE        0x6C35
#define CMD5               0x0705
#define CMD3               0x0403
#define CMD7               0x0507

#define NDMA_CHANNEL 3
#define REG_NDMA_GCR  (*(vu32 *)0x04004100)
#define REG_NDMA_SRC  (*(vu32 *)(0x04004104 + NDMA_CHANNEL * 0x1C))
#define REG_NDMA_DST  (*(vu32 *)(0x04004108 + NDMA_CHANNEL * 0x1C))
#define REG_NDMA_LEN  (*(vu32 *)(0x0400410C + NDMA_CHANNEL * 0x1C))
#define REG_NDMA_BLEN (*(vu32 *)(0x04004110 + NDMA_CHANNEL * 0x1C))
#define REG_NDMA_CR   (*(vu32 *)(0x0400411C + NDMA_CHANNEL * 0x1C))

#define NDMA_ENABLE       0x80000000
#define NDMA_TWL_WIFI     (9 << 24)
#define NDMA_SRC_FIX      (2 << 13)
#define NDMA_DST_FIX      (2 << 10)
#define NDMA_BLOCK_32W    (32 << 16)

#define REG_SCFG_WL   (*(vu16 *)0x04004020)
#define REG_GPIO_WIFI (*(vu16 *)0x04004C04)
#define REG_I2C_DATA  (*(vu8 *)0x04004500)
#define REG_I2C_CNT   (*(vu8 *)0x04004501)

#define CHIP_ID_AR6002 0x02000001

#define BMI_DONE              0x1
#define BMI_WRITE_MEMORY      0x3
#define BMI_EXECUTE           0x4
#define BMI_LZ_STREAM_START   0xD
#define BMI_LZ_DATA           0xE
#define CHIP_ID_AR6014        0x0D000001

#define BMI_READ_SOC_REGISTER 0x6
#define BMI_WRITE_SOC_REGISTER 0x7
#define BMI_GET_TARGET_ID     0x8

typedef struct TwlSdioCtx {
    u16 address;
    u8 port;
    u8 busWidth;
    u16 blockSize;
    u16 clk;
    void *buffer;
    u32 size;
    u32 resp[4];
    u32 status;
    BOOL noBlockWrite;
} TwlSdioCtx;

static TwlSdioCtx sSdio;
static BOOL sInitialized;
static BOOL sGpioSaved;
static u16 sSavedGpio;
static u32 sHostInterestAddr;
static u32 sChipId;
static BOOL sHasLookahead;
static u32 sLookahead;
static u32 sDbgCmdCount;
static u32 sDbgCmdTimeouts;
static BOOL sFailDumped;

void TwlCard_Dbg(int index, u32 value)
{
    if (gTwlWifi != NULL) {
        gTwlWifi->status.dbg[index] = value;
    }
}

#define Dbg TwlCard_Dbg

static inline u16 SdioRead16(u32 reg)
{
    return *(vu16 *)(SDIO_BASE + reg);
}

static inline u32 SdioRead32(u32 reg)
{
    return *(vu32 *)(SDIO_BASE + reg);
}

static inline void SdioWrite16(u32 reg, u16 val)
{
    *(vu16 *)(SDIO_BASE + reg) = val;
}

static inline void SdioWrite32(u32 reg, u32 val)
{
    *(vu32 *)(SDIO_BASE + reg) = val;
}

static void SdioMask16(u32 reg, u16 clear, u16 set)
{
    SdioWrite16(reg, (u16)((SdioRead16(reg) & ~clear) | set));
}

void TwlSdio_Delay(u32 count)
{
    vu32 i;

    for (i = 0; i < count; i++) {
    }
}

static void NdmaInit(void)
{
    REG_NDMA_CR = 0;
    REG_NDMA_GCR = 0;
}

static BOOL NdmaWait(void)
{
    u32 i;

    for (i = 0; i < 1000000; i++) {
        if (!(REG_NDMA_CR & NDMA_ENABLE)) {
            return TRUE;
        }
    }

    return FALSE;
}

static void NdmaRead(void *dst, u32 len)
{
    REG_NDMA_SRC = SDIO_BASE + SDIO_DATA32_FIFO;
    REG_NDMA_DST = (u32)dst;
    REG_NDMA_LEN = len / 4;
    REG_NDMA_BLEN = 0x80 / 4;
    REG_NDMA_CR = NDMA_ENABLE | NDMA_BLOCK_32W | NDMA_TWL_WIFI | NDMA_SRC_FIX;
}

static void SdioControllerInit(void)
{
    SdioMask16(SDIO_IRQ32, 0x0800, 0);
    SdioMask16(SDIO_IRQ32, 0x1000, 0);
    SdioMask16(SDIO_IRQ32, 0, 0x0402);
    SdioMask16(SDIO_DATA16_CNT, 0x0022, 0x0002);
    SdioMask16(SDIO_DATA16_CNT, 0x0020, 0);
    SdioWrite16(SDIO_DATA32_BLK_LEN, 128);
    SdioWrite16(SDIO_DATA32_BLK_CNT, 1);
    SdioMask16(SDIO_RESET, 0x0003, 0);
    SdioMask16(SDIO_RESET, 0, 0x0003);
    SdioWrite32(SDIO_MASK, 0xFFFFFFFF);
    SdioMask16(0x0FC, 0, 0x00DB);
    SdioMask16(0x0FE, 0, 0x00DB);
    SdioMask16(SDIO_PORT_SEL, 3, 0);
    SdioWrite16(SDIO_CLK_CNT, 0x0020);
    SdioWrite16(SDIO_CARD_OPT, 0x40EE);
    SdioMask16(SDIO_IRQ32, 0x8000, 0);
    SdioMask16(SDIO_IRQ32, 0, 0x0100);
    SdioMask16(SDIO_IRQ32, 0x0100, 0);
    SdioMask16(SDIO_PORT_SEL, 3, 0);
    SdioWrite16(SDIO_DATA16_BLK_LEN, 128);
    SdioWrite16(SDIO_STOP, 0x0100);
}

static void SdioSetClock(u32 data)
{
    SdioMask16(SDIO_CLK_CNT, 0x100, 0);
    SdioMask16(SDIO_CLK_CNT, 0x2FF, (u16)(data & 0x2FF));
    SdioMask16(SDIO_CLK_CNT, 0, 0x100);
}

static void SdioSwitchDevice(void)
{
    SdioMask16(SDIO_PORT_SEL, 3, sSdio.port);
    SdioSetClock(sSdio.clk);

    if (sSdio.busWidth == 4) {
        SdioMask16(SDIO_CARD_OPT, 0x8000, 0);
    } else {
        SdioMask16(SDIO_CARD_OPT, 0, 0x8000);
    }
}

static void SdioStop(void)
{
    SdioWrite16(SDIO_STOP, 0x100);
}

static void SdioRecover(void)
{
    REG_NDMA_CR = 0;
    SdioStop();
    SdioWrite16(SDIO_STAT0, 0);
    SdioWrite16(SDIO_STAT1, 0);
    SdioMask16(SDIO_RESET, 0x0003, 0);
    SdioMask16(SDIO_RESET, 0, 0x0003);
    SdioControllerInit();
    SdioSwitchDevice();
    Dbg(1, ++sDbgCmdTimeouts | 0x10000);
}

static void SdioSendCommand(u16 cmd, u32 args)
{
    u8 *buffer = sSdio.buffer;
    u32 size = sSdio.size;
    u16 completion = 0;
    u16 stat0, stat1;
    BOOL isBlock = (cmd & 0x2000) != 0;
    BOOL isRead = (cmd & 0x1000) != 0;
    u32 timer;

    sSdio.status = 0;
    Dbg(3, ++sDbgCmdCount);

    if ((cmd >> 8 & 7) != CMD_RESP_NONE) {
        completion |= STAT0_CMDRESPEND;
    }

    if (cmd & 0x800) {
        completion |= STAT0_DATAEND;
    }

    if (buffer != NULL && ((u32)buffer & 3) != 0) {
        sSdio.status |= 4;
        return;
    }

    for (timer = 0; timer < 0x100000 && (SdioRead16(SDIO_STAT1) & STAT1_CMD_BUSY); timer++) {
    }

    if (timer >= 0x100000) {
        SdioRecover();
    }

    SdioWrite16(SDIO_STAT0, 0);
    SdioWrite16(SDIO_STAT1, 0);
    SdioWrite16(SDIO_PARAM0, (u16)(args & 0xFFFF));
    SdioWrite16(SDIO_PARAM1, (u16)(args >> 16));
    SdioWrite16(SDIO_DATA16_BLK_LEN, sSdio.blockSize);
    SdioWrite16(SDIO_DATA16_BLK_CNT, (u16)(size / sSdio.blockSize));
    SdioWrite16(SDIO_DATA32_BLK_LEN, sSdio.blockSize);
    SdioWrite16(SDIO_DATA32_BLK_CNT, (u16)(size / sSdio.blockSize));

    if (isBlock) {
        SdioWrite16(SDIO_DATA16_CNT, 0x0002);
        SdioWrite16(SDIO_IRQ32, isRead ? 0x0C02 : 0x1402);
    }

    SdioWrite16(SDIO_CMD, cmd);

    if (isBlock && buffer != NULL && isRead) {
        NdmaRead(buffer, size);
        return;
    }

    timer = 0;

    while (TRUE) {
        u16 cnt32;

        if (++timer == 0x40000) {
            sSdio.status |= 4;
            Dbg(1, ++sDbgCmdTimeouts);
            Dbg(5, ((u32)SdioRead16(SDIO_STAT1) << 16) | SdioRead16(SDIO_STAT0));
            return;
        }

        stat1 = SdioRead16(SDIO_STAT1);
        cnt32 = SdioRead16(SDIO_IRQ32);

        if ((cnt32 & 0x100) && isRead && buffer != NULL) {
            SdioMask16(SDIO_STAT1, 0x0100, 0);
            timer = 0;

            if (size >= sSdio.blockSize) {
                u8 *end = buffer + sSdio.blockSize;

                while (buffer != end) {
                    *(u32 *)buffer = SdioRead32(SDIO_DATA32_FIFO);
                    buffer += 4;
                }

                size -= sSdio.blockSize;
            }
        }

        if ((stat1 & STAT1_TXRQ) && !isRead && buffer != NULL) {
            SdioMask16(SDIO_STAT1, STAT1_TXRQ, 0);
            timer = 0;

            if (size >= sSdio.blockSize) {
                u8 *end = buffer + sSdio.blockSize;

                while (buffer != end) {
                    SdioWrite32(SDIO_DATA32_FIFO, *(u32 *)buffer);
                    buffer += 4;
                }

                size -= sSdio.blockSize;
            }
        }

        if (stat1 & STAT1_ERRORS) {
            sSdio.status |= 4;
            Dbg(5, ((u32)stat1 << 16) | SdioRead16(SDIO_STAT0));
            break;
        }

        {
            BOOL done = !(stat1 & STAT1_CMD_BUSY);

            if (isBlock) {
                stat0 = SdioRead16(SDIO_STAT0);
                done = (stat0 & STAT0_CMDRESPEND) && size == 0;
            }

            if (done) {
                stat0 = SdioRead16(SDIO_STAT0);

                if (stat0 & STAT0_CMDRESPEND) {
                    sSdio.status |= 1;
                }

                if (stat0 & STAT0_DATAEND) {
                    sSdio.status |= 2;
                }

                if ((stat0 & completion) == completion) {
                    break;
                }
            }
        }
    }

    SdioWrite16(SDIO_STAT0, 0);
    SdioWrite16(SDIO_STAT1, 0);

    if ((cmd >> 8 & 7) != CMD_RESP_NONE) {
        int i;

        for (i = 0; i < 4; i++) {
            sSdio.resp[i] = SdioRead16(SDIO_RESP0 + i * 4) | ((u32)SdioRead16(SDIO_RESP0 + i * 4 + 2) << 16);
        }
    }
}

static void CardCommand(u16 cmd, u32 args)
{
    sSdio.buffer = NULL;
    sSdio.size = 0;
    SdioSendCommand(cmd, args);
}

static int WriteFuncByte(u32 func, u32 addr, u8 val)
{
    CardCommand(CMD52, 0x80000000 | (func << 28) | ((addr & 0x1FFFF) << 9) | val);
    return (sSdio.status & 4) ? -1 : 0;
}

static u8 ReadFuncByte(u32 func, u32 addr)
{
    CardCommand(CMD52, (func << 28) | ((addr & 0x1FFFF) << 9));

    if (sSdio.status & 4) {
        return 0xFF;
    }

    return (u8)sSdio.resp[0];
}

u8 TwlCard_ReadFunc0(u32 addr)
{
    return ReadFuncByte(0, addr);
}

int TwlCard_WriteFunc0(u32 addr, u8 val)
{
    return WriteFuncByte(0, addr, val);
}

u8 TwlCard_ReadFunc1(u32 addr)
{
    return ReadFuncByte(1, addr);
}

static int WriteFunc1(u32 addr, u8 val)
{
    return WriteFuncByte(1, addr, val);
}

u32 TwlCard_ReadFunc1U32(u32 addr)
{
    return ReadFuncByte(1, addr) | ((u32)ReadFuncByte(1, addr + 1) << 8) | ((u32)ReadFuncByte(1, addr + 2) << 16) | ((u32)ReadFuncByte(1, addr + 3) << 24);
}

void TwlCard_WriteFunc1U32(u32 addr, u32 val)
{
    WriteFunc1(addr + 3, (u8)(val >> 24));
    WriteFunc1(addr + 2, (u8)(val >> 16));
    WriteFunc1(addr + 1, (u8)(val >> 8));
    WriteFunc1(addr, (u8)val);
}

static u32 sDbgNdmaTimeouts;
static u32 sDbgReadErrors;
static u32 sDbgPollHits;
static u32 sDbgStatusSeen;
static u32 sDbgPackets;

static int ReadFunc1Block(u32 addr, void *buf, u32 len)
{
    NdmaWait();
    SdioStop();
    sSdio.buffer = buf;
    sSdio.size = len;
    SdioSendCommand(CMD53_READ, (1 << 28) | (1 << 27) | (1 << 26) | ((addr & 0x1FFFF) << 9) | (len / sSdio.blockSize));
    SdioStop();

    if (!NdmaWait()) {
        sDbgNdmaTimeouts++;
    }

    if (sSdio.status & 4) {
        sDbgReadErrors++;
    }

    Dbg(2, (sDbgNdmaTimeouts << 16) | ((u32)sSdio.noBlockWrite << 8) | (sDbgReadErrors & 0xFF));

    if (sSdio.status & 4) {
        return -1;
    }

    return 0;
}

static int WriteFunc1Block(u32 addr, const void *buf, u32 len)
{
    NdmaWait();
    SdioStop();
    sSdio.buffer = (void *)buf;
    sSdio.size = len;
    SdioSendCommand(CMD53_WRITE, 0x80000000 | (1 << 28) | (1 << 27) | (1 << 26) | ((addr & 0x1FFFF) << 9) | (len / sSdio.blockSize));

    if (sSdio.status & 4) {
        Dbg(4, ((u32)SdioRead16(SDIO_STAT1) << 16) | SdioRead16(SDIO_IRQ32));
        SdioRecover();
        TwlCard_WriteFunc0(0x06, 0x01);
        sSdio.noBlockWrite = TRUE;
        sDbgNdmaTimeouts++;
    }

    Dbg(2, (sDbgNdmaTimeouts << 16) | ((u32)sSdio.noBlockWrite << 8) | (sDbgReadErrors & 0xFF));

    SdioStop();

    return (sSdio.status & 4) ? -1 : 0;
}

u32 TwlCard_ReadInternWord(u32 addr)
{
    TwlCard_WriteFunc1U32(0x47C, addr);
    return TwlCard_ReadFunc1U32(0x474);
}

void TwlCard_WriteInternWord(u32 addr, u32 data)
{
    TwlCard_WriteFunc1U32(0x474, data);
    TwlCard_WriteFunc1U32(0x478, addr);
}

u32 TwlCard_HostInterestAddr(void)
{
    return sHostInterestAddr;
}

static void WriteMbox0U32(u32 val, BOOL sendIrq)
{
    int i;

    for (i = 0; i < 4; i++) {
        WriteFunc1((i == 3 && sendIrq) ? 0xFF : 0, (u8)val);
        val >>= 8;
    }
}

static BOOL ReadMbox0U32(u32 *out, u32 timeoutMax)
{
    u32 timeout = 0;
    u32 val = 0;
    int i;

    while (!(TwlCard_ReadFunc1(F1_RX_LOOKAHEAD_VALID) & 1)) {
        if (++timeout >= timeoutMax) {
            return FALSE;
        }
    }

    for (i = 0; i < 4; i++) {
        val |= (u32)TwlCard_ReadFunc1(0xFF) << (i * 8);
    }

    *out = val;
    return TRUE;
}

static void MboxSendBytes(const u8 *data, u32 len)
{
    if (sSdio.noBlockWrite) {
        u16 addr = (u16)(0x4000 - len);
        u32 i;

        for (i = 0; i < len; i++) {
            WriteFunc1(addr, data[i]);

            if (++addr >= 0x4000) {
                addr = 0x3F80;
            }
        }
    } else {
        WriteFunc1Block(0x4000 - len, data, len);
    }
}

u8 *TwlCard_MboxOutBuffer(void)
{
    return gTwlWifi->mboxOut;
}

void TwlCard_SendMboxBuffer(u32 len)
{
    MboxSendBytes(gTwlWifi->mboxOut, (len + 0x7F) & ~0x7F);
}

void TwlCard_SendMboxPacket(u8 type, u8 ackType, const u8 *data, u16 len, u16 extra)
{
    u8 *out = gTwlWifi->mboxOut;

    if (len > TWLWIFI_MBOX_SIZE - 6) {
        len = TWLWIFI_MBOX_SIZE - 6;
    }

    out[0] = type;
    out[1] = ackType;
    TwlPutLE16(out + 2, len);
    TwlPutLE16(out + 4, extra);

    if (data != NULL) {
        MI_CpuCopy8(data, out + 6, len);
    }

    TwlCard_SendMboxBuffer(len + 6);
}

u16 TwlCard_ReadPacket(void)
{
    u8 *buf = gTwlWifi->mboxIn;
    u32 header;
    u8 pktType, ackPresent, ackLen;
    u16 len, fullLen, lenPkt, ackIdx;
    u8 *ackData;
    int timeout;

    for (timeout = 100; timeout > 0; timeout--) {
        if (TwlCard_ReadFunc1(F1_HOST_INT_STATUS) & 1) {
            break;
        }
    }

    if (timeout <= 0) {
        return 0;
    }

    if (sHasLookahead) {
        header = sLookahead;
        sHasLookahead = FALSE;
    } else {
        header = TwlCard_ReadFunc1U32(F1_RX_LOOKAHEAD0);
    }

    pktType = (u8)header;
    ackPresent = (u8)(header >> 8);
    len = (u16)(header >> 16);
    fullLen = (u16)((len + 6 + 0x7F) & ~0x7F);

    if (len > 0x2000 || fullLen > TWLWIFI_MBOX_SIZE) {
        int i;

        for (i = 0; i < 4; i++) {
            if (!(TwlCard_ReadFunc1(F1_HOST_INT_STATUS) & 1)) {
                break;
            }

            TwlCard_ReadFunc1(0xFF);
        }

        return 0;
    }

    ReadFunc1Block(0x4000 - fullLen, buf, fullLen);
    sDbgPackets++;
    gTwlWifi->status.stats[TWLWIFI_STAT_DBG_PKT] = (sDbgPackets << 16) | (header & 0xFFFF);
    gTwlWifi->status.stats[TWLWIFI_STAT_DBG_CMD] = (sDbgReadErrors << 24) | ((u32)(len & 0xFF) << 16) | TwlGetLE16(buf + 6);

    ackLen = ackPresent ? buf[4] : 0;

    if (ackLen > len) {
        ackLen = 0;
    }

    lenPkt = (u16)(len - ackLen);
    ackData = buf + 6 + lenPkt;

    if (lenPkt >= 2) {
        u16 cmd = TwlGetLE16(buf + 6);

        if (pktType == MBOXPKT_HTC) {
            TwlHtc_HandlePacket(cmd, buf + 8, lenPkt - 2);
        } else if (pktType == MBOXPKT_WMI) {
            TwlWmi_HandlePacket(cmd, buf + 8, lenPkt - 2);
        } else if (pktType >= 2 && pktType <= 5) {
            TwlWmi_HandleData(buf + 6, lenPkt);
        }
    }

    sHasLookahead = FALSE;
    ackIdx = 0;

    while (ackIdx + 2 <= ackLen) {
        u8 type = ackData[ackIdx++];
        u8 itemLen = ackData[ackIdx++];

        if (type == 2 && itemLen == 6 && !sHasLookahead && ackData[ackIdx] == 0xAA && ackData[ackIdx + 5] == 0x55) {
            sHasLookahead = TRUE;
            sLookahead = TwlGetLE32(ackData + ackIdx + 1);
        }

        ackIdx += itemLen;
    }

    return len;
}

void TwlCard_Poll(void)
{
    u32 status;
    int count;

    u8 intStatus;

    if (!sInitialized) {
        return;
    }

    intStatus = (u8)TwlCard_ReadFunc1(F1_HOST_INT_STATUS);
    sDbgStatusSeen |= intStatus;

    if (intStatus & 1) {
        sDbgPollHits++;
    }

    gTwlWifi->status.stats[TWLWIFI_STAT_DBG_IRQ] = ((sDbgNdmaTimeouts & 0xFF) << 24) | ((sDbgPollHits & 0xFF) << 16) | ((sDbgStatusSeen & 0xFF) << 8) | intStatus;

    if ((gTwlWifi->status.stats[TWLWIFI_STAT_LOOPS] & 0xFF) == 0) {
        gTwlWifi->status.stats[TWLWIFI_STAT_DBG_CMD] = (gTwlWifi->status.stats[TWLWIFI_STAT_DBG_CMD] & 0xFF000000) | (TwlCard_ReadFunc1U32(F1_HOST_INT_STATUS) >> 8);
    }

    if (!sFailDumped && (gTwlWifi->status.stats[TWLWIFI_STAT_LOOPS] & 0x3F) == 0) {
        u32 fs = TwlCard_ReadInternWord(sHostInterestAddr + 0x04);

        if (fs >= 0x500000 && fs < 0x580000) {
            int i;

            for (i = 0; i < 6; i++) {
                Dbg(i, TwlCard_ReadInternWord(fs + i * 4));
            }

            Dbg(6, fs);
            Dbg(7, TwlCard_ReadInternWord(sHostInterestAddr + 0x58));
            sFailDumped = TRUE;
        }
    }

    if (!(intStatus & 1)) {
        return;
    }

    status = TwlCard_ReadFunc1U32(F1_HOST_INT_STATUS);
    TwlCard_WriteFunc1U32(F1_HOST_INT_STATUS, status);

    for (count = 0; count < 16 && TwlCard_ReadPacket(); count++) {
    }
}

static void I2cWait(void)
{
    u32 i;

    for (i = 0; i < 0x100000 && (REG_I2C_CNT & 0x80); i++) {
    }
}

static void I2cWriteRegister(u8 device, u8 reg, u8 data)
{
    int attempt;

    for (attempt = 0; attempt < 8; attempt++) {
        I2cWait();
        REG_I2C_DATA = device;
        REG_I2C_CNT = 0xC2;
        I2cWait();
        TwlSdio_Delay(0x180);

        if (!(REG_I2C_CNT & 0x10)) {
            continue;
        }

        REG_I2C_DATA = reg;
        REG_I2C_CNT = 0xC0;
        I2cWait();
        TwlSdio_Delay(0x180);

        if (!(REG_I2C_CNT & 0x10)) {
            continue;
        }

        REG_I2C_DATA = data;
        REG_I2C_CNT = 0xC1;
        I2cWait();

        if (REG_I2C_CNT & 0x10) {
            return;
        }
    }
}

static void RtcWriteFout(u16 command, u8 value)
{
    OSIntrMode intr = OS_DisableInterrupts();

    EXIi_SelectRcnt(EXI_GPIOIF_GPIO);
    RTCi_GpioStart();
    RTCi_GpioSendCommand(command, 0);
    RTCi_GpioSendData(&value, 1);
    RTCi_GpioEnd();
    OS_RestoreInterrupts(intr);
}

static void SetStep(u32 step)
{
    gTwlWifi->status.stats[TWLWIFI_STAT_INIT_STEP] = step;
}

#include "boot.inc"

static void Boot_DelayMs(u32 ms)
{
    TwlWifi_Sleep(ms);
}

static void Boot_SetFout(void)
{
    RtcWriteFout(0x4E, 0x80);
    RtcWriteFout(0x2E, 0x00);
}

static void Boot_I2cWrite(u8 dev, u8 reg, u8 val)
{
    I2cWriteRegister(dev, reg, val);
}

static u32 Boot_IrqOff(void)
{
    return (u32)OS_DisableInterrupts();
}

static void Boot_IrqRestore(u32 old)
{
    OS_RestoreInterrupts((OSIntrMode)old);
}

static int WlanBoot(void)
{
    TwlBootResult boot;

    MI_CpuClear8(&boot, sizeof(boot));
    MI_CpuClear8(&sSdio, sizeof(sSdio));
    sSdio.clk = 0;
    sSdio.busWidth = 4;
    sSdio.blockSize = 128;
    sHasLookahead = FALSE;

    if (!sGpioSaved) {
        sSavedGpio = REG_GPIO_WIFI;
        sGpioSaved = TRUE;
    }

    NdmaInit();
    SetStep(1);
    Boot_Run(&boot);

    sSdio.address = (u16)sBootAddr;
    sChipId = boot.chip;
    sHostInterestAddr = BOOT_HI;
    Dbg(7, (boot.stage << 24) | ((boot.flags & 0xFF) << 16) | (boot.loops & 0xFFFF));

    if (boot.stage != 9) {
        Dbg(6, boot.fail);
        SetStep(0x40 | boot.stage);
        return -(int)(0x40 | boot.stage);
    }

    return 0;
}

static int WlanInitFinish(void)
{
    u32 eeprom;

    eeprom = TwlCard_ReadInternWord(sHostInterestAddr + 0x54);
    gTwlWifi->status.stats[TWLWIFI_STAT_FW_VERSION] = TwlCard_ReadInternWord(eeprom + 0x10);

    SetStep(9);
    sInitialized = TRUE;

    TwlCard_WriteFunc1U32(F1_INT_STATUS_ENABLE, 0x010300D1);
    TwlCard_WriteFunc0(0x4, 0x3);
    TwlWifi_Sleep(200);
    Dbg(6, TwlCard_ReadInternWord(sHostInterestAddr + 0x04));

    return 0;
}

int TwlCard_Init(void)
{
    int result;

    sInitialized = FALSE;
    TwlWmi_Init();
    sFailDumped = FALSE;

    result = WlanBoot();

    if (result != 0) {
        return result;
    }

    return WlanInitFinish();
}

void TwlCard_Deinit(void)
{
    if (sInitialized) {
        TwlCard_WriteFunc1U32(F1_INT_STATUS_ENABLE, 0);
        TwlCard_WriteFunc0(0x4, 0x0);
    }

    sInitialized = FALSE;

    if (sGpioSaved) {
        REG_GPIO_WIFI = sSavedGpio;
        sGpioSaved = FALSE;
    }
}

BOOL TwlCard_IsInitialized(void)
{
    return sInitialized && TwlWmi_IsReady();
}
