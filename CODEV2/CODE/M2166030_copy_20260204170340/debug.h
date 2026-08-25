#include "READ_APEM.h"

// 📡 อ้างอิงตัวแปรจากไฟล์ .ino
extern bool telemetryMode;
extern int overrideM1;
extern int overrideM2;

// --- ฟังก์ชันรับคำสั่งจาก Python HIL Tester ---
void parseSerialCommand() {
  while (Serial.available() > 0) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd == "START_TELEMETRY") {
      telemetryMode = true;
    } else if (cmd == "STOP_TELEMETRY") {
      telemetryMode = false;
    } else if (cmd.startsWith("M1:")) {
      overrideM1 = cmd.substring(3).toInt(); // รับค่า -255 ถึง 255
    } else if (cmd.startsWith("M2:")) {
      overrideM2 = cmd.substring(3).toInt(); // รับค่า -255 ถึง 255
    } else if (cmd == "STOP") {
      overrideM1 = 0;
      overrideM2 = 0;
    }
  }
}

// --- ฟังก์ชันแสดงผลแนวนอน (Non-blocking) ---
void printOneLineStatus() {
  // 1. ระบบลดโหลด CPU (Non-blocking Timing)
  static unsigned long previousMillis = 0;
  unsigned long currentMillis = millis();

  // ตั้งเวลา: เนื่องจาก Timer0 เร็วขึ้น 8 เท่า
  // อยากได้ 200ms (เวลาจริง) ต้องตั้ง 200 * 8 = 1600
  const long interval = 10 * time_pl;

  // ถ้ายังไม่ถึงเวลา ให้ดีดออกทันที
  if (currentMillis - previousMillis < interval) {
    return;
  }
  // ถ้าถึงเวลาแล้ว จดเวลาล่าสุดไว้
  previousMillis = currentMillis;

  parseSerialCommand(); // 📥 เช็คคำสั่งจาก Python ก่อนพิมพ์ออก

  if (telemetryMode) {
    // 📈 โหมดส่งเข้า Python (CSV Format) สำหรับวาดกราฟ
    // T,amp1,amp2,vcc,temp1,temp2
    Serial.print("T,");
    Serial.print(fastReadADC(0)); // ส่งค่าจาก ADC Interrupt 
    Serial.print(",");
    Serial.print(fastReadADC(1)); 
    Serial.print(",");
    Serial.print(VCC);
    Serial.print(",");
    Serial.print(mux2_Data[4]); // temp1
    Serial.print(",");
    Serial.println(mux2_Data[5]); // temp2
    return; // จบการทำงาน ไม่ต้องพิมพ์ข้อความรกๆ ด้านล่าง
  }

  // --- 2. อ่านค่า Amp Sensor ---
  int A = fastReadADC(1);  // Motor 2 Current
  int B = fastReadADC(0);  // Motor 1 Current
  
  Serial.print(" PWM_F:");
  Serial.print(pwmBoostStepUp);
  Serial.print(" VCC:");
  Serial.print(VCC);
  Serial.print(" VIGBT:");
  Serial.print(voltageBoostActual);
  Serial.print(" VSET:");
  Serial.print(voltageBoostTarget);

  Serial.print(" | CM1:");
  Serial.print(pwmMotor1);
  Serial.print(" CM2:");
  Serial.print(pwmMotor2);

  // --- 4. แสดงผล MUX 1 (Note: Ch0, Ch1 คือค่า PWM 1000-2000) ---
  Serial.print(" | M1[PWM,Ana]:");
  for (int i = 0; i < 8; i++) {
    Serial.print(mux1_Data[i]);
    if (i < 7) Serial.print(",");
  }

  // --- 5. แสดงผล MUX 2 (Analog ทั้งหมด) ---
  Serial.print(" | M2:");
  for (int i = 0; i < 8; i++) {
    Serial.print(mux2_Data[i]);
    if (i < 7) Serial.print(",");
  }

  Serial.println();  // ขึ้นบรรทัดใหม่
}

void Fan_Status(int a, int b) {
  // 1. ระบบลดโหลด CPU (Non-blocking Timing)
  static unsigned long previousMillis = 0;
  unsigned long currentMillis = millis();

  // ตั้งเวลา: เนื่องจาก Timer0 เร็วขึ้น 8 เท่า
  // อยากได้ 200ms (เวลาจริง) ต้องตั้ง 200 * 8 = 1600
  const long interval = 200 * 8;

  // ถ้ายังไม่ถึงเวลา ให้ดีดออกทันที
  if (currentMillis - previousMillis < interval) {
    return;
  }
  // ถ้าถึงเวลาแล้ว จดเวลาล่าสุดไว้
  previousMillis = currentMillis;

  // 🔴 Priority 1: อุณหภูมิร้อนเกิน (พัดลมทำงาน + ไฟกระพริบ 2 ครั้ง)
  if ((mux2_Data[4] < 990 || mux2_Data[5] < 990) ) {
    PORTD |= _BV(PD1); // พัดลมระบายความร้อน: เปิดค้างไว้ตลอดจนกว่าจะเย็น
    
    // ไฟ ERROR (PD2): กระพริบเป็นรหัส 2 ครั้ง (กระพริบ-กระพริบ-หยุดยาว)
    static byte blinkStepTemp = 0;
    if (blinkStepTemp == 0 || blinkStepTemp == 2) {
      PORTD |= _BV(PD2); // ติดไฟ
    } else {
      PORTD &= ~_BV(PD2); // ดับไฟ
    }
    blinkStepTemp++;
    if (blinkStepTemp >= 6) blinkStepTemp = 0; // รีเซ็ตวงรอบ

  // 🟡 Priority 2: IGBTC ปั๊มไฟไม่ขึ้น (ไฟกระพริบ 3 ครั้ง)
  } else if ((TCCR2A & _BV(COM2B1)) && (voltageBoostActual < voltageBoostTarget - 2)) {
    PORTD &= ~_BV(PD1); // พัดลมปิด
    
    // ไฟ ERROR (PD2): กระพริบเป็นรหัส 3 ครั้ง (ติด-ดับ-ติด-ดับ-ติด-ดับ-หยุดยาว)
    static byte blinkStepIGBT = 0;
    if (blinkStepIGBT == 0 || blinkStepIGBT == 2 || blinkStepIGBT == 4) {
      PORTD |= _BV(PD2); // ติดไฟ
    } else {
      PORTD &= ~_BV(PD2); // ดับไฟ
    }
    blinkStepIGBT++;
    if (blinkStepIGBT >= 8) blinkStepIGBT = 0; // รีเซ็ตวงรอบ (8 step)

  // 🟢 ปกติไม่มีอะไรพัง
  } else {
    PORTD &= ~_BV(PD2); // ดับไฟ ERROR
    PORTD &= ~_BV(PD1); // ดับพัดลม
  }
}
