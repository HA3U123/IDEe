#include "pxt.h"

extern "C" {
#include "ff.h"
#include "diskio.h"
}

// Команды SD (SPI режим)
#define CMD0    (0)         // GO_IDLE_STATE
#define CMD1    (1)         // SEND_OP_COND (MMC)
#define ACMD41  (0x80 + 41) // SEND_OP_COND (SDC)
#define CMD8    (8)         // SEND_IF_COND
#define CMD9    (9)         // SEND_CSD
#define CMD10   (10)        // SEND_CID
#define CMD12   (12)        // STOP_TRANSMISSION
#define CMD13   (13)        // SEND_STATUS
#define ACMD13  (0x80 + 13) // SD_STATUS (SDC)
#define CMD16   (16)        // SET_BLOCKLEN
#define CMD17   (17)        // READ_SINGLE_BLOCK
#define CMD18   (18)        // READ_MULTIPLE_BLOCK
#define CMD23   (23)        // SET_BLOCK_COUNT (MMC)
#define ACMD23  (0x80 + 23) // SET_WR_BLK_ERASE_COUNT (SDC)
#define CMD24   (24)        // WRITE_BLOCK
#define CMD25   (25)        // WRITE_MULTIPLE_BLOCK
#define CMD32   (32)        // ERASE_ER_BLK_START
#define CMD33   (33)        // ERASE_ER_BLK_END
#define CMD38   (38)        // ERASE
#define CMD55   (55)        // APP_CMD
#define CMD58   (58)        // READ_OCR

// Флаги типа карты
#define CT_MMC      0x01
#define CT_SD1      0x02
#define CT_SD2      0x04
#define CT_SDC      (CT_SD1 | CT_SD2)
#define CT_BLOCK    0x08

#if MICROBIT_CODAL
static MicroBitSPI* sd_spi = nullptr;
static MicroBitPin* sd_cs = nullptr;
#endif

static volatile DSTATUS Stat = STA_NOINIT;
static uint8_t CardType = 0;
static uint8_t LastInitError = 0; // 0: OK, 1: CMD0, 2: CMD8, 3: ACMD41

// Внутренняя функция привязки пинов из sd.cpp
void sd_set_pins(int mosi_id, int miso_id, int sclk_id, int cs_id) {
#if MICROBIT_CODAL
static MicroBitSPI* sd_spi = nullptr;
static MicroBitPin* sd_cs = nullptr;
#endif

static volatile DSTATUS Stat = STA_NOINIT;
static uint8_t CardType = 0;
static uint8_t LastInitError = 0; // 0: OK, 1: CMD0, 2: CMD8, 3: ACMD41

// Внутренняя функция привязки пинов из sd.cpp
void sd_set_pins(int mosi_id, int miso_id, int sclk_id, int cs_id) {
#if MICROBIT_CODAL
    MicroBitPin* mosi = getPin(mosi_id);
    MicroBitPin* miso = getPin(miso_id);
    MicroBitPin* sclk = getPin(sclk_id);
    sd_cs = getPin(cs_id);

    if (!mosi || !miso || !sclk || !sd_cs) return;

    sd_cs->setDigitalValue(1);

    if (sd_spi != nullptr) {
        delete sd_spi;
        sd_spi = nullptr;
    }

    sd_spi = new MicroBitSPI(*mosi, *miso, *sclk);
    sd_spi->frequency(250000); // 250 кГц для инициализации
    sd_spi->format(8, 0);      // 8 бит, режим SPI 0 (CPOL=0, CPHA=0)
#endif
}

uint8_t sd_get_last_init_error() {
    return LastInitError;
}

static inline void cs_high() {
#if MICROBIT_CODAL
    if (sd_cs) sd_cs->setDigitalValue(1);
#endif
}

static inline void cs_low() {
#if MICROBIT_CODAL
    if (sd_cs) sd_cs->setDigitalValue(0);
#endif
}

static inline uint8_t spi_xfer(uint8_t data) {
#if MICROBIT_CODAL
    if (!sd_spi) return 0xFF;
    return (uint8_t)sd_spi->write(data);
#else
    return 0xFF;
#endif
}

static void spi_read_multi(uint8_t* buff, uint32_t btr) {
    for (uint32_t i = 0; i < btr; i++) {
        buff[i] = spi_xfer(0xFF);
    }
}

static void spi_write_multi(const uint8_t* buff, uint32_t btw) {
    for (uint32_t i = 0; i < btw; i++) {
        spi_xfer(buff[i]);
    }
}

// Ожидание готовности карты (линия MISO должна стать 0xFF)
static int wait_ready(uint32_t wt_ms) {
    uint8_t d;
    uint64_t start = system_timer_current_time();
    do {
        d = spi_xfer(0xFF);
        if (d == 0xFF) return 1;
    } while ((system_timer_current_time() - start) < wt_ms);
    return 0;
}

// Снятие выбора карты и генерация 8 холостых тактов для освобождения MISO
static void deselect_card() {
    cs_high();
    spi_xfer(0xFF);
}

// Выбор карты и ожидание её готовности
static int select_card() {
    cs_low();
    spi_xfer(0xFF);
    if (wait_ready(500)) return 1;
    deselect_card();
    return 0;
}

// Прием пакета данных (сектор 512 байт или блок CSD/CID)
static int rcvr_datablock(uint8_t* buff, uint32_t btr) {
    uint8_t token;
    uint64_t start = system_timer_current_time();

    // Ожидаем стартовый токен 0xFE до 200 мс
    do {
        token = spi_xfer(0xFF);
    } while ((token == 0xFF) && ((system_timer_current_time() - start) < 200));

    if (token != 0xFE) return 0;

    spi_read_multi(buff, btr);

    // Вычитываем 2 байта CRC16 и игнорируем
    spi_xfer(0xFF);
    spi_xfer(0xFF);

    return 1;
}

// Отправка пакета данных (сектор 512 байт)
static int xmit_datablock(const uint8_t* buff, uint8_t token) {
    uint8_t resp;

    if (!wait_ready(500)) return 0;

    spi_xfer(token);
    if (token != 0xFD) { // Если не токен остановки многоблочной записи
        spi_write_multi(buff, 512);
        spi_xfer(0xFF); // Фиктивный CRC16
        spi_xfer(0xFF);

        resp = spi_xfer(0xFF);
        // Проверяем Data Response Token: xxx00101 (0x05)
        if ((resp & 0x1F) != 0x05) return 0;
    }
    return 1;
}

// Отправка команды SD
static uint8_t send_cmd(uint8_t cmd, uint32_t arg) {
    uint8_t n, res;

    // ACMD<n> состоит из префикса CMD55 и самой команды CMD<n>
    if (cmd & 0x80) {
        cmd &= 0x7F;
        res = send_cmd(CMD55, 0);
        if (res > 1) return res;
    }

    // Выбор карты (кроме CMD12)
    if (cmd != CMD12) {
        deselect_card();
        if (!select_card()) return 0xFF;
    }

    // Передача пакета команды (6 байт)
    spi_xfer(0x40 | cmd);
    spi_xfer((uint8_t)(arg >> 24));
    spi_xfer((uint8_t)(arg >> 16));
    spi_xfer((uint8_t)(arg >> 8));
    spi_xfer((uint8_t)arg);

    // Контрольная сумма CRC7 (критична для CMD0 и CMD8)
    n = 0x01; // Стоп-бит
    if (cmd == CMD0) n = 0x95;
    if (cmd == CMD8) n = 0x87;
    spi_xfer(n);

    // Пропускаем байт-заглушку при CMD12
    if (cmd == CMD12) spi_xfer(0xFF);

    // Ожидаем ответ R1 (старший бит == 0) в течение 10 байт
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

    if (pdrv != 0) return STA_NOINIT;
#if !MICROBIT_CODAL
    return STA_NOINIT;
#else
    if (!sd_spi || !sd_cs) return STA_NOINIT;

    LastInitError = 0;
    sd_spi->frequency(250000); // Низкая частота для инициализации (250 кГц)

    // Минимум 80 тактов с поднятым CS и MOSI = 1
    cs_high();
    for (n = 0; n < 10; n++) {
        spi_xfer(0xFF);
    }

    ty = 0;
    // Перевод карты в состояние IDLE (CMD0)
    if (send_cmd(CMD0, 0) == 1) {
        start = system_timer_current_time();

        // Проверка версии карты (SD v2+) через CMD8 (0x1AA: 2.7-3.6V, check pattern 0xAA)
        if (send_cmd(CMD8, 0x1AA) == 1) {
            for (n = 0; n < 4; n++) ocr[n] = spi_xfer(0xFF);

            if (ocr[2] == 0x01 && ocr[3] == 0xAA) {
                // Ожидание выхода из IDLE с поддержкой SDHC (HCS = 1 << 30)
                while (((system_timer_current_time() - start) < 1000) && send_cmd(ACMD41, 1UL << 30)) {
                    fiber_sleep(1);
                }

                if ((system_timer_current_time() - start) < 1000) {
                    // Чтение регистра OCR (CMD58) для проверки бита CCS (bit 30)
                    if (send_cmd(CMD58, 0) == 0) {
                        for (n = 0; n < 4; n++) ocr[n] = spi_xfer(0xFF);
                        ty = (ocr[0] & 0x40) ? (CT_SD2 | CT_BLOCK) : CT_SD2;
                    }
                } else {
                    LastInitError = 3; // Таймаут ACMD41
                }
            } else {
                LastInitError = 2; // Неподдерживаемое напряжение / ошибка CMD8
            }
        } else {
            // Карта SD v1 или MMC v3
            if (send_cmd(ACMD41, 0) <= 1) {
                ty = CT_SD1;
                cmd = ACMD41;
            } else {
                ty = CT_MMC;
                cmd = CMD1;
            }
            while (((system_timer_current_time() - start) < 1000) && send_cmd(cmd, 0)) {
                fiber_sleep(1);
            }
            if (((system_timer_current_time() - start) >= 1000) || send_cmd(CMD16, 512) != 0) {
                ty = 0;
                LastInitError = 3;
            }
        }
    } else {
        LastInitError = 1; // Нет ответа на CMD0 (карта не вставлена или неверные пины)
    }

    CardType = ty;
    deselect_card();

    if (ty) {
        Stat &= ~STA_NOINIT;
        LastInitError = 0;
        // Переключаем SPI на рабочую частоту 4 МГц
        sd_spi->frequency(4000000);
    } else {
        Stat = STA_NOINIT;
    }

    return Stat;
#endif
}

DSTATUS disk_status(BYTE pdrv) {
    if (pdrv != 0) return STA_NOINIT;
    return Stat;
}

DRESULT disk_read(BYTE pdrv, BYTE* buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !count) return RES_PARERR;
    if (Stat & STA_NOINIT) return RES_NOTRDY;

    // Для карт без блочной адресации (SDSC) переводим номер сектора в байтовое смещение
    DWORD sect = (DWORD)sector;
    if (!(CardType & CT_BLOCK)) sect *= 512;

    if (count == 1) {
        if ((send_cmd(CMD17, sect) == 0) && rcvr_datablock(buff, 512)) {
            count = 0;
        }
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
    if (Stat & STA_PROTECT) return RES_WRPRT;

    DWORD sect = (DWORD)sector;
    if (!(CardType & CT_BLOCK)) sect *= 512;

    if (count == 1) {
        if ((send_cmd(CMD24, sect) == 0) && xmit_datablock(buff, 0xFE)) {
            count = 0;
        }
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
        case CTRL_SYNC:
            if (select_card()) res = RES_OK;
            break;

        case GET_SECTOR_COUNT:
            if ((send_cmd(CMD9, 0) == 0) && rcvr_datablock(csd, 16)) {
                if ((csd[0] >> 6) == 1) { // SDC ver 2.00 (SDHC/SDXC)
                    csize = csd[9] + ((DWORD)csd[8] << 8) + ((DWORD)(csd[7] & 63) << 16) + 1;
                    *(LBA_t*)buff = csize << 10;
                } else { // SDC ver 1.XX или MMC
                    n = (csd[5] & 15) + ((csd[10] & 128) >> 7) + ((csd[9] & 3) << 1) + 2;
                    csize = (csd[8] >> 6) + ((DWORD)csd[7] << 2) + ((DWORD)(csd[6] & 3) << 10) + 1;
                    *(LBA_t*)buff = csize << (n - 9);
                }
                res = RES_OK;
            }
            break;

        case GET_SECTOR_SIZE:
            *(WORD*)buff = 512;
            res = RES_OK;
            break;

        case GET_BLOCK_SIZE:
            *(DWORD*)buff = 128;
            res = RES_OK;
            break;

        default:
            res = RES_PARERR;
    }

    deselect_card();
    return res;
}

DWORD get_fattime(void) {
    // Фиксированная метка времени: 2026-01-01 00:00:00
    return ((DWORD)(2026 - 1980) << 25)
         | ((DWORD)1 << 21)
         | ((DWORD)1 << 16);
}

} // extern "C"
