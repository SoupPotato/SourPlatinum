#include "twlwifi.h"

typedef struct Sha1State {
    u32 h[5];
    u32 total;
    u32 bufLen;
    u8 buf[64];
} Sha1State;

typedef struct HmacKey {
    u32 inner[5];
    u32 outer[5];
} HmacKey;

static u32 Rol32(u32 x, int n)
{
    return (x << n) | (x >> (32 - n));
}

static void Sha1Block(u32 *h, const u8 *p)
{
    u32 w[16];
    u32 a, b, c, d, e, f, k, t;
    int i;

    for (i = 0; i < 16; i++) {
        w[i] = TwlGetBE32(p + i * 4);
    }

    a = h[0];
    b = h[1];
    c = h[2];
    d = h[3];
    e = h[4];

    for (i = 0; i < 80; i++) {
        if (i >= 16) {
            t = w[(i + 13) & 15] ^ w[(i + 8) & 15] ^ w[(i + 2) & 15] ^ w[i & 15];
            w[i & 15] = Rol32(t, 1);
        }

        if (i < 20) {
            f = (b & c) | (~b & d);
            k = 0x5A827999;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDC;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6;
        }

        t = Rol32(a, 5) + f + e + k + w[i & 15];
        e = d;
        d = c;
        c = Rol32(b, 30);
        b = a;
        a = t;
    }

    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
}

static void Sha1Init(Sha1State *s, const u32 *h, u32 total)
{
    int i;

    for (i = 0; i < 5; i++) {
        s->h[i] = h[i];
    }

    s->total = total;
    s->bufLen = 0;
}

static void Sha1Update(Sha1State *s, const u8 *data, u32 len)
{
    while (len > 0) {
        u32 n = 64 - s->bufLen;

        if (n > len) {
            n = len;
        }

        MI_CpuCopy8(data, s->buf + s->bufLen, n);
        s->bufLen += n;
        s->total += n;
        data += n;
        len -= n;

        if (s->bufLen == 64) {
            Sha1Block(s->h, s->buf);
            s->bufLen = 0;
        }
    }
}

static void Sha1Final(Sha1State *s, u8 *out)
{
    u32 bits = s->total * 8;
    u8 pad = 0x80;
    u8 zero = 0;
    u8 lenBytes[8];
    int i;

    Sha1Update(s, &pad, 1);

    while (s->bufLen != 56) {
        Sha1Update(s, &zero, 1);
    }

    for (i = 0; i < 4; i++) {
        lenBytes[i] = 0;
        lenBytes[4 + i] = (u8)(bits >> (24 - i * 8));
    }

    Sha1Update(s, lenBytes, 8);

    for (i = 0; i < 5; i++) {
        out[i * 4] = (u8)(s->h[i] >> 24);
        out[i * 4 + 1] = (u8)(s->h[i] >> 16);
        out[i * 4 + 2] = (u8)(s->h[i] >> 8);
        out[i * 4 + 3] = (u8)s->h[i];
    }
}

static const u32 sSha1Iv[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };

static void HmacInit(HmacKey *hk, const u8 *key, u32 keyLen)
{
    u8 block[64];
    u32 i;

    for (i = 0; i < 64; i++) {
        block[i] = (u8)((i < keyLen ? key[i] : 0) ^ 0x36);
    }

    for (i = 0; i < 5; i++) {
        hk->inner[i] = sSha1Iv[i];
    }

    Sha1Block(hk->inner, block);

    for (i = 0; i < 64; i++) {
        block[i] ^= 0x36 ^ 0x5C;
    }

    for (i = 0; i < 5; i++) {
        hk->outer[i] = sSha1Iv[i];
    }

    Sha1Block(hk->outer, block);
}

static void HmacCalc(const HmacKey *hk, const u8 *data, u32 len, u8 *out)
{
    Sha1State s;
    u8 digest[20];

    Sha1Init(&s, hk->inner, 64);
    Sha1Update(&s, data, len);
    Sha1Final(&s, digest);

    Sha1Init(&s, hk->outer, 64);
    Sha1Update(&s, digest, 20);
    Sha1Final(&s, out);
}

void TwlCrypto_CalcPmk(const u8 *ssid, u32 ssidLen, const u8 *pass, u32 passLen, u8 *pmk)
{
    HmacKey hk;
    u8 salt[36];
    u8 u[20];
    u8 t[20];
    u32 block, iter, i;

    HmacInit(&hk, pass, passLen);

    for (block = 1; block <= 2; block++) {
        MI_CpuCopy8(ssid, salt, ssidLen);
        salt[ssidLen] = 0;
        salt[ssidLen + 1] = 0;
        salt[ssidLen + 2] = 0;
        salt[ssidLen + 3] = (u8)block;

        HmacCalc(&hk, salt, ssidLen + 4, u);
        MI_CpuCopy8(u, t, 20);

        for (iter = 1; iter < 4096; iter++) {
            HmacCalc(&hk, u, 20, u);

            for (i = 0; i < 20; i++) {
                t[i] ^= u[i];
            }
        }

        MI_CpuCopy8(t, pmk + (block - 1) * 20, block == 1 ? 20 : 12);
    }
}

static int CompareBytes(const u8 *a, const u8 *b, u32 len)
{
    u32 i;

    for (i = 0; i < len; i++) {
        if (a[i] != b[i]) {
            return a[i] < b[i] ? -1 : 1;
        }
    }

    return 0;
}

void TwlCrypto_CalcPtk(const u8 *devMac, const u8 *apMac, const u8 *devNonce, const u8 *apNonce, const u8 *pmk, TwlPtk *ptk)
{
    static const char label[] = "Pairwise key expansion";
    HmacKey hk;
    u8 data[100];
    u8 out[80];
    u32 pos = sizeof(label);
    int i;

    MI_CpuCopy8(label, data, sizeof(label));

    if (CompareBytes(devMac, apMac, 6) < 0) {
        MI_CpuCopy8(devMac, data + pos, 6);
        MI_CpuCopy8(apMac, data + pos + 6, 6);
    } else {
        MI_CpuCopy8(apMac, data + pos, 6);
        MI_CpuCopy8(devMac, data + pos + 6, 6);
    }

    pos += 12;

    if (CompareBytes(devNonce, apNonce, 32) < 0) {
        MI_CpuCopy8(devNonce, data + pos, 32);
        MI_CpuCopy8(apNonce, data + pos + 32, 32);
    } else {
        MI_CpuCopy8(apNonce, data + pos, 32);
        MI_CpuCopy8(devNonce, data + pos + 32, 32);
    }

    pos += 64;

    HmacInit(&hk, pmk, 32);

    for (i = 0; i < 4; i++) {
        data[pos] = (u8)i;
        HmacCalc(&hk, data, pos + 1, out + i * 20);
    }

    MI_CpuCopy8(out, ptk, sizeof(TwlPtk));
}

void TwlCrypto_CalcMic(const u8 *kck, const u8 *data, u32 len, u8 *mic)
{
    HmacKey hk;
    u8 out[20];

    HmacInit(&hk, kck, 16);
    HmacCalc(&hk, data, len, out);
    MI_CpuCopy8(out, mic, 16);
}

static u8 sSbox[256];
static u8 sInvSbox[256];

static u8 Rol8(u8 x, int n)
{
    return (u8)((x << n) | (x >> (8 - n)));
}

static u8 XTime(u8 x)
{
    return (u8)((x << 1) ^ ((x & 0x80) ? 0x1B : 0));
}

static u8 GfMul(u8 x, u8 y)
{
    u8 r = 0;

    while (y) {
        if (y & 1) {
            r ^= x;
        }

        x = XTime(x);
        y >>= 1;
    }

    return r;
}

static void AesInitTables(void)
{
    u8 p = 1;
    u8 q = 1;
    int i;

    if (sSbox[0] == 0x63) {
        return;
    }

    do {
        p = (u8)(p ^ (p << 1) ^ ((p & 0x80) ? 0x1B : 0));
        q ^= (u8)(q << 1);
        q ^= (u8)(q << 2);
        q ^= (u8)(q << 4);

        if (q & 0x80) {
            q ^= 0x09;
        }

        sSbox[p] = (u8)(q ^ Rol8(q, 1) ^ Rol8(q, 2) ^ Rol8(q, 3) ^ Rol8(q, 4) ^ 0x63);
    } while (p != 1);

    sSbox[0] = 0x63;

    for (i = 0; i < 256; i++) {
        sInvSbox[sSbox[i]] = (u8)i;
    }
}

static void AesExpandKey(const u8 *key, u8 *rk)
{
    u8 rcon = 1;
    int i;

    MI_CpuCopy8(key, rk, 16);

    for (i = 16; i < 176; i += 4) {
        u8 t0 = rk[i - 4];
        u8 t1 = rk[i - 3];
        u8 t2 = rk[i - 2];
        u8 t3 = rk[i - 1];

        if ((i & 15) == 0) {
            u8 tmp = t0;

            t0 = (u8)(sSbox[t1] ^ rcon);
            t1 = sSbox[t2];
            t2 = sSbox[t3];
            t3 = sSbox[tmp];
            rcon = XTime(rcon);
        }

        rk[i] = (u8)(rk[i - 16] ^ t0);
        rk[i + 1] = (u8)(rk[i - 15] ^ t1);
        rk[i + 2] = (u8)(rk[i - 14] ^ t2);
        rk[i + 3] = (u8)(rk[i - 13] ^ t3);
    }
}

static void AesDecryptBlock(const u8 *rk, const u8 *in, u8 *out)
{
    u8 s[16];
    u8 t[16];
    int round, c, r;

    for (c = 0; c < 16; c++) {
        s[c] = (u8)(in[c] ^ rk[160 + c]);
    }

    for (round = 9; round >= 0; round--) {
        for (c = 0; c < 4; c++) {
            for (r = 0; r < 4; r++) {
                t[c * 4 + r] = sInvSbox[s[((c - r + 4) & 3) * 4 + r]];
            }
        }

        for (c = 0; c < 16; c++) {
            s[c] = (u8)(t[c] ^ rk[round * 16 + c]);
        }

        if (round > 0) {
            for (c = 0; c < 4; c++) {
                u8 a0 = s[c * 4];
                u8 a1 = s[c * 4 + 1];
                u8 a2 = s[c * 4 + 2];
                u8 a3 = s[c * 4 + 3];

                s[c * 4] = (u8)(GfMul(a0, 14) ^ GfMul(a1, 11) ^ GfMul(a2, 13) ^ GfMul(a3, 9));
                s[c * 4 + 1] = (u8)(GfMul(a0, 9) ^ GfMul(a1, 14) ^ GfMul(a2, 11) ^ GfMul(a3, 13));
                s[c * 4 + 2] = (u8)(GfMul(a0, 13) ^ GfMul(a1, 9) ^ GfMul(a2, 14) ^ GfMul(a3, 11));
                s[c * 4 + 3] = (u8)(GfMul(a0, 11) ^ GfMul(a1, 13) ^ GfMul(a2, 9) ^ GfMul(a3, 14));
            }
        }
    }

    MI_CpuCopy8(s, out, 16);
}

static BOOL AesKeyUnwrap(const u8 *kek, const u8 *in, u32 len, u8 *out)
{
    u8 rk[176];
    u8 a[8];
    u8 b[16];
    u32 n = len / 8 - 1;
    int j;
    u32 i, k;

    if (len < 24 || (len & 7) != 0) {
        return FALSE;
    }

    AesInitTables();
    AesExpandKey(kek, rk);

    MI_CpuCopy8(in, a, 8);
    MI_CpuCopy8(in + 8, out, n * 8);

    for (j = 5; j >= 0; j--) {
        for (i = n; i >= 1; i--) {
            u32 t = n * j + i;

            a[7] ^= (u8)t;
            a[6] ^= (u8)(t >> 8);

            MI_CpuCopy8(a, b, 8);
            MI_CpuCopy8(out + (i - 1) * 8, b + 8, 8);
            AesDecryptBlock(rk, b, b);
            MI_CpuCopy8(b, a, 8);
            MI_CpuCopy8(b + 8, out + (i - 1) * 8, 8);
        }
    }

    for (k = 0; k < 8; k++) {
        if (a[k] != 0xA6) {
            return FALSE;
        }
    }

    return TRUE;
}

BOOL TwlCrypto_DecryptGtk(const u8 *kek, const u8 *data, u32 len, TwlGtk *out)
{
    static const u8 gtkType[4] = { 0x00, 0x0F, 0xAC, 0x01 };
    u8 plain[256];
    u32 plainLen;
    u32 i = 0;
    BOOL found = FALSE;

    MI_CpuClear8(out, sizeof(TwlGtk));

    if (len > sizeof(plain) + 8 || !AesKeyUnwrap(kek, data, len, plain)) {
        return FALSE;
    }

    plainLen = len - 8;

    while (i + 2 <= plainLen) {
        u8 type = plain[i];
        u8 size = plain[i + 1];

        i += 2;

        if (i + size > plainLen) {
            break;
        }

        if (type == 0xDD && size >= 6 && (size == 0x16 || size == 0x26) && plain[i] == gtkType[0] && plain[i + 1] == gtkType[1] && plain[i + 2] == gtkType[2] && plain[i + 3] == gtkType[3]) {
            MI_CpuCopy8(plain + i, out, size);
            found = TRUE;
        }

        i += size;
    }

    return found;
}
