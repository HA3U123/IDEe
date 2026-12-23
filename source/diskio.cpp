#include "MicroBit.h"

extern "C" {
#include "ff.h"
#include "diskio.h"
}

#define CMD0    (0)
#define CMD1    (1)
#define ACMD41  (0x80 + 41)
#define CMD8    (8)
#define CMD9    (9)
#define CMD12   (12)
#define CMD16   (16)
#define CMD17   (17)
#define CMD18   (18)
#define ACMD23  (0x80 + 23)
#define CMD24   (24)
#define CMD25   (25)
#define CMD55   (55)
#define CMD58   (58)

#define CT_MMC      0x01
#define CT_SD1      0x02
#define CT_SD2      0x04
#define CT_SDC      (CT_SD1 | CT_SD2)
#define CT_BLOCK    0x08

static NRF52SPI* sd_spi = nullptr;
static MicroBitPin* sd_cs = nullptr;
static volatile DSTATUS Stat = STA_NOINIT;
static uint8_t CardType = 0;
static uint8_t LastInitError = 0;

void sd_set_pins(MicroBitPin& mosi, MicroBitPin& miso, MicroBitPin& sclk, MicroBitPin& cs) {
    sd_cs = &cs;
    sd_cs->setDigitalValue(1);

    if (sd_spi != nullptr) {
        delete sd_spi;
        sd_spi = nullptr;
    }

    sd_spi = new NRF52SPI(mosi, miso, sclk);
    sd_spi->setFrequency(250000);
    sd_spi->setMode(0);
}

uint8_t sd_get_last_init_error() {
    return LastInitError;
}

static inline void cs_high() { if (sd_cs) sd_cs->setDigitalValue(1); }
static inline void cs_low()  { if (sd_cs) sd_cs->setDigitalValue(0); }

static inline uint8_t spi_xfer(uint8_t data) {
    if (!sd_spi) return 0xFF;
    return (uint8_t)sd_spi->write(data);
}

static int wait_ready(uint32_t wt_ms) {
    uint64_t start = system_timer_current_time();
    do {
        if (spi_xfer(0xFF) == 0xFF) return 1;
    } while ((system_timer_current_time() - start) < wt_ms);
    return 0;
}

static void deselect_card() {
    cs_high();
    spi_xfer(0xFF);
}

static int select_card() {
    cs_low();
    spi_xfer(0xFF);
    if (wait_ready(500)) return 1;
    deselect_card();
    return 0;
}

static int rcvr_datablock(uint8_t* buff, uint32_t btr) {
    uint8_t token;
    uint64_t start = system_timer_current_time();
    do {
        token = spi_xfer(0xFF);
    } while ((token == 0xFF) && ((system_timer_current_time() - start) < 200));

    if (token != 0xFE) return 0;
    for (uint32_t i = 0; i < btr; i++) buff[i] = spi_xfer(0xFF);
    spi_xfer(0xFF);
    spi_xfer(0xFF);
    return 1;
}

static int xmit_datablock(const uint8_t* buff, uint8_t token) {
    if (!wait_ready(500)) return 0;
    spi_xfer(token);
    if (token != 0xFD) {
        for (uint32_t i = 0; i < 512; i++) spi_xfer(buff[i]);
        spi_xfer(0xFF);
        spi_xfer(0xFF);
        if ((spi_xfer(0xFF) & 0x1F) != 0x05) return 0;
    }
    return 1;
}

static uint8_t send_cmd(uint8_t cmd, uint32_t arg) {
    uint8_t n, res;
    if (cmd & 0x80) {
        cmd &= 0x7F;
        res = send_cmd(CMD55, 0);
        if (res > 1) return res;
    }
    if (cmd != CMD12) {
        deselect_card();
        if (!select_card()) return 0xFF;
    }
    spi_xfer(0x40 | cmd);
    spi_xfer((uint8_t)(arg >> 24));
    spi_xfer((uint8_t)(arg >> 16));
    spi_xfer((uint8_t)(arg >> 8));
    spi_xfer((uint8_t)arg);

    n = 0x01;
    if (cmd == CMD0) n = 0x95;
    if (cmd == CMD8) n = 0x87;
    spi_xfer(n);

    if (cmd == CMD12) spi_xfer(0xFF);
    n = 10;
    do {
        res = spi_xfer(0xFF);
    } while ((res & 0x80) && --n);
    return res;
}

extern "C" {

DSTATUS disk_initialize(BYTE pdrv) {
    uint8_t n, cmd, ty, ocr[4];
    uint64_t start;

    if (pdrv != 0 || !sd_spi || !sd_cs) return STA_NOINIT;

    LastInitError = 0;
    sd_spi->setFrequency(250000);

    cs_high();
    for (n = 0; n < 10; n++) spi_xfer(0xFF);

    ty = 0;
    if (send_cmd(CMD0, 0) == 1) {
        start = system_timer_current_time();
        if (send_cmd(CMD8, 0x1AA) == 1) {
            for (n = 0; n < 4; n++) ocr[n] = spi_xfer(0xFF);
            if (ocr[2] == 0x01 && ocr[3] == 0xAA) {
                while (((system_timer_current_time() - start) < 1000) && send_cmd(ACMD41, 1UL << 30)) {
                    fiber_sleep(1);
                }
                if ((system_timer_current_time() - start) < 1000) {
                    if (send_cmd(CMD58, 0) == 0) {
                        for (n = 0; n < 4; n++) ocr[n] = spi_xfer(0xFF);
                        ty = (ocr[0] & 0x40) ? (CT_SD2 | CT_BLOCK) : CT_SD2;
                    }
                } else LastInitError = 3;
            } else LastInitError = 2;
        } else {
            if (send_cmd(ACMD41, 0) <= 1) { ty = CT_SD1; cmd = ACMD41; }
            else { ty = CT_MMC; cmd = CMD1; }
            while (((system_timer_current_time() - start) < 1000) && send_cmd(cmd, 0)) fiber_sleep(1);
            if (((system_timer_current_time() - start) >= 1000) || send_cmd(CMD16, 512) != 0) {
                ty = 0; LastInitError = 3;
            }
        }
    } else LastInitError = 1;

    CardType = ty;
    deselect_card();

    if (ty) {
        Stat &= ~STA_NOINIT;
        LastInitError = 0;
        sd_spi->setFrequency(4000000);
    } else {
        Stat = STA_NOINIT;
    }
    return Stat;
}

DSTATUS disk_status(BYTE pdrv) { return (pdrv == 0) ? Stat : STA_NOINIT; }

DRESULT disk_read(BYTE pdrv, BYTE* buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !count) return RES_PARERR;
    if (Stat & STA_NOINIT) return RES_NOTRDY;
    DWORD sect = (DWORD)sector;
    if (!(CardType & CT_BLOCK)) sect *= 512;

    if (count == 1) {
        if ((send_cmd(CMD17, sect) == 0) && rcvr_datablock(buff, 512)) count = 0;
    } else {
        if (send_cmd(CMD18, sect) == 0) {
            do {
                if (!rcvr_datablock(buff, 512)) break;
                buff += 512;
            } while (--count);
            send_cmd(CMD12, 0);
        }
    }
    deselect_card();
    return count ? RES_ERROR : RES_OK;
}

DRESULT disk_write(BYTE pdrv, const BYTE* buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !count) return RES_PARERR;
    if (Stat & STA_NOINIT) return RES_NOTRDY;
    DWORD sect = (DWORD)sector;
    if (!(CardType & CT_BLOCK)) sect *= 512;

    if (count == 1) {
        if ((send_cmd(CMD24, sect) == 0) && xmit_datablock(buff, 0xFE)) count = 0;
    } else {
        if (CardType & CT_SDC) send_cmd(ACMD23, count);
        if (send_cmd(CMD25, sect) == 0) {
            do {
                if (!xmit_datablock(buff, 0xFC)) break;
                buff += 512;
            } while (--count);
            if (!xmit_datablock(0, 0xFD)) count = 1;
        }
    }
    deselect_card();
    return count ? RES_ERROR : RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void* buff) {
    DRESULT res = RES_ERROR;
    uint8_t n, csd[16];
    DWORD csize;
    if (pdrv != 0) return RES_PARERR;
    if (Stat & STA_NOINIT) return RES_NOTRDY;

    switch (cmd) {
        case CTRL_SYNC: if (select_card()) res = RES_OK; break;
        case GET_SECTOR_COUNT:
            if ((send_cmd(CMD9, 0) == 0) && rcvr_datablock(csd, 16)) {
                if ((csd[0] >> 6) == 1) {
                    csize = csd[9] + ((DWORD)csd[8] << 8) + ((DWORD)(csd[7] & 63) << 16) + 1;
                    *(LBA_t*)buff = csize << 10;
                } else {
                    n = (csd[5] & 15) + ((csd[10] & 128) >> 7) + ((csd[9] & 3) << 1) + 2;
                    csize = (csd[8] >> 6) + ((DWORD)csd[7] << 2) + ((DWORD)(csd[6] & 3) << 10) + 1;
                    *(LBA_t*)buff = csize << (n - 9);
                }
                res = RES_OK;
            }
            break;
        case GET_SECTOR_SIZE: *(WORD*)buff = 512; res = RES_OK; break;
        case GET_BLOCK_SIZE:  *(DWORD*)buff = 128; res = RES_OK; break;
        default: res = RES_PARERR;
    }
    deselect_card();
    return res;
}

DWORD get_fattime(void) {
    return ((DWORD)(2026 - 1980) << 25) | ((DWORD)12 << 21) | ((DWORD)24 << 16);
}

}
