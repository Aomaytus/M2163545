#include <Wire.h>

const byte MY_ADDR = 0x08;
const byte CMD_PWM = 0x03;

// 1. นิยามโครงสร้างแบบ 16-bit เท่านั้น (สำหรับค่า 1000-2000)
struct RawPacket {
  uint16_t ch1;
  uint16_t ch2;
  uint8_t crc;
};

// 2. ประกาศตัวแปร Global (ตรวจสอบให้แน่ใจว่าไม่มีชื่อซ้ำในไฟล์อื่น)
volatile RawPacket dataBuffer;
volatile unsigned long lastRecvTime = 0;
volatile bool hasNewData = false;

void receiveEvent(int howMany) {
  if (howMany < 6) {
    while (Wire.available()) Wire.read();
    return;
  }

  uint8_t cmd = Wire.read();
  if (cmd == 0x03) {
    RawPacket incoming;
    uint8_t* p = (uint8_t*)&incoming;
    for (uint8_t i = 0; i < sizeof(RawPacket); i++) {
      if (Wire.available()) p[i] = Wire.read();
    }

    uint8_t calcCrc = (incoming.ch1 & 0xFF) ^ (incoming.ch1 >> 8) ^
                      (incoming.ch2 & 0xFF) ^ (incoming.ch2 >> 8);

    if (calcCrc == incoming.crc) {
      dataBuffer.ch1 = incoming.ch1;
      dataBuffer.ch2 = incoming.ch2;
      dataBuffer.crc = incoming.crc;
      lastRecvTime = millis();
      hasNewData = true;
    }
  }
  while (Wire.available()) Wire.read(); // ล้างส่วนเกิน
}
void setup_I2C() {

  Wire.begin(MY_ADDR);
  Wire.onReceive(receiveEvent);

  lastRecvTime = millis();
  // Serial.println("\n--- SLAVE READY ---");
}

// 4. ฟังก์ชันสำหรับเรียกใช้ใน Loop หลัก
void Read_I2C() {
  unsigned long now = millis();
  RawPacket currentData;
  bool newDataAvailable = false;
  unsigned long timeDiff;
  static int reconnectAttempts = 0; // ตัวนับจำนวนครั้งที่พยายาม Reconnect

  // --- 1. ช่วง Atomic: ดึงข้อมูลและ Flag ออกมาพร้อมกัน ---
  noInterrupts();
  timeDiff = now - lastRecvTime;
  if (hasNewData) {
    currentData.ch1 = dataBuffer.ch1;
    currentData.ch2 = dataBuffer.ch2;
    currentData.crc = dataBuffer.crc;
    newDataAvailable = true;
    hasNewData = false;
  }
  interrupts();

  // --- 2. ระบบ Failsafe และการนับจำนวนการ Reconnect ---
  if (timeDiff > 500 * 8) {
    static unsigned long lastReset = 0;
  
    // พยายามเชื่อมต่อใหม่ตามรอบเวลา (ทุก 1.6 วินาทีโดยประมาณ)
    if (now - lastReset > 200 * 8) {
      Wire.end();
      Wire.begin(MY_ADDR);
      Wire.onReceive(receiveEvent);

      reconnectAttempts++; // เพิ่มจำนวนครั้งที่พยายาม
      lastReset = now;

      // Serial.print(F("I2C Lost: Reconnecting... Attempt: "));
      // Serial.println(reconnectAttempts);

      // เงื่อนไข: หากพยายามเกิน 5 ครั้งแล้วยังสื่อสารไม่ได้ ให้สั่งหยุดมอเตอร์
      // แต่ระบบข้างบนยังคงพยายาม Reconnect ต่อไปเรื่อยๆ ในรอบถัดไป
      if (reconnectAttempts >= 10) {
        if (Mode == 1) {
          ReadPwmMode(0, 0); // ส่งค่ากลาง (หยุด)
        }
        // Serial.println(F("Safety Active: Motor Stopped after 5 failures."));
      }
    }
    return;
  }

  // --- 3. ประมวลผลข้อมูลใหม่ ---
  if (newDataAvailable) {
    reconnectAttempts = 0;
    // เมื่อได้รับข้อมูลใหม่สำเร็จ ให้รีเซ็ตตัวนับความพยายามกลับเป็น 0
    // (ใช้เทคนิคประกาศตัวแปรแบบ static ไว้ข้างบนเพื่อให้เข้าถึงได้ที่นี่)
    // หมายเหตุ: เพื่อความเป๊ะ ตัวนับควรถูกรีเซ็ตเมื่อมีข้อมูลใหม่จริงๆ

    /* เราต้องใช้ตัวแปร static ร่วมกัน ดังนั้นต้องประกาศ static ไว้ที่ต้นฟังก์ชัน
       หรือใช้ตัวแปร Global ก็ได้ แต่ในที่นี้ผมแนะนำให้ใช้ static ที่ต้นฟังก์ชันครับ */

    if (Mode == 1) {
     // 💡 ปิดการ Print เพื่อลดเวลา Loop (ประหยัดเวลาไปได้ ~1-2ms ต่อรอบ)
     // Serial.print(currentData.ch1); Serial.print(F(", ")); Serial.println(currentData.ch2);
      ReadPwmMode(currentData.ch1, currentData.ch2);
    }

    // รีเซ็ตตัวนับเพื่อให้เริ่มนับ 1 ใหม่หากเกิดปัญหาในครั้งหน้า
    // เนื่องจากตัวแปร static ในบล็อก if ด้านบนไม่สามารถเรียกตรงนี้ได้
    // ผมจึงปรับโครงสร้างตัวแปรไว้ที่ต้นฟังก์ชันด้านล่างครับ
  }
}
