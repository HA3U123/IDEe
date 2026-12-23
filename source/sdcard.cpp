#include "sdcard.h"
#include <stdio.h>
#include <string.h>

extern "C" {
#include "ff.h"
#include "diskio.h"
}

extern void sd_set_pins(MicroBitPin& mosi, MicroBitPin& miso, MicroBitPin& sclk, MicroBitPin& cs);
extern uint8_t sd_get_last_init_error();

static FATFS fs;
static bool is_mounted = false;

namespace sdcard {

int init(MicroBitPin& mosi, MicroBitPin& miso, MicroBitPin& sclk, MicroBitPin& cs) {
    if (is_mounted) {
        f_mount(NULL, "", 0);
        is_mounted = false;
    }
    sd_set_pins(mosi, miso, sclk, cs);
    if (f_mount(&fs, "", 1) == FR_OK) {
        is_mounted = true;
        return 0;
    }
    uint8_t err = sd_get_last_init_error();
    return err != 0 ? err : 4;
}

void unmount() {
    if (is_mounted) {
        f_mount(NULL, "", 0);
        is_mounted = false;
    }
}

int freeSpaceKB() {
    if (!is_mounted) return -1;
    FATFS* pfs;
    DWORD fre_clust;
    if (f_getfree("", &fre_clust, &pfs) != FR_OK) return -1;
    return (int)(((uint64_t)fre_clust * pfs->csize) / 2);
}

bool writeLine(ManagedString filename, ManagedString text) {
    if (!is_mounted || filename.length() == 0) return false;
    FIL fil;
    if (f_open(&fil, filename.toCharArray(), FA_OPEN_APPEND | FA_WRITE) != FR_OK) return false;
    UINT bw = 0, bw_nl = 0;
    FRESULT r1 = (text.length() > 0) ? f_write(&fil, text.toCharArray(), text.length(), &bw) : FR_OK;
    FRESULT r2 = f_write(&fil, "\r\n", 2, &bw_nl);
    f_close(&fil);
    return (r1 == FR_OK && r2 == FR_OK && bw == (UINT)text.length() && bw_nl == 2);
}

bool overwrite(ManagedString filename, ManagedString text) {
    if (!is_mounted || filename.length() == 0) return false;
    FIL fil;
    if (f_open(&fil, filename.toCharArray(), FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return false;
    UINT bw = 0;
    FRESULT res = (text.length() > 0) ? f_write(&fil, text.toCharArray(), text.length(), &bw) : FR_OK;
    f_close(&fil);
    return (res == FR_OK && bw == (UINT)text.length());
}

bool writeCSV(ManagedString filename, ManagedString col1, ManagedString col2, ManagedString col3) {
    return writeLine(filename, col1 + ";" + col2 + ";" + col3);
}

ManagedString readAll(ManagedString filename) {
    if (!is_mounted || filename.length() == 0) return "";
    FIL fil;
    if (f_open(&fil, filename.toCharArray(), FA_READ) != FR_OK) return "";
    FSIZE_t fsize = f_size(&fil);
    UINT to_read = (fsize > 2048) ? 2048 : (UINT)fsize;
    if (to_read == 0) { f_close(&fil); return ""; }
    char* buf = (char*)malloc(to_read + 1);
    if (!buf) { f_close(&fil); return ""; }
    UINT br = 0;
    FRESULT res = f_read(&fil, buf, to_read, &br);
    f_close(&fil);
    if (res != FR_OK) { free(buf); return ""; }
    buf[br] = '\0';
    ManagedString out(buf);
    free(buf);
    return out;
}

ManagedString readLine(ManagedString filename, int lineIndex) {
    if (!is_mounted || filename.length() == 0 || lineIndex < 0) return "";
    FIL fil;
    if (f_open(&fil, filename.toCharArray(), FA_READ) != FR_OK) return "";
    char* line_buf = (char*)malloc(256);
    if (!line_buf) { f_close(&fil); return ""; }
    int cur = 0;
    size_t pos = 0;
    char ch;
    UINT br;
    bool found = false;
    while (f_read(&fil, &ch, 1, &br) == FR_OK && br == 1) {
        if (ch == '\r') continue;
        if (ch == '\n') {
            if (cur == lineIndex) { found = true; break; }
            cur++;
            pos = 0;
        } else if (cur == lineIndex && pos < 255) {
            line_buf[pos++] = ch;
        }
    }
    if (!found && cur == lineIndex && pos > 0) found = true;
    f_close(&fil);
    if (!found) { free(line_buf); return ""; }
    line_buf[pos] = '\0';
    ManagedString out(line_buf);
    free(line_buf);
    return out;
}

ManagedString readBytes(ManagedString filename, int offset, int length) {
    if (!is_mounted || filename.length() == 0 || offset < 0 || length <= 0) return "";
    if (length > 1024) length = 1024;
    FIL fil;
    if (f_open(&fil, filename.toCharArray(), FA_READ) != FR_OK) return "";
    if (f_lseek(&fil, (FSIZE_t)offset) != FR_OK) { f_close(&fil); return ""; }
    char* buf = (char*)malloc(length + 1);
    if (!buf) { f_close(&fil); return ""; }
    UINT br = 0;
    FRESULT res = f_read(&fil, buf, (UINT)length, &br);
    f_close(&fil);
    if (res != FR_OK) { free(buf); return ""; }
    buf[br] = '\0';
    ManagedString out(buf);
    free(buf);
    return out;
}

int countLines(ManagedString filename) {
    if (!is_mounted || filename.length() == 0) return -1;
    FIL fil;
    if (f_open(&fil, filename.toCharArray(), FA_READ) != FR_OK) return -1;
    uint8_t chunk[128];
    UINT br = 0;
    int lines = 0;
    bool has = false;
    char last = 0;
    while (f_read(&fil, chunk, sizeof(chunk), &br) == FR_OK && br > 0) {
        has = true;
        for (UINT i = 0; i < br; i++) {
            last = (char)chunk[i];
            if (last == '\n') lines++;
        }
    }
    f_close(&fil);
    if (has && last != '\n') lines++;
    return lines;
}

int fileSize(ManagedString filename) {
    if (!is_mounted || filename.length() == 0) return -1;
    FILINFO fno;
    return (f_stat(filename.toCharArray(), &fno) == FR_OK) ? (int)fno.fsize : -1;
}

bool exists(ManagedString filename) {
    if (!is_mounted || filename.length() == 0) return false;
    if (filename == "/") return true;
    FILINFO fno;
    return (f_stat(filename.toCharArray(), &fno) == FR_OK);
}

bool remove(ManagedString filename) {
    if (!is_mounted || filename.length() == 0) return false;
    return (f_unlink(filename.toCharArray()) == FR_OK);
}

bool rename(ManagedString oldName, ManagedString newName) {
    if (!is_mounted || oldName.length() == 0 || newName.length() == 0) return false;
    return (f_rename(oldName.toCharArray(), newName.toCharArray()) == FR_OK);
}

bool mkdir(ManagedString dirName) {
    if (!is_mounted || dirName.length() == 0) return false;
    return (f_mkdir(dirName.toCharArray()) == FR_OK);
}

ManagedString listDir(ManagedString dirName) {
    if (!is_mounted) return "";
    DIR dir;
    if (f_opendir(&dir, dirName.toCharArray()) != FR_OK) return "";
    char* out_buf = (char*)malloc(1024);
    if (!out_buf) { f_closedir(&dir); return ""; }
    size_t pos = 0;
    out_buf[0] = '\0';
    FILINFO fno;
    while (f_readdir(&dir, &fno) == FR_OK && fno.fname[0] != 0) {
        size_t len = strlen(fno.fname);
        bool is_dir = (fno.fattrib & AM_DIR) != 0;
        if (pos + len + 2 >= 1023) break;
        if (pos > 0) out_buf[pos++] = ',';
        memcpy(out_buf + pos, fno.fname, len);
        pos += len;
        if (is_dir) out_buf[pos++] = '/';
    }
    f_closedir(&dir);
    out_buf[pos] = '\0';
    ManagedString res(out_buf);
    free(out_buf);
    return res;
}

ManagedString readRawSector(int sectorNumber) {
    if (sectorNumber < 0) return "ERR_ARG";
    if (disk_status(0) & STA_NOINIT) {
        if (disk_initialize(0) & STA_NOINIT) return "ERR_INIT";
    }
    uint8_t* buf = (uint8_t*)malloc(512);
    if (!buf) return "ERR_MEM";
    if (disk_read(0, buf, (LBA_t)sectorNumber, 1) != RES_OK) {
        free(buf);
        return "ERR_READ";
    }
    char hex[49];
    for (int i = 0; i < 16; i++) sprintf(hex + (i * 3), "%02X ", buf[i]);
    hex[47] = '\0';
    free(buf);
    return ManagedString(hex);
}

}
