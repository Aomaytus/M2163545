const int rxPin = A4;
const unsigned long bitDelay = 100 *time_pl; // 400 ไมโครวินาที (ต้องตรงกับฝั่งส่ง)
int currentState = 1;
unsigned long lastRecvTimeabus = 0;

int getPinLogic()
{

    // int rawValue = analogRead(rxPin);
    // if (rawValue > 614) currentState = 1;
    // else if (rawValue < 410) currentState = 0;
    // return currentState;
    return digitalRead(rxPin);
}

// ฟังก์ชันรับข้อมูล พร้อมระบบ Timeout ป้องกันบอร์ดค้าง
int receiveByte()
{
    unsigned long startWait = millis();

    // รอสัญญาณ Start Bit (0) โดยมี Timeout 50ms
    while (getPinLogic() == 1)
    {
        if (millis() - startWait > 50 * 8)
            return -1; // ถ้าไม่มีข้อมูลมาเกิน 50ms ให้ยกเลิก
    }

    unsigned long t = micros();
    t += bitDelay + (bitDelay / 2); // ขยับไปอ่านที่จุดกึ่งกลางของบิตแรก

    byte data = 0;
    for (int i = 0; i < 8; i++)
    {
        while (micros() < t)
            ; // รอจนถึงกึ่งกลางบิต
        if (getPinLogic() == 1)
            bitSet(data, i);
        t += bitDelay; // ตั้งเป้าเวลาสำหรับบิตถัดไป
    }

    while (micros() < t)
        ; // รอจนจบ Stop Bit
    return data;
}

void abus()
{
    int header = receiveByte();

    // ถ้าพบ Header 0xAA ให้รับข้อมูลที่เหลือต่อทันที
    if (header == 0xAA)
    {
        int h1 = receiveByte();
        int l1 = receiveByte();
        int h2 = receiveByte();
        int l2 = receiveByte();
        int crc = receiveByte();

        // ตรวจสอบว่าไม่มีจังหวะไหนที่ Timeout (ค่าต้องไม่เป็น -1)
        if (h1 != -1 && l1 != -1 && h2 != -1 && l2 != -1 && crc != -1)
        {

            byte calcCrc = (byte)h1 ^ (byte)l1 ^ (byte)h2 ^ (byte)l2;

            if (calcCrc == crc)
            {
                // ประกอบข้อมูลกลับเป็น 16-bit
                uint16_t ch1 = (h1 << 8) | l1;
                uint16_t ch2 = (h2 << 8) | l2;

                lastRecvTimeabus = millis(); // บันทึกเวลาที่ได้รับข้อมูลสำเร็จ
                ReadPwmMode(ch1, ch2);
                // Serial.print("Data OK -> CH1: ");
                // Serial.print(ch1);
                // Serial.print(" | CH2: ");
                // Serial.println(ch2);

                // >>> นำ ch1, ch2 ไปสั่งงานมอเตอร์ได้เลย <<<
            }
            else
            {
                // Serial.println("CRC Error! Noise detected.");
            }
        }
    }

    // --- ระบบ Failsafe สำหรับมอเตอร์ ---
    if (millis() - lastRecvTimeabus > 500 * 8)
     ReadPwmMode(0, 0); // ส่งค่ากลาง (หยุด)
    {
        // สั่งหยุดมอเตอร์ตรงนี้ หากสายหลุดหรือสัญญาณหายเกิน 1 วินาที
    }
}