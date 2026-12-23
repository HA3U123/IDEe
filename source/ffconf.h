/*---------------------------------------------------------------------------/
/  Configurations of FatFs Module (Optimized for BBC micro:bit V2 / nRF52833)
/---------------------------------------------------------------------------*/

#define FFCONF_DEF 80286 /* Revision ID (для FatFs R0.15 / R0.15a) */

/*---------------------------------------------------------------------------/
/ Function Configurations
/---------------------------------------------------------------------------*/

#define FF_FS_READONLY  0
/* 0: Read/Write, 1: Read-only */

#define FF_FS_MINIMIZE  0
/* 0: Все базовые функции включены (включая f_stat, f_getfree, f_mkdir, f_opendir) */

#define FF_USE_STRFUNC  0
/* 0: Отключить f_gets/f_printf для экономии Flash/RAM (используем f_read/f_write) */

#define FF_PRINT_LLI    0
#define FF_PRINT_FLOAT  0
#define FF_STRF_ENCODE  0

#define FF_USE_FIND     0
#define FF_USE_MKFS     0
#define FF_USE_FASTSEEK 0
#define FF_USE_EXPAND   0
#define FF_USE_CHMOD    0
#define FF_USE_LABEL    0
#define FF_USE_FORWARD  0

/*---------------------------------------------------------------------------/
/ Locale and Namespace Configurations
/---------------------------------------------------------------------------*/

#define FF_CODE_PAGE    437
/* 437: U.S. OEM code page (не требует больших таблиц перекодировки в Flash) */

#define FF_USE_LFN      2
/* 2: Поддержка длинных имен файлов (LFN) с буфером на стеке (экономит статическую RAM) */

#define FF_MAX_LFN      128
/* Максимальная длина имени файла (128 символов достаточно и экономит стек) */

#define FF_LFN_UNICODE  0
/* 0: ANSI/OEM в UTF-8 или ASCII */

#define FF_LFN_BUF      128
#define FF_SFN_BUF      12

#define FF_FS_RPATH     0
/* 0: Отключить относительные пути (экономия кода) */

/*---------------------------------------------------------------------------/
/ Drive/Volume Configurations
/---------------------------------------------------------------------------*/

#define FF_VOLUMES      1
/* 1 логический диск (SD-карта) */

#define FF_STR_VOLUME_ID    0
#define FF_VOLUME_STRS      "SD"
#define FF_MULTI_PARTITION  0

#define FF_MIN_SS       512
#define FF_MAX_SS       512
/* Фиксированный размер сектора 512 байт (убирает динамические проверки) */

#define FF_LBA64        0
/* 0: 32-битный LBA (поддержка карт до 2 ТБ) */

#define FF_MIN_GPT      0x10000000
#define FF_USE_TRIM     0

/*---------------------------------------------------------------------------/
/ System Configurations
/---------------------------------------------------------------------------*/

#define FF_FS_TINY      1
/* 1: Tiny-режим! Общий буфер сектора в FATFS вместо буфера в каждом FIL (-512 байт RAM/файл) */

#define FF_FS_EXFAT     0
/* 0: Только FAT12/FAT16/FAT32 (отключение exFAT экономит >10 КБ Flash и RAM) */

#define FF_FS_NORTC     0
/* 0: Использовать функцию get_fattime() из diskio.cpp */

#define FF_NORTC_MON    1
#define FF_NORTC_MDAY   1
#define FF_NORTC_YEAR   2026

#define FF_FS_NOFSINFO  0
/* 0: Использовать сектор FSINFO для быстрого расчета свободного места на FAT32 */

#define FF_FS_LOCK      0
/* 0: Отключить блокировку файлов (однопоточный доступ в MakeCode) */

#define FF_FS_REENTRANT 0
/* 0: Реентерабельность ОС не требуется */

#define FF_FS_TIMEOUT   1000
#define FF_SYNC_t       HANDLE
