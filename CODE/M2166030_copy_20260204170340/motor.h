// 🌟 ประกาศตัวแปร Global กำหนดเพดาน PWM (สำหรับ Active Current Limit)
int MAX_PWM_OUT = 255;
#ifdef ENABLE_SIMULATION
extern unsigned long tripSimStart;  // อ้างอิงตัวแปรจากไฟล์ .ino เฉพาะโหมดเทส
#endif
#define FAST_MAP(x, in_min, in_max, out_min, out_max) (((x) - (in_min)) * ((out_max) - (out_min)) / ((in_max) - (in_min)) + (out_min))

// Forward declaration: PWM controller for step-up (defined in IGBTC.h)
void PWMIGBTC();

void Dual_SmartStop(bool stopM1, bool stopM2) {
  static bool hasRunM1 = false;
  static bool hasRunM2 = false;

  // 1. รีเซ็ตสถานะ ถ้ามีการสั่งวิ่งใหม่
  if (!stopM1) hasRunM1 = false;
  if (!stopM2) hasRunM2 = false;

  // เช็คว่ามีตัวไหนต้องหยุด และยังไม่ได้ทำ ABS หรือไม่
  bool needStopM1 = (stopM1 && !hasRunM1);
  bool needStopM2 = (stopM2 && !hasRunM2);

  // ถ้าไม่มีใครต้องการหยุด (หรือทำเสร็จไปแล้วทั้งคู่) ก็ออกจากฟังก์ชันเลย
  if (!needStopM1 && !needStopM2) return;

  // =========================================================
  // STEP 1: KILL SWITCH (ทำพร้อมกันทันที)
  // =========================================================

  // --- จัดการ Motor 1 ---
  if (needStopM1) {
    TCCR0A &= ~(_BV(COM0A1) | _BV(COM0B1));  // ตัด PWM
    OCR0A = 0;
    OCR0B = 0;
    DDRD |= (_BV(PD4) | _BV(PD5) | _BV(PD6) | _BV(PD7));    // ย้ำ Output
    PORTD &= ~(_BV(PD4) | _BV(PD5) | _BV(PD6) | _BV(PD7));  // สั่ง LOW
  }

  // --- จัดการ Motor 2 ---
  if (needStopM2) {
    TCCR1A &= ~(_BV(COM1A1) | _BV(COM1B1));  // ตัด PWM
    OCR1A = 0;
    OCR1B = 0;
    DDRB |= (_BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3));    // ย้ำ Output
    PORTB &= ~(_BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3));  // สั่ง LOW
  }

  // =========================================================
  // STEP 2: SAFETY DELAY (รอพร้อมกันทีเดียว)
  // =========================================================
  delay(500);  // รอ 10ms ให้ MOSFET คายประจุทั้ง 2 ฝั่ง

  // =========================================================
  // STEP 3: ABS BRAKING (Loop เดียว คุม 2 ตัว)
  // =========================================================
  Serial.println(">> Dual Safe Braking...");

  for (int step = 0; step < 8; step++) {

    // 1. จังหวะกดเบรก (Brake ON)
    if (needStopM1) PORTD |= (_BV(PD4) | _BV(PD7));
    if (needStopM2) PORTB |= (_BV(PB0) | _BV(PB3));

    // 2. หน่วงเวลาเบรก (เพื่อให้กระแสไหลจริงก่อนค่อยวัด)
    // เราแบ่ง delay เป็น 2 ช่วง เพื่อให้กระแสพุ่งเต็มที่ก่อนอ่าน
    // delayMicroseconds(200 + (step * 200));
    delay((5 + (step * 2)));
    // 3. 🛡️ อ่านกระแส "ตอนกำลังเบรก" (Critical Point)
    // ต้องอ่านตรงนี้! เพราะเป็นช่วงที่ MOSFET รับภาระหนักสุด
    int amp1 = 0;
    int amp2 = 0;

    // อ่านเฉพาะตัวที่กำลังเบรกเพื่อประหยัดเวลา (analogRead กินเวลา ~100us)
    if (needStopM1) amp1 = fastReadADC(0);
    if (needStopM2) amp2 = fastReadADC(1);  // ถ้ามี Sensor ตัวที่ 2 เปิดใช้บรรทัดนี้
    // 4. 🛡️ เช็คเงื่อนไขตัดการทำงาน (Safety Cut)
    // ถ้ากระแสเกิน 500 (หรือค่าที่คุณตั้ง) ให้เลิกเบรกทันที
    if (amp1 >1000|| amp2 > 1000) {
      // สั่ง Step ให้ทะลุ Loop เพื่อจบการทำงานทันทีในรอบถัดไป
      step = 41;
      if (needStopM1) PORTD &= ~(_BV(PD4) | _BV(PD7));
      if (needStopM2) PORTB &= ~(_BV(PB0) | _BV(PB3));
      // (Optional) ถ้าอยากให้ปลอดภัยสุดๆ สั่ง break; เลยก็ได้
      // แต่ต้องมั่นใจว่าข้างล่างมีการสั่งปิด (ซึ่งโค้ดนี้มีอยู่แล้ว)
    }

    // 5. จังหวะปล่อยไหล (Coast / Brake OFF)
    // ต้องสั่งปิดเสมอ! แม้จะ step = 41 แล้วก็ตาม บรรทัดนี้จะทำงานส่งท้ายให้ MOSFET ปลอดภัย
    if (needStopM1) PORTD &= ~(_BV(PD4) | _BV(PD7));
    if (needStopM2) PORTB &= ~(_BV(PB0) | _BV(PB3));

    // Dead-time
    delay(100);
    // ถ้าถูกสั่งตัดจบ (step 41) Loop จะจบตรงนี้เอง
  }

  // =========================================================
  // STEP 4: CLEANUP (เคลียร์จบงาน)
  // =========================================================
  if (needStopM1) {
    PORTD &= ~(_BV(PD4) | _BV(PD5) | _BV(PD6) | _BV(PD7));
    pwmMotor1 = 0;
    hasRunM1 = true;
  }

  if (needStopM2) {
    PORTB &= ~(_BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3));
    pwmMotor2 = 0;
    hasRunM2 = true;
  }
}
// ==========================================
//  ฟังก์ชัน MOTOR 2 (Driver A/B: ขา 9, 10, 8, 11)
//  ควบคุมผ่าน Timer1 และ PORTB
// ==========================================
void MOTOR2R(int a, int b) {
  // 🛡️ จำกัดเพดาน PWM ตามระบบ Active Limit
  // a = constrain(a, 0, MAX_PWM_OUT);

  // 🔍 ตรวจสอบว่าฝั่งตรงข้าม (ซ้าย/BI) ทำงานอยู่หรือไม่?
  bool wasLeftActive = (TCCR1A & _BV(COM1B1)) || (PORTB & _BV(PB0));

  // 1. ดับฝั่งซ้าย (BI) และตัด PWM ทิ้งเลย (เพื่อให้ดับสนิท 100%)
  OCR1B = 0;
  TCCR1A &= ~_BV(COM1B1);  // <--- ตัดการเชื่อมต่อขา 10
  PORTB &= ~_BV(PB0);      // ดับขา CI (Digital)

  // 🛡️ One-Shot Dead-time: หน่วงเวลาเฉพาะจังหวะเพิ่งสลับทางจริงๆ
  if (wasLeftActive) {
    delayMicroseconds(500); // รอ 500us ให้ MOSFET คายประจุก่อนเปิดอีกฝั่ง
  }

  // 2. เชื่อมต่อ PWM ขา 9 (AI) กลับมาใช้งาน
  TCCR1A |= _BV(COM1A1);

  // 3. ขับฝั่งขวา (AI)
  OCR1A = a;

  // 4. สั่ง Digital DI
  if (b) PORTB |= _BV(PB3);
  else PORTB &= ~_BV(PB3);
}

void MOTOR2L(int a, int b) {
  // 🛡️ จำกัดเพดาน PWM ตามระบบ Active Limit
  // a = constrain(a, 0, MAX_PWM_OUT);

  // 🔍 ตรวจสอบว่าฝั่งตรงข้าม (ขวา/AI) ทำงานอยู่หรือไม่?
  bool wasRightActive = (TCCR1A & _BV(COM1A1)) || (PORTB & _BV(PB3));

  // 1. ดับฝั่งขวา (AI) และตัด PWM ทิ้ง
  OCR1A = 0;
  TCCR1A &= ~_BV(COM1A1);  // <--- ตัดการเชื่อมต่อขา 9
  PORTB &= ~_BV(PB3);      // ดับขา DI (Digital)

  // 🛡️ One-Shot Dead-time
  if (wasRightActive) {
    delayMicroseconds(500);
  }

  // 2. เชื่อมต่อ PWM ขา 10 (BI) กลับมาใช้งาน
  TCCR1A |= _BV(COM1B1);

  // 3. ขับฝั่งซ้าย (BI)
  OCR1B = a;

  // 4. สั่ง Digital CI
  if (b) PORTB |= _BV(PB0);
  else PORTB &= ~_BV(PB0);
}

void MOTOR2_STOP() {
  pwmMotor2 = 0;

  // สั่งดับและตัดการเชื่อมต่อ PWM ทั้งสองขา
  OCR1A = 0;
  OCR1B = 0;
  TCCR1A &= ~(_BV(COM1A1) | _BV(COM1B1));  // <--- ตัด PWM ทิ้งทั้งคู่ ดับสนิทแน่นอน

  // ดับขา Digital
  PORTB &= ~_BV(PB3);
  PORTB &= ~_BV(PB0);
}

// ==========================================
//  ฟังก์ชัน MOTOR 1 (Driver E/F: ขา 5, 6, 4, 7)
//  ควบคุมผ่าน Timer0 และ PORTD
void MOTOR1R(int a, int b) {
  // 🛡️ จำกัดเพดาน PWM ตามระบบ Active Limit
  // a = constrain(a, 0, MAX_PWM_OUT);

  // 🔍 ตรวจสอบว่าฝั่งตรงข้าม (ซ้าย/EI) ทำงานอยู่หรือไม่?
  bool wasLeftActive = (TCCR0A & _BV(COM0B1)) || (PORTD & _BV(PD7));

  // 1. ดับฝั่งซ้าย (EI) และตัด PWM ทิ้ง 
  OCR0B = 0;
  TCCR0A &= ~_BV(COM0B1);  // <--- ตัดการเชื่อมต่อขา 5
  PORTD &= ~_BV(PD7);      // ดับขา HI

  // 🛡️ One-Shot Dead-time: หน่วงเวลาเฉพาะจังหวะเพิ่งสลับทางจริงๆ
  if (wasLeftActive) {
    delayMicroseconds(500); // รอ 500us ให้ MOSFET คายประจุก่อนเปิดอีกฝั่ง
  }

  // 2. เชื่อมต่อ PWM ขา 6 (FI) กลับมาใช้งาน
  TCCR0A |= _BV(COM0A1);
 
  // 3. ขับฝั่งขวา (FI)
  OCR0A = a;

  // 4. สั่ง Digital GI
  if (b) PORTD |= _BV(PD4);
  else PORTD &= ~_BV(PD4);
}

void MOTOR1L(int a, int b) {
  // 🛡️ จำกัดเพดาน PWM ตามระบบ Active Limit
  // a = constrain(a, 0, MAX_PWM_OUT);

  // 🔍 ตรวจสอบว่าฝั่งตรงข้าม (ขวา/FI) ทำงานอยู่หรือไม่?
  bool wasRightActive = (TCCR0A & _BV(COM0A1)) || (PORTD & _BV(PD4));

  // 1. ดับฝั่งขวา (FI) และตัด PWM ทิ้ง
  OCR0A = 0;
  TCCR0A &= ~_BV(COM0A1);  // <--- ตัดการเชื่อมต่อขา 6
  PORTD &= ~_BV(PD4);      // ดับขา GI

  // 🛡️ One-Shot Dead-time
  if (wasRightActive) {
    delayMicroseconds(500);
  }

  // 2. เชื่อมต่อ PWM ขา 5 (EI) กลับมาใช้งาน
  TCCR0A |= _BV(COM0B1);

  // 3. ขับฝั่งซ้าย (EI)
  OCR0B = a;

  // 4. สั่ง Digital HI
  if (b) PORTD |= _BV(PD7);
  else PORTD &= ~_BV(PD7);
}

void MOTOR1_STOP() {
  pwmMotor1 = 0;

  // สั่งดับและตัดการเชื่อมต่อ PWM ทั้งสองขา
  OCR0A = 0;
  OCR0B = 0;
  TCCR0A &= ~(_BV(COM0A1) | _BV(COM0B1));  // <--- ตัด PWM ทิ้งทั้งคู่

  // ดับขา Digital
  PORTD &= ~_BV(PD4);
  PORTD &= ~_BV(PD7);
}

void MOTOR2(int a, int b) {
  // --- กรณีเดินหน้า ---
  if (a > 900) {
    if (pwmMotor2 < 255) {
      pwmMotor2 += 2;
      if (pwmMotor2 > 255) pwmMotor2 = 255;
    }
    MOTOR2R(pwmMotor2, 1);
  }
  // --- กรณีถอยหลัง ---
  else if (b > 900) {
    if (pwmMotor2 < 255) {
      pwmMotor2 += 2;
      if (pwmMotor2 > 255) pwmMotor2 = 255;
    }
    MOTOR2L(pwmMotor2, 1);
  }
  // --- กรณีหยุด ---
  else {
    MOTOR2_STOP();  // [แก้] ต้องหยุด Motor 2
  }
  Serial.print("M2 PWM: ");
  Serial.println(pwmMotor2);
}

// ==========================================

void MOTOR1(int a, int b) {
  // === กรณีเดินหน้า ===
  if (a > 900) {
    // [แก้] เปลี่ยนจาก pwmMotor2 เป็น pwmMotor1 ทั้งหมด
    if (pwmMotor1 < 255) {
      pwmMotor1 += 1;
      if (pwmMotor1 > 255) pwmMotor1 = 255;
    }
    MOTOR1R(pwmMotor1, 1);  // [แก้] ส่งค่าของ Motor 1
  }
  // === กรณีถอยหลัง ===
  else if (b > 900) {
    // [แก้] เปลี่ยนจาก pwmMotor2 เป็น pwmMotor1 ทั้งหมด
    if (pwmMotor1 < 255) {
      pwmMotor1 += 1;
      if (pwmMotor1 > 255) pwmMotor1 = 255;
    }
    MOTOR1L(pwmMotor1, 1);  // [แก้] ส่งค่าของ Motor 1
  }
  // === กรณีหยุด ===
  else {
    MOTOR1_STOP();
  }
   Serial.print("M2 PWM: ");
  Serial.println(pwmMotor2);
}

//  MAIN CONTROL FUNCTION
// MOTOR 2 ใช้ตัวแปรขา: AI=9, BI=10, CI=8, DI=11

// ==========================================
//  ฟังก์ชัน MOTOR 2 (Driver A/B: ขา 9, 10, 8, 11)

// ==========================================
// ==========================================
// ประกาศไว้ด้านบนสุดของไฟล์ เพื่อให้ทุกฟังก์ชันเข้าถึงได้
static int lastDirM1 = 0;  // 0=Stop, 1=Forward/R, 2=Reverse/L
static int lastDirM2 = 0;

void MOTER_SWITCH() {

  // --- วิเคราะห์หาทิศทางที่จะไป (เพื่อป้องกันการกระชาก) ---
  int nextM1 = 0;
  int nextM2 = 0;
  if (mux2_Data[0] > 900) nextM1 = 1;
  else if (mux2_Data[1] > 900) nextM1 = 2;

  if (mux1_Data[2] > 900) nextM2 = 1;
  else if (mux1_Data[3] > 900) nextM2 = 2;

  // --- 🛡️ ส่วนตรวจสอบการป้องกัน (Direction Guard) ---
  // จะทำงานก็ต่อเมื่อเปลี่ยนจากหน้าไปหลัง (1 ไป 2) หรือหลังไปหน้า (2 ไป 1) ทันที (ข้าม Neutral)
  bool m1MustStop = (lastDirM1 != 0 && nextM1 != 0 && lastDirM1 != nextM1);
  bool m2MustStop = (lastDirM2 != 0 && nextM2 != 0 && lastDirM2 != nextM2);

  if (m1MustStop || m2MustStop) {
    // 1. สั่งเบรก ABS และตัด PWM ทันที
    Dual_SmartStop(true, true);
    Serial.println(F(">> DIRECTION GUARD (SWITCH): System Paused 0.5s for Safety..."));
    delay(500);  // หน่วงเวลา 0.5 วิ (คูณ 8 สำหรับ Timer0)
    lastDirM1 = 0;
    lastDirM2 = 0;
    pwmMotor1 = 0;
    pwmMotor2 = 0;
    return; // ออกไปก่อน เพื่อเริ่มรอบใหม่จาก 0 อย่างปลอดภัย
  }

  // อัปเดตสถานะล่าสุด
  lastDirM1 = nextM1;
  lastDirM2 = nextM2;

  // เช็คแรงดัน Step-up พร้อมทำงาน
    if (voltageBoostActual >=  voltageBoostTarget-2) {  // <--- ปิดเงื่อนไขนี้ชั่วคราว

  // ควบคุม Motor 2
  MOTOR2(mux1_Data[2], mux1_Data[3]);

  // ควบคุม Motor 1 (ใส่ Logic เช็คกระแสที่ comment ไว้คืนได้ตรงนี้)
  MOTOR1(mux2_Data[0], mux2_Data[1]);
    }
     else {
      // ถ้าไฟไม่พอ ให้สั่งตัดการทำงานของมอเตอร์ทั้งสองตัวทันที
      MOTOR1_STOP();
      MOTOR2_STOP();
    }
}
void MOTOR_PWM(int A1, int A2, int A3, int A4) {
    if (voltageBoostActual >=  voltageBoostTarget-3) {
  int nextM1 = 0;
  int nextM2 = 0;
  // --- วิเคราะห์หาทิศทางที่จะไป ---
  if (A1 > 5 && A2 < 1) {  // เดินหน้า
    nextM1 = 2;
    nextM2 = 2;
  } else if (A2 > 5 && A1 < 1) {  // ถอยหลัง
    nextM1 = 1;
    nextM2 = 1;
  } else if (A3 > 5 && A4 <= 0) {  // เลี้ยวทางหนึ่ง
    nextM1 = 2;
    nextM2 = 1;
  } else if (A4 > 5 && A3 <= 0) {  // เลี้ยวอีกทางหนึ่ง
    nextM1 = 1;
    nextM2 = 2;
  }

  // ถ้าไม่มีการสั่งงานให้ออกไปเลย
  if (nextM1 == 0 && nextM2 == 0) return;

  // --- 🛡️ ส่วนตรวจสอบการป้องกัน (Direction Guard) ---
  // จะทำงานก็ต่อเมื่อเปลี่ยนทิศทางสลับขั้วทันที (ข้าม Neutral)
  bool m1MustStop = (lastDirM1 != 0 && nextM1 != 0 && lastDirM1 != nextM1);
  bool m2MustStop = (lastDirM2 != 0 && nextM2 != 0 && lastDirM2 != nextM2);

  // 💡 แก้ไข: ถ้ามีตัวใดตัวหนึ่งต้องเปลี่ยนทิศ ให้ "หยุดทั้งคู่" ทันที เพื่อไม่ให้รถเสียอาการ
  if (m1MustStop || m2MustStop) {

    // 1. สั่งเบรก ABS ทันที ทั้ง 2 ฝั่ง! (บังคับ true, true)
    Dual_SmartStop(true, true);

    // 2. หยุดพักเครื่อง 0.5 วินาที (ปรับจาก 1 วินาที เพราะ 1 วิมันนานไปสำหรับคนเล่น)
    Serial.println(">> DIRECTION GUARD: System Paused 0.5s for Safety...");
    delay(500);  // ห้ามลืมคูณ 8 เพราะ Timer0 ถูกเร่งไว้

    // 3. เคลียร์สถานะ
    lastDirM1 = 0;
    lastDirM2 = 0;
    pwmMotor1 = 0;
    pwmMotor2 = 0;
    return;  // จบการทำงานรอบนี้ ให้มันเริ่มหมุนทิศใหม่ในรอบหน้า
  }

  // --- สั่งงานจริงเมื่อปลอดภัยแล้ว ---
  // 💡 ใส่ max(0, ค่า) เพื่อป้องกันค่าติดลบไปกวน PWM
  if (nextM1 == 2 && nextM2 == 2) {
    MOTOR1L(max(0, A1 - flast_TC), 1);
    MOTOR2L(max(0, A1 - flast_TD), 1);
  } else if (nextM1 == 1 && nextM2 == 1) {
    MOTOR1R(max(0, A2 - flast_TC), 1);
    MOTOR2R(max(0, A2 - flast_TD), 1);
  } else if (nextM1 == 2 && nextM2 == 1) {
    MOTOR1L(A3, 1);
    MOTOR2R(A3, 1);
  } else if (nextM1 == 1 && nextM2 == 2) {
    MOTOR1R(A4, 1);
    MOTOR2L(A4, 1);
  }

  // อัปเดตสถานะล่าสุด
  lastDirM1 = nextM1;
  lastDirM2 = nextM2;
    }
     else {
      // ถ้าไฟไม่พอ ให้สั่งตัดการทำงานของมอเตอร์ทั้งสองตัวทันที
      MOTOR1_STOP();
      MOTOR2_STOP();
    }
}
// ========================================================
// 🌡️ ฟังก์ชันชดเชยความเพี้ยนแบบอัตราส่วน (Dynamic Thermal Drift)
// ========================================================
int compensateThermalDrift(long rawAmp, int rawTemp, int AMP_HOT) {
  // 1. ใส่ค่าสอบเทียบ (Calibration Data) ที่ได้จากการรันเทสที่ 20A
  const int TEMP_COLD = 600;
  const int AMP_COLD = 100;
  const int TEMP_HOT = 400;
  // const int AMP_HOT = 358;

  // 2. ถ้าเครื่องยังเย็นอยู่ -> ไม่ต้องชดเชย
  if (rawTemp >= TEMP_COLD) return (int)rawAmp;

  // 3. ป้องกันค่าอุณหภูมิทะลุขอบเขต
  if (rawTemp < TEMP_HOT) rawTemp = TEMP_HOT;

  long deltaTemp = TEMP_COLD - rawTemp;
  long maxDeltaTemp = TEMP_COLD - TEMP_HOT;

  // 4. หา "เปอร์เซ็นต์ความเพี้ยนสูงสุด" (คูณ 1000 เพื่อความละเอียดแทนจุดทศนิยม)
  // จากตัวอย่าง: (358 - 300) * 1000 / 300 = 193 (แปลว่าที่ร้อนสุด ค่าจะเพี้ยนบวกขึ้นมา 19.3%)
  long maxDriftPercent = ((AMP_HOT - AMP_COLD) * 1000) / AMP_COLD;

  // 5. หา % ความเพี้ยน ณ อุณหภูมิจริงในขณะนั้น
  long currentDriftPercent = (deltaTemp * maxDriftPercent) / maxDeltaTemp;

  // 6. สร้างตัวคูณชดเชย (1000 = 100%)
  // ถ้าเพี้ยน 19.3% ตัวคูณจะเป็น 1193
  long driftMultiplier = 1000 + currentDriftPercent;

  // 7. คำนวณกลับเป็นกระแสจริง (หารความเพี้ยนทิ้งไป)
  // สมมติรัน 5A (Raw=89): (89 * 1000) / 1193 = 74 (ค่าจริง)
  // สมมติรัน 20A (Raw=358): (358 * 1000) / 1193 = 300 (ค่าจริง)
  int correctedAmp = (rawAmp * 1000) / driftMultiplier;

  return correctedAmp;
}

void MOTOR(int rawAmp1, int rawAmp2, int VCC_last) {
  bool runM1 = false;
  bool runM2 = false;
  int currentDirM1 = 0;
  int currentDirM2 = 0;
  int SAFE_HOLD_PWM = 0;                      //<8
  static unsigned long limitReleaseTime = 0;  // ตัวแปรคุมเวลาจำกัดไฟ
  // 🚨 LAYER 1: FAST-TRIP (เช็คกระชากแรง และปรินต์ค่าออกมาดู)

  // ⚡ OPTIMIZATION: ใช้สูตรคูณแทน map (เร็วกว่ามาก ลดเวลาคำนวณจาก 100us -> 20us)
  // Slope M2 = (815-10)/5 = 161 | Slope M1 = (550-50)/5 = 100
  // สูตร: (Input - InMin) * Slope + OutMin

  long diffVCC = (VCC_MAX - 7);  // ขยายช่วงแรงดันเป็น 17V - 24V

  // ล็อคค่า VCC ให้อยู่ในกรอบ 17 ถึง 24 เท่านั้น เพื่อป้องกัน FAST_MAP คำนวณค่าออกเป็นติดลบ
  long safeVCC = constrain(VCC_last, diffVCC, VCC_MAX);

  //  int rawAmp2_con = (diffVCC * 151) + 10; //  635
  //  int rawAmp1_con = (diffVCC * 151) + 50; // 550
  int rawAmp1_con = FAST_MAP(safeVCC, diffVCC, VCC_MAX, 800, 1022);
  int rawAmp2_con = FAST_MAP(safeVCC, diffVCC, VCC_MAX, 800, 1022);
  // ========================================================
  // --- วัดเวลาที่ใช้ในการประมวลผลเงื่อนไข ---
  // static unsigned long lastDebugTime = 0;

  // 1. วัดแบบปกติ (รวมเวลาที่อาจถูก Interrupt แทรก)
  // unsigned long startTime = micros();

  // 💡 เช็คเงื่อนไขโดยตรงเลย ไม่ต้องผ่านตัวแปรวัดเวลา
  bool isTripped = (rawAmp2 > rawAmp2_con || rawAmp1 > rawAmp1_con);

  // unsigned long duration = micros() - startTime;

  // 2. วัดแบบปิด Interrupt (วัดความเร็วการคำนวณจริงๆ เพื่อพิสูจน์)
  // noInterrupts();
  // unsigned long startPure = micros();
  // volatile bool isTrippedPure = (rawAmp2 > rawAmp2_con || rawAmp1 > rawAmp1_con);
  // unsigned long durationPure = micros() - startPure;
  // interrupts();

  // ปริ้นทุกๆ 200ms (เวลาจริง) -> 200 * 8 = 1600 ticks
  // if (millis() - lastDebugTime > 200* 8) {
  //   lastDebugTime = millis();
  //   Serial.print(F(">>> Time (With Int): "));
  //   Serial.print(duration / 8);
  //   Serial.print(F(" us | (Pure CPU): "));
  //   Serial.print(durationPure / 8);
  //   Serial.println(F(" us"));
  // }

  if (isTripped) {
#ifdef ENABLE_SIMULATION
    // ⏱️ ตรวจสอบเวลาตอบสนอง (Reaction Time) เฉพาะโหมดเทส
    if (tripSimStart > 0) {
      unsigned long reactionTime = micros() - tripSimStart;
      Serial.print(F(">>> ⚡ TRIP DETECTED! Reaction Time: "));
      // 💡 หาร 8 เพื่อแสดงเวลาจริง (Real Time)
      Serial.print(reactionTime);
      Serial.println(F(" us"));
      tripSimStart = 0;  // เคลียร์ค่า เพื่อไม่ให้ปริ้นซ้ำ
    }
#endif

    // 🌟 1. ปฏิบัติการฉุกเฉิน: ตัด Step-up และลด PWM ทันที (Priority สูงสุด)
    OCR2B = 0;
    TCCR2A &= ~_BV(COM2B1);
    PORTD &= ~_BV(PD3);

    // บังคับขา PWM มอเตอร์ลงมาที่ค่าปลอดภัยทันทีในระดับ Register
    // 🌟 2. Smart Capping: เช็คก่อนว่าขาไหนเปิดอยู่ (เฉพาะขาที่มีค่า > 0)
    // Motor 1 (Timer 0)
    if (OCR0A > 0) OCR0A = SAFE_HOLD_PWM;
    if (OCR0B > 0) OCR0B = SAFE_HOLD_PWM;

    // Motor 2 (Timer 1)
    if (OCR1A > 0) OCR1A = SAFE_HOLD_PWM;
    if (OCR1B > 0) OCR1B = SAFE_HOLD_PWM;

    // 🌟 2. ล็อคสถานะซอฟต์แวร์ (Software Lock)
    // ตั้งเวลาพักระบบให้นานขึ้นเล็กน้อย เพื่อให้แน่ใจว่ากระแสลดลงจริง
    limitReleaseTime = millis() + (1000UL);

    // รีเซ็ตค่า PWM ในตัวแปรโปรแกรมให้เป็นค่าปลอดภัย (เมื่อระบบคืนกลับมาจะได้ไม่กระชาก)
    MAX_PWM_OUT = SAFE_HOLD_PWM;
    pwmMotor1 = SAFE_HOLD_PWM;
    pwmMotor2 = SAFE_HOLD_PWM;

    // 🌟 3. สั่งหยุดมอเตอร์และทำ ABS เบรกทันที (Hardware Cut)
    Dual_SmartStop(true, true);
    // 🌟 2. ปรินต์ค่าที่ทำให้เกิดการตัดออกมาดู (ตัดที่เท่าไหร่?)

    // 🌟 4. ปรินต์ค่าที่ทำให้เกิดการตัดออกมาดู (ตัดที่เท่าไหร่?)
    // Serial.print(F(">>> [TRIP DETECTED] M1: "));  //
    // Serial.print(rawAmp1);
    // Serial.print(F(" | M2: "));
    // Serial.print(rawAmp2);
    // Serial.print(" VCC ");
    // Serial.print(VCC);
    // Serial.print(" VCC_defalue ");
    // Serial.print(VCC_MAX);
    // Serial.print(" rawAmp1_con ");
    // Serial.print(rawAmp1_con);
    // Serial.print(" rawAmp2_con ");
    // Serial.print(rawAmp2_con);
    // Serial.println(" ");
    // จบรอบนี้ทันที เพื่อป้องกันลอจิกข้างล่างมาเขียนทับค่า OCR
    return;
  }

  //  Serial.print(rawAmp1);
  //  Serial.print(F(" | M2: "));
  //  Serial.print(rawAmp2);
  //  Serial.println(" VCC ");

  int amp1 = analogSmoothSMA(rawAmp1, bufferM1, indexM1, sumM1, NUM_SAMPLES);
  int amp2 = analogSmoothSMA(rawAmp2, bufferM2, indexM2, sumM2, NUM_SAMPLES);
  // int Aemp_Temp1 = compensateThermalDrift(amp1, motorTemp1, 600);
  // int Aemp_Temp2 = compensateThermalDrift(amp2, motorTemp2, 380);
  // ========================================================
  // 🌊 LAYER 2: SIGNAL PROCESSING & ACTIVE LIMIT
  // ========================================================

  // ถ้ากระแสต่อเนื่องเริ่มสูงเกิน (rawAmp2 = 415 || rawAmp1 = 630) = 33A ถึงตัดทันที (ปิดตรวจ temp ชั่วคราว)
  if (amp1 > 1000 || amp2 > 1000) {
    unsigned long newLimit = millis() + (5000UL);
    if (limitReleaseTime < newLimit) limitReleaseTime = newLimit;

    // 🌟 1. ปฏิบัติการฉุกเฉิน: ตัด Step-up และลด PWM ทันที (Priority สูงสุด)
    OCR2B = 0;
    TCCR2A &= ~_BV(COM2B1);
    PORTD &= ~_BV(PD3);

    // บังคับขา PWM มอเตอร์ลงมาที่ค่าปลอดภัยทันทีในระดับ Register
    // 🌟 2. Smart Capping: เช็คก่อนว่าขาไหนเปิดอยู่ (เฉพาะขาที่มีค่า > 0)
    // Motor 1 (Timer 0)
    if (OCR0A > 0) OCR0A = SAFE_HOLD_PWM;
    if (OCR0B > 0) OCR0B = SAFE_HOLD_PWM;

    // Motor 2 (Timer 1)
    if (OCR1A > 0) OCR1A = SAFE_HOLD_PWM;
    if (OCR1B > 0) OCR1B = SAFE_HOLD_PWM;

    // 🌟 2. ล็อคสถานะซอฟต์แวร์ (Software Lock)
    // ตั้งเวลาพักระบบให้นานขึ้นเล็กน้อย เพื่อให้แน่ใจว่ากระแสลดลงจริง
    limitReleaseTime = millis() + (1000UL);

    // รีเซ็ตค่า PWM ในตัวแปรโปรแกรมให้เป็นค่าปลอดภัย (เมื่อระบบคืนกลับมาจะได้ไม่กระชาก)
    MAX_PWM_OUT = SAFE_HOLD_PWM;
    pwmMotor1 = SAFE_HOLD_PWM;
    pwmMotor2 = SAFE_HOLD_PWM;

    // 🌟 3. สั่งหยุดมอเตอร์และทำ ABS เบรกทันที (Hardware Cut)
    Dual_SmartStop(true, true);
    // 🌟 2. ปรินต์ค่าที่ทำให้เกิดการตัดออกมาดู (ตัดที่เท่าไหร่?)

    // 🌟 4. ปรินต์ค่าที่ทำให้เกิดการตัดออกมาดู (ตัดที่เท่าไหร่?)
    // Serial.print(F(">>> [TRIP DETECTED SLOWE ] M1: "));  //
    // Serial.print(rawAmp1);
    // Serial.print(F(" | M2: "));
    // Serial.print(rawAmp2);
    // Serial.print(" VCC ");
    // Serial.print(VCC);
    // Serial.print(" VCC_defalue ");
    // Serial.print(VCC_MAX);
    // Serial.print(" rawAmp1_con ");
    // Serial.print(rawAmp1_con);
    // Serial.print(" rawAmp2_con ");
    // Serial.print(rawAmp2_con);
    // Serial.println(" ");
    // จบรอบนี้ทันที เพื่อป้องกันลอจิกข้างล่างมาเขียนทับค่า OCR

    return;
    // Serial.println(">>> ACTIVE LIMIT <<<");
  }
  // 🌟 คำนวณสถานะการจำกัดไฟ
  static float currentMaxPwm = 255;  // ใช้ float เพื่อความนุ่มนวลในการคำนวณ
  bool isLimiting = (millis() < limitReleaseTime);

  if (isLimiting) {
    // ถ้ายังติด Limit ให้กดเพดานไว้ที่ค่าปลอดภัย
    currentMaxPwm = SAFE_HOLD_PWM;
  } else {
    // ถ้าพ้นช่วง Limit แล้ว ให้ค่อยๆ เพิ่มเพดานขึ้นไปจนถึง 255
    if (currentMaxPwm < 255) {
      // 🌟 ปรับความเร็วในการ "คืนพลัง" ตรงนี้
      // ถ้าบวก 0.5 และ Loop รันเร็ว รถจะฟื้นตัวในเวลาประมาณ 1-2 วินาที
      currentMaxPwm += 5;

      if (currentMaxPwm > 255) currentMaxPwm = 255;
    }
  }

  // ส่งค่าที่คำนวณได้ไปใช้งาน
  MAX_PWM_OUT = (int)currentMaxPwm;

  // 🛡️ ปรับค่าเร่งความเร็ว (Soft Start) ไม่ให้กระโดดข้ามเพดาน
  if (pwmMotor1 > MAX_PWM_OUT) pwmMotor1 = MAX_PWM_OUT;
  if (pwmMotor2 > MAX_PWM_OUT) pwmMotor2 = MAX_PWM_OUT;

  // ========================================================
  // 🚀 จัดการ IGBTC (Step-up) ตรงนี้จุดเดียว! ทำงานตลอดเวลา
  // ========================================================
  if (!isLimiting) {
    PWMIGBTC();
    DDRD |= _BV(PD3);  // บังคับให้ขา 3 (PD3) เป็น Output ชัวร์ๆ
    TCCR2A |= _BV(COM2B1);
    OCR2B = pwmBoostStepUp;
  } else {
    OCR2B = 0;  // ปิดการทำงานเมื่อติด Limit Safety
  }

  // ========================================================
  // 3. วิเคราะห์ทิศทาง (เหมือนเดิมของคุณ)
  // ========================================================
  if (mux2_Data[0] > 900) currentDirM1 = 1;
  else if (mux2_Data[1] > 900) currentDirM1 = 2;
  else currentDirM1 = 0;

  if (mux1_Data[2] > 900) currentDirM2 = 1;
  else if (mux1_Data[3] > 900) currentDirM2 = 2;
  else currentDirM2 = 0;

  // (ส่วน Direction Guard ของคุณ...)
  // ========================================================
  // 4. การตัดสินใจขับเคลื่อน (EXECUTION)
  // ========================================================
  if (currentDirM1 != 0 || currentDirM2 != 0) {
    runM1 = true;
    runM2 = true;

    // 🌟 เปิด Step-up เฉพาะตอนที่มีการสั่งงานมอเตอร์
    if (!isLimiting) {
      PWMIGBTC();
      DDRD |= _BV(PD3);
      TCCR2A |= _BV(COM2B1);
      OCR2B = pwmBoostStepUp;
    } else {
      OCR2B = 0;
    }

    // Serial.println(F("MOTOR: calling MOTER_SWITCH (direct mux direction)."));
    MOTER_SWITCH();
  } else if (rcCommand1 > 1 || rcCommand2 > 1 || rcCommand3 > 1 || rcCommand4 > 1) {
    runM1 = true;
    runM2 = true;

    // 🌟 เปิด Step-up เฉพาะตอนที่มีการสั่งงานมอเตอร์
    if (!isLimiting) {
      PWMIGBTC();
      DDRD |= _BV(PD3);
      TCCR2A |= _BV(COM2B1);
      OCR2B = pwmBoostStepUp;
    } else {
      OCR2B = 0;
    }
    Serial.print("RC CMD -> 1: "); Serial.print(rcCommand1);
          Serial.print(" | 2: "); Serial.print(rcCommand2);
          Serial.print(" | 3: "); Serial.print(rcCommand3);
          Serial.print(" | 4: "); Serial.println(rcCommand4);
    Serial.println(F("MOTOR: calling MOTOR_PWM (rcCommand)."));
    MOTOR_PWM(rcCommand1, rcCommand2, rcCommand3, rcCommand4);
  } else {
    OCR2B = 0;  // ปิด Step-up เมื่อไม่ได้สั่งงาน
    runM1 = false;
    runM2 = false;
    pwmMotor1 = 0;
    pwmMotor2 = 0;
    lastDirM1 = 0;
    lastDirM2 = 0;
  }
  // 5. ระบบเบรกอัตโนมัติ (ABS)
  // สั่งเบรกเฉพาะเมื่อหยุดสั่งงาน และไม่ได้อยู่ในช่วงจำกัดไฟ (เพื่อกันสะดุดตอนลดไฟ)
  Dual_SmartStop(!runM1 && !isLimiting, !runM2 && !isLimiting);
}
