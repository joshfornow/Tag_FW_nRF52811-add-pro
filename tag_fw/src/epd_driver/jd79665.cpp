#include <Arduino.h>
#include <stdlib.h>
#include <string.h>

#include "hal.h"
#include "drawing.h"
#include "epd_interface.h"
#include "settings.h"
#include "wdt.h"

#define EPD_CMD_POWER_OFF 0x02
#define EPD_CMD_POWER_ON 0x04
#define EPD_CMD_DEEP_SLEEP 0x07
#define EPD_CMD_DTM1 0x10
#define EPD_CMD_REFRESH 0x12
#define EPD_CMD_CDI 0x50

#define EPD_SOURCE_OFFSET 8
#define EPD_RIGHT_PAD 8

static uint8_t pixelCode(uint8_t *black, uint8_t *red, uint8_t *yellow, uint16_t x) {
    uint8_t curByte = x / 8;
    uint8_t curMask = (uint8_t)(1u << (7 - (x % 8)));
    if (red[curByte] & curMask)
        return 0x03;
    if (yellow[curByte] & curMask)
        return 0x02;
    if (black[curByte] & curMask)
        return 0x00;
    return 0x01;
}

void epdjd79665::epdEnterSleep() {
    epdWrite(EPD_CMD_POWER_OFF, 1, 0x00);
    epdBusyWaitRising(15000);
    epdWrite(EPD_CMD_DEEP_SLEEP, 1, 0xA5);
    delay(100);
}

void epdjd79665::epdSetup() {
    epdReset(EPD_BUSY_UC);

    const uint16_t tres_w = (uint16_t)(this->Xres + EPD_RIGHT_PAD);

    epdWrite(0x00, 2, 0x0F, 0x29);
    epdWrite(0x06, 4, 0x0F, 0x8B, 0x93, 0xA1);
    epdWrite(0x41, 1, 0x00);
    epdWrite(EPD_CMD_CDI, 1, 0x37);
    epdWrite(0x60, 2, 0x02, 0x02);
    epdWrite(0x61, 4, (uint8_t)(tres_w >> 8), (uint8_t)(tres_w & 0xFF),
             (uint8_t)(this->Yres >> 8), (uint8_t)(this->Yres & 0xFF));
    epdWrite(0x62, 8, 0x98, 0x98, 0x98, 0x75, 0xCA, 0xB2, 0x98, 0x7E);
    epdWrite(0x65, 4, (uint8_t)(EPD_SOURCE_OFFSET >> 8), (uint8_t)(EPD_SOURCE_OFFSET & 0xFF),
             0x00, 0x00);
    epdWrite(0xE7, 1, 0x1C);
    epdWrite(0xE3, 1, 0x00);
    epdWrite(0xE9, 1, 0x01);
    epdWrite(0x30, 1, 0x08);
    epdWrite(EPD_CMD_POWER_ON, 0);
    epdBusyWaitRising(15000);
}

static void setRamWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t mode) {
    x = (uint16_t)(x + EPD_SOURCE_OFFSET);
    const uint16_t x1 = (uint16_t)(x + w - 1);
    const uint16_t y1 = (uint16_t)(y + h - 1);
    epdWrite(0x83, 9,
             (uint8_t)(x >> 8), (uint8_t)(x & 0xFF),
             (uint8_t)(x1 >> 8), (uint8_t)(x1 & 0xFF),
             (uint8_t)(y >> 8), (uint8_t)(y & 0xFF),
             (uint8_t)(y1 >> 8), (uint8_t)(y1 & 0xFF),
             mode);
}

void epdjd79665::epdWriteDisplayData() {
    uint16_t width = this->effectiveXRes;
    uint16_t height = this->effectiveYRes;
    const uint16_t tres_w = (uint16_t)(width + EPD_RIGHT_PAD);
    setRamWindow(0, 0, tres_w, height, 0x01);

    const uint16_t contentBytes = width / 4;
    const uint16_t padBytes = EPD_RIGHT_PAD / 4;
    const uint16_t rowBytes = (uint16_t)(contentBytes + padBytes);

    uint8_t *drawline_b = (uint8_t *)calloc(width / 8, 1);
    uint8_t *drawline_r = (uint8_t *)calloc(width / 8, 1);
    uint8_t *drawline_y = (uint8_t *)calloc(width / 8, 1);
    uint8_t *buf = (uint8_t *)calloc(rowBytes, 1);
    if (!drawline_b || !drawline_r || !drawline_y || !buf) {
        if (drawline_b) free(drawline_b);
        if (drawline_r) free(drawline_r);
        if (drawline_y) free(drawline_y);
        if (buf) free(buf);
        return;
    }

    epd_cmd(EPD_CMD_DTM1);
    markData();
    epdSelect();

    for (uint16_t curY = 0; curY < height; curY++) {
        wdt60s();
        uint16_t srcY = this->epdMirrorV ? (height - 1 - curY) : curY;
        memset(drawline_b, 0, width / 8);
        memset(drawline_r, 0, width / 8);
        memset(drawline_y, 0, width / 8);
        drawItem::renderDrawLine(drawline_b, srcY, 0);
        drawItem::renderDrawLine(drawline_r, srcY, 1);
        drawItem::renderDrawLine(drawline_y, srcY, 2);

        uint16_t out = 0;
        uint8_t acc = 0;
        for (uint16_t x = 0; x < width; x++) {
            uint8_t pix = pixelCode(drawline_b, drawline_r, drawline_y, x);
            acc = (uint8_t)((acc << 2) | pix);
            if ((x & 3) == 3)
                buf[out++] = acc;
        }

        memset(buf + contentBytes, 0x55, padBytes);
        epdSPIAsyncWrite(buf, rowBytes);
        epdSPIWait();
    }

    drawItem::flushDrawItems();
    epdSPIWait();
    epdDeselect();
    free(buf);
    free(drawline_b);
    free(drawline_r);
    free(drawline_y);
}

void epdjd79665::selectLUT(uint8_t lut) {
    (void)lut;
    wdt120s();
}

void epdjd79665::draw() {
    this->drawNoWait();
    this->epdWaitRdy();
}

void epdjd79665::drawNoWait() {
    this->epdWriteDisplayData();
    setRamWindow(0, 0, (uint16_t)(this->effectiveXRes + EPD_RIGHT_PAD), this->effectiveYRes, 0x00);
    epdWrite(EPD_CMD_CDI, 1, 0x37);
    epdWrite(EPD_CMD_REFRESH, 1, 0x00);
}

void epdjd79665::epdWaitRdy() {
    epdBusyWaitRising(40000);
    delay(100);
}
