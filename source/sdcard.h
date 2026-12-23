#ifndef SDCARD_H
#define SDCARD_H

#include "MicroBit.h"

namespace sdcard {
    int init(MicroBitPin& mosi, MicroBitPin& miso, MicroBitPin& sclk, MicroBitPin& cs);
    void unmount();
    int freeSpaceKB();
    bool writeLine(ManagedString filename, ManagedString text);
    bool overwrite(ManagedString filename, ManagedString text);
    bool writeCSV(ManagedString filename, ManagedString col1, ManagedString col2, ManagedString col3);
    ManagedString readAll(ManagedString filename);
    ManagedString readLine(ManagedString filename, int lineIndex);
    ManagedString readBytes(ManagedString filename, int offset, int length);
    int countLines(ManagedString filename);
    int fileSize(ManagedString filename);
    bool exists(ManagedString filename);
    bool remove(ManagedString filename);
    bool rename(ManagedString oldName, ManagedString newName);
    bool mkdir(ManagedString dirName);
    ManagedString listDir(ManagedString dirName);
    ManagedString readRawSector(int sectorNumber);
}

#endif
