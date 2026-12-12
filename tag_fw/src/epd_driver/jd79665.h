#ifndef _EPD_JD79665_H_
#define _EPD_JD79665_H_

class epdjd79665 : public epdInterface {
   public:
    void epdSetup();
    void epdEnterSleep();
    void draw();
    void drawNoWait();
    void epdWaitRdy();
    void epdWriteDisplayData();
    void selectLUT(uint8_t lut);
};

#endif
