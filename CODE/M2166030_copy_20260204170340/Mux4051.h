// --- ประกาศตัวแปร Global ไว้ด้านบนสุด ---
uint32_t lastPWM[2] = { 1500, 1500 };    // ค่ากลาง (หยุด)
uint8_t missedPulseCount[2] = { 0, 0 };  // 🌟 ตัวนับจำนวนครั้งที่สัญญาณหาย
int currentMuxChannel = 0;
// 🌟 ตั้งค่าความอดทน: ยอมให้อ่านพลาดติดกันได้กี่ครั้ง? (แนะนำ 3-5 ครั้ง)
#define MAX_MISSES 5

// --- ฟังก์ชันอ่าน PWM แบบมีระบบ Failsafe + หน่วงเวลา 🛡️ ---
uint32_t readPWM_Safe(uint8_t pin, uint8_t channelIndex) {

  // เพิ่ม Timeout กลับไปที่ 30,000us (30ms) เพื่อให้ชัวร์ว่าครอบคลุม 1 Cycle ของรีซีฟเวอร์ (20ms) แน่นอน
  uint32_t v = pulseIn(pin, LOW, 30000);

  // 🚨 1) กรณีอ่านค่าไม่ได้เลย (Timeout = 0)
  if (v == 0) {
    // บวกตัวนับขึ้นเรื่อยๆ
    if (missedPulseCount[channelIndex] < 255) {
      missedPulseCount[channelIndex]++;
    }

    // เช็คว่าพลาดติดกันเกินลิมิตหรือยัง?
    if (missedPulseCount[channelIndex] >= MAX_MISSES) {
      // ❌ สัญญาณหายจริง! บังคับคืนค่า 1500 (เกียร์ว่าง) ให้รถหยุด
      lastPWM[channelIndex] = 1500;
      return 1500;
    } else {
      // ⚠️ แค่กระพริบชั่วคราว ให้ใช้ค่าเดิมไปก่อน รถจะได้ไม่สะดุด
      return lastPWM[channelIndex];
    }
  }

  // 🛡️ 2) ระบบ Noise Filter: ถ้าสัญญาณแกว่ง (ถูกกวน)
  if (v < 800 || v > 2200) {
    return lastPWM[channelIndex];  // ใช้ค่าเดิม
  }

  // ✅ 3) ทำงานปกติ: ได้ค่าสัญญาณที่ถูกต้อง
  missedPulseCount[channelIndex] = 0;  // รีเซ็ตตัวนับสัญญาณหายกลับเป็น 0 ทันที
  lastPWM[channelIndex] = v;

  return v;
}

// --- ฟังก์ชันอ่าน Mux ทั้งหมด ---
void readAllMuxChannels() {
  int i = currentMuxChannel;

  // 1. ตั้งค่าขา Mux (Direct Register)
  if (i & 0x01) PORTC |= _BV(PC2);
  else PORTC &= ~_BV(PC2);
  if (i & 0x02) PORTB |= _BV(PB4);
  else PORTB &= ~_BV(PB4);
  if (i & 0x04) PORTB |= _BV(PB5);
  else PORTB &= ~_BV(PB5);

  // 2. รอสัญญาณนิ่ง
  // 💡 เอา *8 ออก เพราะ delayMicroseconds ไม่ได้รับผลกระทบจาก Timer0
  delayMicroseconds(5);

  // 3. อ่านค่า
  // 💡 แก้ไข: ใส่วงเล็บให้ชัดเจน เพื่อให้เช็ค Mode == 0 กับทั้ง i=0 และ i=1
  if ((i == 0 || i == 1) && Mode == 0) {
    mux1_Data[i] = readPWM_Safe(PIN_MUX1_Z, i);

    // 💡 ย้ายการเรียก ReadPwmMode มาทำเฉพาะตอนที่ "อ่านช่อง 1 เสร็จแล้ว"
    // เพื่อให้ชัวร์ว่าค่า mux1_Data ทั้ง [0] และ [1] ถูกอัปเดตเป็นของรอบนี้ครบแล้ว
    if (i == 1 && Mode == 0) {
      ReadPwmMode(mux1_Data[0], mux1_Data[1]);
    }

  } else {
    // อ่าน Analog
    mux1_Data[i] = fastReadADC(PIN_MUX1_Z);
  }

  // อ่าน MUX ตัวที่ 2 (ทำทุกรอบ)
  mux2_Data[i] = fastReadADC(PIN_MUX2_Z);

  // 4. เตรียมอ่านช่องถัดไปในรอบหน้า
  currentMuxChannel++;
  if (currentMuxChannel > 7) {
    currentMuxChannel = 0;  // วนกลับมาช่อง 0
  }
  if (millis() > 2000) {
    motorTemp1 = mux2_Data[4];
    motorTemp2 = mux2_Data[5];
  }
}
int ProcessAnalogSwitches() {
  static int lastCase = -1;  // ใช้จำค่าล่าสุดเพื่อลดการ Print ซ้ำรัวๆ

  // 1. อ่านค่าและแปลงเป็น Bit (0 หรือ 1)
  int sw4 = (mux1_Data[4] > 512) ? 1 : 0;
  int sw5 = (mux1_Data[5] > 512) ? 1 : 0;
  int sw6 = (mux1_Data[6] > 512) ? 1 : 0;
  int sw7 = (mux1_Data[7] > 512) ? 1 : 0;

  // 2. รวมเป็นเลข Case (0-15) โดยใช้ Bitwise OR
  // sw7=Bit3, sw6=Bit2, sw5=Bit1, sw4=Bit0
  int switchCase = (sw7 << 3) | (sw6 << 2) | (sw5 << 1) | sw4;

  // 3. Print เฉพาะเมื่อมีการเปลี่ยนแปลงการกด เพื่อให้ Serial ไม่อ่านยาก
  if (switchCase != lastCase) {
    Serial.print(F("SW State [7654]: "));
    Serial.print(sw7);
    Serial.print(sw6);
    Serial.print(sw5);
    Serial.print(sw4);
    Serial.print(F(" | Value: "));
    Serial.println(switchCase);

    lastCase = switchCase;
  }

  // 4. ส่งค่าที่คำนวณได้กลับออกไป
  return switchCase;
}
