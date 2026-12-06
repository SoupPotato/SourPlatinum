#define BOOT_SDIO_BASE 0x04004A00

#define BOOT_CMD            0x000
#define BOOT_PORT_SEL       0x002
#define BOOT_PARAM0         0x004
#define BOOT_PARAM1         0x006
#define BOOT_STOP           0x008
#define BOOT_DATA16_BLK_CNT 0x00A
#define BOOT_RESP0          0x00C
#define BOOT_STAT0          0x01C
#define BOOT_STAT1          0x01E
#define BOOT_MASK           0x020
#define BOOT_CLK_CNT        0x024
#define BOOT_DATA16_BLK_LEN 0x026
#define BOOT_CARD_OPT       0x028
#define BOOT_DATA16_CNT     0x0D8
#define BOOT_RESET          0x0E0
#define BOOT_IRQ32          0x100
#define BOOT_DATA32_BLK_LEN 0x104
#define BOOT_DATA32_BLK_CNT 0x108

#define BOOT_CMD52 0x0434
#define BOOT_CMD5  0x0705
#define BOOT_CMD3  0x0403
#define BOOT_CMD7  0x0507

#define BOOT_GPIO_WIFI (*(vu16 *)0x04004C04)
#define BOOT_SCFG_WL   (*(vu16 *)0x04004020)

#define BOOT_HI 0x00520000

typedef struct TwlBootResult {
    u32 stage;
    u32 flags;
    u32 rev;
    u32 chip;
    u32 bmiver;
    u32 hi58fin;
    u32 loops;
    u32 fail;
} TwlBootResult;

static void Boot_DelayMs(u32 ms);
static void Boot_SetFout(void);
static void Boot_I2cWrite(u8 dev, u8 reg, u8 val);
static u32 Boot_IrqOff(void);
static void Boot_IrqRestore(u32 old);

static u32 sBootStatus;
static u32 sBootResp;
static u32 sBootAddr;
static int sBootWidth4;

static u16 Boot_R16(u32 r)
{
    return *(vu16 *)(BOOT_SDIO_BASE + r);
}

static void Boot_W16(u32 r, u16 v)
{
    *(vu16 *)(BOOT_SDIO_BASE + r) = v;
}

static void Boot_M16(u32 r, u16 clr, u16 set)
{
    Boot_W16(r, (u16)((Boot_R16(r) & ~clr) | set));
}

static void Boot_CtrlInit(void)
{
    Boot_M16(BOOT_IRQ32, 0x0800, 0);
    Boot_M16(BOOT_IRQ32, 0x1000, 0);
    Boot_M16(BOOT_IRQ32, 0, 0x0402);
    Boot_M16(BOOT_DATA16_CNT, 0x0022, 0x0002);
    Boot_M16(BOOT_DATA16_CNT, 0x0020, 0);
    Boot_W16(BOOT_DATA32_BLK_LEN, 128);
    Boot_W16(BOOT_DATA32_BLK_CNT, 1);
    Boot_M16(BOOT_RESET, 0x0003, 0);
    Boot_M16(BOOT_RESET, 0, 0x0003);
    *(vu32 *)(BOOT_SDIO_BASE + BOOT_MASK) = 0xFFFFFFFF;
    Boot_M16(0x0FC, 0, 0x00DB);
    Boot_M16(0x0FE, 0, 0x00DB);
    Boot_M16(BOOT_PORT_SEL, 3, 0);
    Boot_W16(BOOT_CLK_CNT, 0x0020);
    Boot_W16(BOOT_CARD_OPT, 0x40EE);
    Boot_M16(BOOT_IRQ32, 0x8000, 0);
    Boot_M16(BOOT_IRQ32, 0, 0x0100);
    Boot_M16(BOOT_IRQ32, 0x0100, 0);
    Boot_M16(BOOT_PORT_SEL, 3, 0);
    Boot_W16(BOOT_DATA16_BLK_LEN, 128);
    Boot_W16(BOOT_STOP, 0x0100);
}

static void Boot_SwitchDevice(void)
{
    Boot_M16(BOOT_PORT_SEL, 3, 0);
    Boot_M16(BOOT_CLK_CNT, 0x100, 0);
    Boot_M16(BOOT_CLK_CNT, 0x2FF, 0);
    Boot_M16(BOOT_CLK_CNT, 0, 0x100);

    if (sBootWidth4) {
        Boot_M16(BOOT_CARD_OPT, 0x8000, 0);
    } else {
        Boot_M16(BOOT_CARD_OPT, 0, 0x8000);
    }
}

static void Boot_Send(u16 cmd, u32 arg)
{
    u32 t;
    u16 s1;

    sBootStatus = 0;

    while (Boot_R16(BOOT_STAT1) & 0x4000) {
    }

    Boot_W16(BOOT_STAT0, 0);
    Boot_W16(BOOT_STAT1, 0);
    Boot_W16(BOOT_PARAM0, (u16)(arg & 0xFFFF));
    Boot_W16(BOOT_PARAM1, (u16)(arg >> 16));
    Boot_W16(BOOT_DATA16_BLK_LEN, 128);
    Boot_W16(BOOT_DATA16_BLK_CNT, 0);
    Boot_W16(BOOT_DATA32_BLK_LEN, 128);
    Boot_W16(BOOT_DATA32_BLK_CNT, 0);
    Boot_W16(BOOT_CMD, cmd);

    for (t = 0;; t++) {
        if (t == 256 * 1024) {
            sBootStatus |= 4;
            return;
        }

        s1 = Boot_R16(BOOT_STAT1);

        if (s1 & 0x807F) {
            sBootStatus |= 4;
            break;
        }

        if (!(s1 & 0x4000) && (Boot_R16(BOOT_STAT0) & 1)) {
            sBootStatus |= 1;
            break;
        }
    }

    sBootResp = Boot_R16(BOOT_RESP0) | ((u32)Boot_R16(BOOT_RESP0 + 2) << 16);
    Boot_W16(BOOT_STAT0, 0);
    Boot_W16(BOOT_STAT1, 0);
}

static u8 Boot_Rd(u32 func, u32 addr)
{
    Boot_Send(BOOT_CMD52, (func << 28) | ((addr & 0x1FFFF) << 9));
    return (u8)sBootResp;
}

static void Boot_Wr(u32 func, u32 addr, u8 val)
{
    Boot_Send(BOOT_CMD52, 0x80000000 | (func << 28) | ((addr & 0x1FFFF) << 9) | val);
}

static void Boot_Wr1U32(u32 addr, u32 val)
{
    Boot_Wr(1, addr + 3, (u8)(val >> 24));
    Boot_Wr(1, addr + 2, (u8)(val >> 16));
    Boot_Wr(1, addr + 1, (u8)(val >> 8));
    Boot_Wr(1, addr, (u8)val);
}

static u32 Boot_Rd1U32(u32 addr)
{
    u32 v = 0;
    int i;

    for (i = 0; i < 4; i++) {
        v |= (u32)Boot_Rd(1, addr + i) << (i * 8);
    }

    return v;
}

static u32 Boot_RdIntern(u32 addr)
{
    Boot_Wr1U32(0x47C, addr);
    return Boot_Rd1U32(0x474);
}

static void Boot_WrIntern(u32 addr, u32 val)
{
    Boot_Wr1U32(0x474, val);
    Boot_Wr1U32(0x478, addr);
}

static void Boot_MboxW(u32 val, int irq)
{
    int i;

    for (i = 0; i < 4; i++) {
        Boot_Wr(1, (i == 3 && irq) ? 0xFF : 0, (u8)val);
        val >>= 8;
    }
}

static int Boot_MboxR(u32 *out, u32 timeoutMax)
{
    u32 t = 0;
    u32 v = 0;
    int i;

    while (!(Boot_Rd(1, 0x405) & 1) && ++t < timeoutMax) {
    }

    if (!(Boot_Rd(1, 0x405) & 1)) {
        return 0;
    }

    for (i = 0; i < 4; i++) {
        v |= (u32)Boot_Rd(1, 0xFF) << (i * 8);
    }

    *out = v;
    return 1;
}

static u32 Boot_BmiReadReg(u32 addr)
{
    u32 v = 0xFFFFFFFF;

    Boot_MboxW(6, 0);
    Boot_MboxW(addr, 1);
    Boot_MboxR(&v, 100000);
    return v;
}

static void Boot_BmiWriteReg(u32 addr, u32 val)
{
    Boot_MboxW(7, 0);
    Boot_MboxW(addr, 0);
    Boot_MboxW(val, 1);
}

static void Boot_Run(TwlBootResult *r)
{
    u32 ocr = 0;
    u32 t;
    u32 v;
    u32 irq;
    u8 bus;

    r->stage = 0;
    sBootAddr = 0;

    Boot_CtrlInit();
    sBootWidth4 = 0;
    Boot_SwitchDevice();

    BOOT_GPIO_WIFI = (u16)(BOOT_GPIO_WIFI & ~0x0100);
    Boot_DelayMs(5);

    Boot_SetFout();
    Boot_I2cWrite(0x4A, 0x30, 0x13);
    BOOT_SCFG_WL = 1;

    sBootWidth4 = 1;
    Boot_SwitchDevice();
    Boot_DelayMs(7);

    Boot_Rd(0, 0x00);

    if (sBootStatus & 4) {
        sBootWidth4 = 0;
        Boot_SwitchDevice();
        r->flags |= 0x01;
    }

    r->stage = 1;
    Boot_W16(BOOT_STOP, 0x100);

    for (;;) {
        for (;;) {
            Boot_Send(BOOT_CMD5, ocr);

            if (sBootStatus & 4) {
                r->flags |= 0x02;
                goto skip_opcond;
            }

            if (sBootStatus & 1) {
                break;
            }
        }

        ocr = sBootResp & 0xFFFFFF;

        if (sBootResp & 0x80000000) {
            break;
        }
    }

    Boot_Send(BOOT_CMD3, 0);

    if (sBootStatus & 4) {
        r->flags |= 0x04;
        return;
    }

    sBootAddr = sBootResp >> 16;
    Boot_Send(BOOT_CMD7, sBootAddr << 16);

    if (sBootStatus & 4) {
        r->flags |= 0x08;
        return;
    }

skip_opcond:
    r->stage = 2;

    irq = Boot_IrqOff();
    Boot_Wr(0, 0x02, 0x00);
    Boot_Wr(0, 0x02, 0x02);
    Boot_IrqRestore(irq);
    Boot_DelayMs(7);

    Boot_Send(BOOT_CMD52, 0x07 << 9);

    if (sBootStatus & 4) {
        r->flags |= 0x10;
        return;
    }

    bus = (u8)(sBootResp | 0x82);
    Boot_Wr(0, 0x07, bus);
    sBootWidth4 = 1;
    Boot_SwitchDevice();
    Boot_Wr(0, 0x12, 0x02);
    Boot_Wr(0, 0x110, 128);
    Boot_Wr(0, 0x111, 0);
    Boot_Wr(0, 0x10, 128);
    Boot_Wr(0, 0x11, 0);
    Boot_DelayMs(7);

    r->rev = Boot_Rd(0, 0x00);

    if (sBootStatus & 4) {
        r->flags |= 0x20;
        return;
    }

    r->stage = 3;
    Boot_Wr(0, 0x02, 0x02);

    for (t = 0; Boot_Rd(0, 0x03) != 0x02; t++) {
        if (t > 200000) {
            r->flags |= 0x40;
            return;
        }
    }

    r->stage = 4;
    r->chip = Boot_RdIntern(0x40EC);

    r->stage = 5;
    Boot_WrIntern(0x4000, 0x00000100);
    Boot_DelayMs(8);

    Boot_MboxW(8, 1);
    v = 0;

    if (!Boot_MboxR(&v, 1000)) {
        r->bmiver = 0xFFFFFFFF;
        r->flags |= 0x80;
        return;
    }

    if (v == 0xFFFFFFFF) {
        u32 len = 0;

        Boot_MboxR(&len, 100000);
        Boot_MboxR(&v, 100000);

        for (t = 0; len != 0xFFFFFFFF && t + 2 < len / 4; t++) {
            u32 dummy;
            Boot_MboxR(&dummy, 100000);
        }
    }

    r->bmiver = v;
    r->stage = 6;

    Boot_WrIntern(BOOT_HI, 2);
    Boot_BmiWriteReg(0x0180C0, Boot_BmiReadReg(0x0180C0) | 0x8);
    Boot_BmiWriteReg(0x0040C4, Boot_BmiReadReg(0x0040C4) | 1);
    Boot_BmiWriteReg(0x004028, 0x5);
    Boot_BmiWriteReg(0x004020, 0x0);

    r->stage = 7;
    Boot_WrIntern(BOOT_HI + 0x6C, 0x80);
    Boot_WrIntern(BOOT_HI + 0x74, 0x63);
    Boot_MboxW(1, 1);

    r->stage = 8;

    for (t = 0; t < 3000; t++) {
        v = Boot_RdIntern(BOOT_HI + 0x58);

        if (v == 1) {
            break;
        }

        Boot_DelayMs(1);
    }

    r->loops = t;
    r->hi58fin = v;
    r->fail = Boot_RdIntern(BOOT_HI + 0x04);

    if (v == 1) {
        r->stage = 9;
    }
}
