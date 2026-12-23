#ifndef OLED_H
#define OLED_H

#include "MicroBit.h"

class OLED128x64 {
public:
    OLED128x64(MicroBitI2C& i2c, uint8_t address = 0x3C);
    void init();
    void clear();
    void show();
    void pixel(int x, int y, bool on = true);
    void line(int x0, int y0, int x1, int y1, bool on = true);
    void rect(int x, int y, int w, int h, bool on = true);
    void print(int x, int y, const char* text);
    void print(int x, int y, ManagedString text);
    void print(int x, int y, int number);

private:
    MicroBitI2C& _i2c;
    uint8_t _addr;
    uint8_t _buffer[1024];
    void sendCmd(uint8_t cmd);
};

#endif
