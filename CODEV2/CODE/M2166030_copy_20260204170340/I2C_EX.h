#include <Wire.h>

const byte MY_ADDR = 0x08;
const byte CMD_PWM = 0x03;

struct PwmPacket {
  uint8_t ch1;
  uint8_t ch2;
  uint8_t crc;
};

volatile unsigned long lastRecvTime = 0;
volatile bool hasNewData = false;
PwmPacket dataBuffer;

void setup() {
  pinMode(9, OUTPUT);
  pinMode(10, OUTPUT);
  Serial.begin(115200); // *** ต้องตั้ง Serial Monitor ให้ตรงกัน ***
  
  Wire.begin(MY_ADDR);
  Wire.onReceive(receiveEvent);
  
  lastRecvTime = millis();
  // Serial.println("\n--- SLAVE READY ---");
}

void loop() {
  unsigned long now = millis();
  
  // 1. ตรวจสอบการเชื่อมต่อ (Failsafe)
  noInterrupts();
  unsigned long diff = now - lastRecvTime;
  interrupts();

  if (diff > 1000) { 
    analogWrite(9, 0);
    analogWrite(10, 0);
    // Print นานๆ ครั้งเพื่อไม่ให้ Buffer เต็ม
    static unsigned long lastMsg = 0;
    if (now - lastMsg > 1000) {
      // Serial.println("Error: Signal Lost!");
      lastMsg = now;
    }
  } 
  
  // 2. แสดงผลข้อมูลเมื่อได้รับ (ทำใน loop เท่านั้น)
  if (hasNewData) {
    // Serial.print("PWM -> CH1:"); Serial.print(dataBuffer.ch1);
    // Serial.print(" CH2:"); Serial.println(dataBuffer.ch2);
    hasNewData = false;
  }
}

void receiveEvent(int howMany) {
  if (howMany < 4) return; 

  uint8_t cmd = Wire.read();
  if (cmd == CMD_PWM) {
    uint8_t c1 = Wire.read();
    uint8_t c2 = Wire.read();
    uint8_t crc = Wire.read();

    if ((c1 ^ c2) == crc) {
      dataBuffer.ch1 = c1;
      dataBuffer.ch2 = c2;
      analogWrite(9, c1);
      analogWrite(10, c2);
      lastRecvTime = millis();
      hasNewData = true; 
    }
  }
}
