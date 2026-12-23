#include "MicroBit.h"
#include "oled.h"

MicroBit uBit;
OLED128x64 oled(uBit.i2c);

int main() {
    uBit.init();
    oled.init();

    oled.rect(0, 0, 128, 64);
    oled.print(10, 10, "MICROBIT V2");
    oled.print(10, 26, "OLED 128X64 OK!");
    oled.show();

    while (1) {
        uBit.display.scroll("OK");
        uBit.sleep(1000);
    }
}
