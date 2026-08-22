#include "READ_APEM.h"
// ประกาศตัวแปรเก็บค่าไว้นอก loop
// int smoothVal_M1 = 0;
// int smoothVal_M2 = 0;
// --- ฟังก์ชันแสดงผลแนวนอน (Non-blocking) ---
void printOneLineStatus(int A, int B) {
  // 1. ระบบลดโหลด CPU (Non-blocking Timing)
  static unsigned long previousMillis = 0;
  unsigned long currentMillis = millis();

  // ตั้งเวลา: เนื่องจาก Timer0 เร็วขึ้น 8 เท่า
  // อยากได้ 500ms (เวลาจริง) ต้องตั้ง 500 * 8 = 4000
  const long interval = 400;

  // ถ้ายังไม่ถึงเวลา ให้ดีดออกทันที
  if (currentMillis - previousMillis < interval) {
    return;
  }
  // ถ้าถึงเวลาแล้ว จดเวลาล่าสุดไว้
  previousMillis = currentMillis;

  // --- 2. แสดงผลรูปแบบย่อเพื่อลดภาระ Serial Buffer ---
  Serial.print("RC:");
  Serial.print(rcCommand1);
  Serial.print(",");
  Serial.print(rcCommand2);
  Serial.print(",");
  Serial.print(rcCommand3);
  Serial.print(",");
  Serial.print(rcCommand4);
  Serial.print(" | I:");
  Serial.print(A);
  Serial.print(",");
  Serial.print(B);

  // --- 3. แสดงผล System Status (แรงดัน และ PWM) ---
  Serial.print(" | V:");
  Serial.print(VCC);
  Serial.print(" | Bst:");
  Serial.print(pwmBoostStepUp);
  Serial.print(",");
  Serial.print(voltageBoostActual);

  // --- 4. แสดงผล Motor PWM Output ---
  Serial.print(" | M:");
  Serial.print(pwmMotor1);
  Serial.print(",");
  Serial.print(pwmMotor2);

  // --- 5. แสดงผล MUX 2 (Sensor Data) ---
  Serial.print(" | S:");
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
  const long interval = 200 ;

  // ถ้ายังไม่ถึงเวลา ให้ดีดออกทันที
  if (currentMillis - previousMillis < interval) {
    return;
  }
  // ถ้าถึงเวลาแล้ว จดเวลาล่าสุดไว้
  previousMillis = currentMillis;
  if ((mux2_Data[4] < 650 || mux2_Data[5] < 650) || a > 300 || b > 300) {
    digitalWrite(Fan, 1);
    digitalWrite(ERROR, 1);
  } else {
    digitalWrite(ERROR, 0);
    digitalWrite(Fan, 0);
  }
}
