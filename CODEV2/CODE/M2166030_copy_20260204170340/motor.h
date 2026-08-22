// 🌟 ประกาศตัวแปร Global กำหนดเพดาน PWM (สำหรับ Active Current Limit)
int MAX_PWM_OUT = 255;

// --- ตั้งค่า % การตัดแบตเตอรี่ต่ำ (UVLO) ---
// กำหนดว่าหากแรงดัน (VCC) ตกลงเหลือต่ำกว่ากี่ % ของแรงดันตอนเปิดเครื่อง ให้ตัดการทำงาน
const int BATTERY_CUTOFF_PERCENT = 80;  // (ค่าแนะนำ: 75-80%)

// ----------------------------------------------------------------
// 🚀 REFACTOR: ย้ายตัวแปรที่ใช้ร่วมกันออกมาเป็น file-level static
// ----------------------------------------------------------------
// ประกาศไว้ด้านบนสุดของไฟล์ เพื่อให้ทุกฟังก์ชันเข้าถึงได้
static int lastDirM1 = 0;  // 0=Stop, 1=Forward/R, 2=Reverse/L
static int lastDirM2 = 0;

static unsigned long limitReleaseTime = 0;  // ตัวแปรคุมเวลาจำกัดไฟ
const int SAFE_HOLD_PWM = 0;                // ค่า PWM ปลอดภัยตอนตัดกระแส

#ifdef ENABLE_SIMULATION
extern unsigned long tripSimStart;  // อ้างอิงตัวแปรจากไฟล์ .ino เฉพาะโหมดเทส
#endif
#define FAST_MAP(x, in_min, in_max, out_min, out_max) \
  (((x) - (in_min)) * ((out_max) - (out_min)) / ((in_max) - (in_min)) + (out_min))
void Dual_SmartStop(bool stopM1, bool stopM2) {
  static bool hasRunM1 = false;
  static bool hasRunM2 = false;

  // 1. รีเซ็ตสถานะ ถ้ามีการสั่งวิ่งใหม่
  if (!stopM1)
    hasRunM1 = false;
  if (!stopM2)
    hasRunM2 = false;

  // เช็คว่ามีตัวไหนต้องหยุด และยังไม่ได้ทำ ABS หรือไม่
  bool needStopM1 = (stopM1 && !hasRunM1);
  bool needStopM2 = (stopM2 && !hasRunM2);

  // ถ้าไม่มีใครต้องการหยุด (หรือทำเสร็จไปแล้วทั้งคู่) ก็ออกจากฟังก์ชันเลย
  if (!needStopM1 && !needStopM2)
    return;

  // =========================================================
  // STEP 1: KILL SWITCH (ทำพร้อมกันทันที)
  // =========================================================
  // 1. ปฏิบัติการฉุกเฉิน: ตัด Step-up และลด PWM
  OCR2B = 0;
  TCCR2A &= ~_BV(COM2B1);
  PORTD &= ~_BV(PD3);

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
    DDRB |= (_BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3));  // ย้ำ Output
    cli();
    PORTB &= ~(_BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3));
    sei();  // สั่ง LOW
  }

  // =========================================================
  // STEP 2: SAFETY DELAY (รอพร้อมกันทีเดียว)
  // =========================================================
  delay(400);  // รอ 50ms (เวลาจริง) ให้ MOSFET คายประจุและกระแสสลายตัวทั้ง 2 ฝั่ง

  // =========================================================
  // STEP 3: ABS BRAKING (Loop เดียว คุม 2 ตัว)
  // =========================================================
  // Serial.println(">> Dual Safe Braking...");

  for (int step = 0; step < 15; step++) {

    // 1. จังหวะกดเบรก (Brake ON)
    if (needStopM1)
      PORTD |= (_BV(PD4) | _BV(PD7));
    if (needStopM2) {
      cli();
      PORTB |= (_BV(PB0) | _BV(PB3));
      sei();
    }

    // 2. หน่วงเวลาเบรก (เพื่อให้กระแสไหลจริงก่อนค่อยวัด)
    // เราแบ่ง delay เป็น 2 ช่วง เพื่อให้กระแสพุ่งเต็มที่ก่อนอ่าน
    // delayMicroseconds(200 + (step * 200));
    delay((step + 5) * 5);
    // 3. 🛡️ อ่านกระแส "ตอนกำลังเบรก" (Critical Point)
    // ต้องอ่านตรงนี้! เพราะเป็นช่วงที่ MOSFET รับภาระหนักสุด
    int amp1 = 0;
    int amp2 = 0;

    // อ่านเฉพาะตัวที่กำลังเบรกเพื่อประหยัดเวลา (analogRead กินเวลา ~100us)
    if (needStopM1)
      amp1 = fastReadADC(0);
    if (needStopM2)
      amp2 = fastReadADC(1);  // ถ้ามี Sensor ตัวที่ 2 เปิดใช้บรรทัดนี้
    // 4. 🛡️ เช็คเงื่อนไขตัดการทำงาน (Safety Cut)
    // ถ้ากระแสเกิน 500 (หรือค่าที่คุณตั้ง) ให้เลิกเบรกทันที
    if (amp1 > 1000 || amp2 > 1000) {
      // สั่ง Step ให้ทะลุ Loop เพื่อจบการทำงานทันทีในรอบถัดไป
      step = 41;
      if (needStopM1)
        PORTD &= ~(_BV(PD4) | _BV(PD7));
      if (needStopM2) {
        cli();
        PORTB &= ~(_BV(PB0) | _BV(PB3));
        sei();
      }
      // (Optional) ถ้าอยากให้ปลอดภัยสุดๆ สั่ง break; เลยก็ได้
      // แต่ต้องมั่นใจว่าข้างล่างมีการสั่งปิด (ซึ่งโค้ดนี้มีอยู่แล้ว)
    }

    // 5. จังหวะปล่อยไหล (Coast / Brake OFF)
    // ต้องสั่งปิดเสมอ! แม้จะ step = 41 แล้วก็ตาม บรรทัดนี้จะทำงานส่งท้ายให้ MOSFET ปลอดภัย
    if (needStopM1)
      PORTD &= ~(_BV(PD4) | _BV(PD7));
    if (needStopM2) {
      cli();
      PORTB &= ~(_BV(PB0) | _BV(PB3));
      sei();
    }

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
    cli();
    PORTB &= ~(_BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3));
    sei();
    pwmMotor2 = 0;
    hasRunM2 = true;
  }
}
// ----------------------------------------------------------------
// 🚀 REFACTOR: สร้างฟังก์ชันผู้ช่วยสำหรับจัดการเหตุฉุกเฉิน
// ----------------------------------------------------------------
static void _triggerEmergencyCutoff(unsigned long lockoutDuration, int current1,
                                    int current2, int Amp1_Limit,
                                    int Amp2_Limit, const char *reason) {

  // 1. ตัดระบบ Step-up ทันที
  OCR2B = 0;
  TCCR2A &= ~_BV(COM2B1);
  PORTD &= ~_BV(PD3);

  // 2. หยุดมอเตอร์ที่ระดับ Timer
  MOTOR1_STOP();
  MOTOR2_STOP();

  // 3. ย้ำความปลอดภัย: ดึงขาสัญญาณมอเตอร์ทุกขาให้เป็น LOW (ตัดทุกอย่าง 100%)
  PORTD &= ~(_BV(PD4) | _BV(PD5) | _BV(PD6) | _BV(PD7));  // ล้างสถานะขา Motor 1
  cli();
  PORTB &= ~(_BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3));
  sei();  // ล้างสถานะขา Motor 2

  // 4. เคลียร์ตัวแปรสถานะให้เป็น 0 เพื่อเริ่มใหม่เมื่อพ้นวิกฤต
  pwmMotor1 = 0;
  pwmMotor2 = 0;
  lastDirM1 = 0;
  lastDirM2 = 0;

  Serial.print(">> EMERGENCY CUTOFF: ");
  Serial.print(" (SMA:");
  Serial.print(current1);
  Serial.print(") ");
  Serial.print(" (SMA:");
  Serial.print(current2);
  Serial.println(") ");
  Serial.println(reason);

  MOTOR1_STOP();
  MOTOR2_STOP();
  // 5. 🛑 แช่แข็งระบบ (Hard Freeze) สำคัญที่สุด!
  // หยุด CPU ไม่ให้ทำคำสั่งอื่นเลยนอกจากรอให้เวลาผ่านไป เพื่อให้มอเตอร์หยุดสนิท 100%
  unsigned long startWait = sysMillis;
  while (sysMillis - startWait < lockoutDuration) {
    wdt_reset();               // ลูบหัว Watchdog ไม่ให้บอร์ดรีเซ็ตตัวเอง
    sysMillis = millis() / 8;  // อัปเดตเวลา
  }

  // 6. ล็อคสถานะระบบ (Software Lockout) ป้องกันกระแสกระชากตอนเริ่มใหม่
  unsigned long newLimit = sysMillis + lockoutDuration;
  if (limitReleaseTime < newLimit)
    limitReleaseTime = newLimit;
}

// ==========================================
//  ฟังก์ชัน MOTOR 2 (Driver A/B: ขา 9, 10, 8, 11)
//  ควบคุมผ่าน Timer1 และ PORTB
// ==========================================
void MOTOR2R(int a, int b) {
  // 🛡️ จำกัดเพดาน PWM ตามระบบ Active Limit เพื่อป้องกันบอร์ดรีเซ็ต
  a = constrain(a, 0, MAX_PWM_OUT);

  // 🔍 ตรวจสอบว่าฝั่งตรงข้าม (ซ้าย/BI) ทำงานอยู่หรือไม่?
  bool wasLeftActive = (TCCR1A & _BV(COM1B1)) || (PORTB & _BV(PB0));

  // 1. ดับฝั่งซ้าย (BI) และตัด PWM ทิ้งเลย (เพื่อให้ดับสนิท 100%)
  OCR1B = 0;
  TCCR1A &= ~_BV(COM1B1);           // <--- ตัดการเชื่อมต่อขา 10
  PORTB &= ~(_BV(PB0) | _BV(PB2));  // 🛡️ ดับขา CI (Digital) และ ขา BI (PWM) ให้เป็น 0 ชัวร์ๆ

  // 🛡️ One-Shot Dead-time: หน่วงเวลาเฉพาะจังหวะเพิ่งสลับทางจริงๆ
  if (wasLeftActive) {
    delayMicroseconds(1000);  // รอ 500us ให้ MOSFET คายประจุก่อนเปิดอีกฝั่ง
  }

  // 🚨 แก้ปัญหา AVR Fast PWM บั๊ก (OCR=0 จะมีไฟรั่ว 1 clock)
  if (a == 0) {
    TCCR1A &= ~_BV(COM1A1);  // ตัดการเชื่อมต่อ Timer จากขา 9
    cli();
    PORTB &= ~(_BV(PB1) | _BV(PB3));
    sei();  // บังคับขา 9 (PB1) และ ขา 11 (PB3) ลง LOW
  } else {
    // 2. เชื่อมต่อ PWM ขา 9 (AI) กลับมาใช้งาน
    TCCR1A |= _BV(COM1A1);

    // 3. ขับฝั่งขวา (AI)
    OCR1A = a;

    // 4. สั่ง Digital DI
    if (b)
      PORTB |= _BV(PB3);
    else
      PORTB &= ~_BV(PB3);
  }
}

void MOTOR2L(int a, int b) {
  // 🛡️ จำกัดเพดาน PWM ตามระบบ Active Limit เพื่อป้องกันบอร์ดรีเซ็ต
  a = constrain(a, 0, MAX_PWM_OUT);

  // 🔍 ตรวจสอบว่าฝั่งตรงข้าม (ขวา/AI) ทำงานอยู่หรือไม่?
  bool wasRightActive = (TCCR1A & _BV(COM1A1)) || (PORTB & _BV(PB3));

  // 1. ดับฝั่งขวา (AI) และตัด PWM ทิ้ง
  OCR1A = 0;
  TCCR1A &= ~_BV(COM1A1);           // <--- ตัดการเชื่อมต่อขา 9
  PORTB &= ~(_BV(PB3) | _BV(PB1));  // 🛡️ ดับขา DI (Digital) และ ขา AI (PWM) ให้เป็น 0 ชัวร์ๆ

  // 🛡️ One-Shot Dead-time
  if (wasRightActive) {
    delayMicroseconds(1000);
  }

  // 🚨 แก้ปัญหา AVR Fast PWM บั๊ก (OCR=0 จะมีไฟรั่ว 1 clock)
  if (a == 0) {
    TCCR1A &= ~_BV(COM1B1);  // ตัดการเชื่อมต่อ Timer จากขา 10
    cli();
    PORTB &= ~(_BV(PB2) | _BV(PB0));
    sei();  // บังคับขา 10 (PB2) และ ขา 8 (PB0) ลง LOW
  } else {
    // 2. เชื่อมต่อ PWM ขา 10 (BI) กลับมาใช้งาน
    TCCR1A |= _BV(COM1B1);

    // 3. ขับฝั่งซ้าย (BI)
    OCR1B = a;

    // 4. สั่ง Digital CI
    if (b)
      PORTB |= _BV(PB0);
    else
      PORTB &= ~_BV(PB0);
  }
}

void MOTOR2_STOP() {
  pwmMotor2 = 0;

  // สั่งดับและตัดการเชื่อมต่อ PWM ทั้งสองขา
  OCR1A = 0;
  OCR1B = 0;
  TCCR1A &= ~(_BV(COM1A1) | _BV(COM1B1));  // <--- ตัด PWM ทิ้งทั้งคู่ ดับสนิทแน่นอน

  // ย้ำความปลอดภัย: สั่งขา Digital ทั้งหมดให้เป็น LOW (0)
  // รวมทั้งขาที่เคยใช้เป็น PWM (PB1, PB2) เพื่อป้องกันแรงดันค้าง
  cli();
  PORTB &= ~(_BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3));
  sei();
}

// ==========================================
//  ฟังก์ชัน MOTOR 1 (Driver E/F: ขา 5, 6, 4, 7)
//  ควบคุมผ่าน Timer0 และ PORTD
void MOTOR1R(int a, int b) {
  // 🛡️ จำกัดเพดาน PWM ตามระบบ Active Limit เพื่อป้องกันบอร์ดรีเซ็ต
  a = constrain(a, 0, MAX_PWM_OUT);

  // 🔍 ตรวจสอบว่าฝั่งตรงข้าม (ซ้าย/EI) ทำงานอยู่หรือไม่?
  bool wasLeftActive = (TCCR0A & _BV(COM0B1)) || (PORTD & _BV(PD7));

  // 1. ดับฝั่งซ้าย (EI) และตัด PWM ทิ้ง
  OCR0B = 0;
  TCCR0A &= ~_BV(COM0B1);           // <--- ตัดการเชื่อมต่อขา 5
  PORTD &= ~(_BV(PD7) | _BV(PD5));  // 🛡️ ดับขา HI (Digital) และ ขา EI (PWM) ให้เป็น 0 ชัวร์ๆ

  // 🛡️ One-Shot Dead-time: หน่วงเวลาเฉพาะจังหวะเพิ่งสลับทางจริงๆ
  if (wasLeftActive) {
    delayMicroseconds(1000);  // รอ 500us ให้ MOSFET คายประจุก่อนเปิดอีกฝั่ง
  }

  // 🚨 แก้ปัญหา AVR Fast PWM บั๊ก (OCR=0 จะมีไฟรั่ว 1 clock)
  if (a == 0) {
    TCCR0A &= ~_BV(COM0A1);           // ตัดการเชื่อมต่อ Timer จากขา 6
    PORTD &= ~(_BV(PD6) | _BV(PD4));  // บังคับขา 6 (PD6) และ ขา 4 (PD4) ลง LOW
  } else {
    // 2. เชื่อมต่อ PWM ขา 6 (FI) กลับมาใช้งาน
    TCCR0A |= _BV(COM0A1);

    // 3. ขับฝั่งขวา (FI)
    OCR0A = a;

    // 4. สั่ง Digital GI
    if (b)
      PORTD |= _BV(PD4);
    else
      PORTD &= ~_BV(PD4);
  }
}

void MOTOR1L(int a, int b) {
  // 🛡️ จำกัดเพดาน PWM ตามระบบ Active Limit เพื่อป้องกันบอร์ดรีเซ็ต
  a = constrain(a, 0, MAX_PWM_OUT);

  // 🔍 ตรวจสอบว่าฝั่งตรงข้าม (ขวา/FI) ทำงานอยู่หรือไม่?
  bool wasRightActive = (TCCR0A & _BV(COM0A1)) || (PORTD & _BV(PD4));

  // 1. ดับฝั่งขวา (FI) และตัด PWM ทิ้ง
  OCR0A = 0;
  TCCR0A &= ~_BV(COM0A1);           // <--- ตัดการเชื่อมต่อขา 6
  PORTD &= ~(_BV(PD4) | _BV(PD6));  // 🛡️ ดับขา GI (Digital) และ ขา FI (PWM) ให้เป็น 0 ชัวร์ๆ

  // 🛡️ One-Shot Dead-time
  if (wasRightActive) {
    delayMicroseconds(1000);
  }

  // 🚨 แก้ปัญหา AVR Fast PWM บั๊ก (OCR=0 จะมีไฟรั่ว 1 clock)
  if (a == 0) {
    TCCR0A &= ~_BV(COM0B1);           // ตัดการเชื่อมต่อ Timer จากขา 5
    PORTD &= ~(_BV(PD5) | _BV(PD7));  // บังคับขา 5 (PD5) และ ขา 7 (PD7) ลง LOW
  } else {
    // 2. เชื่อมต่อ PWM ขา 5 (EI) กลับมาใช้งาน
    TCCR0A |= _BV(COM0B1);

    // 3. ขับฝั่งซ้าย (EI)
    OCR0B = a;

    // 4. สั่ง Digital HI
    if (b)
      PORTD |= _BV(PD7);
    else
      PORTD &= ~_BV(PD7);
  }
}
void MOTOR1_STOP() {
  pwmMotor1 = 0;

  // สั่งดับและตัดการเชื่อมต่อ PWM ทั้งสองขา
  OCR0A = 0;
  OCR0B = 0;
  TCCR0A &= ~(_BV(COM0A1) | _BV(COM0B1));  // <--- ตัด PWM ทิ้งทั้งคู่

  // ย้ำความปลอดภัย: สั่งขา Digital ทั้งหมดให้เป็น LOW (0)
  // รวมทั้งขาที่เคยใช้เป็น PWM (PD5, PD6) เพื่อป้องกันแรงดันค้าง
  PORTD &= ~(_BV(PD4) | _BV(PD5) | _BV(PD6) | _BV(PD7));
}

void MOTOR2(int a, int b) {
  // 🚀 REFACTOR: เพิ่ม Timer-based Soft Start เพื่อลดการกระชากไฟ
  static unsigned long lastRampTime = 0;
  const unsigned long RAMP_INTERVAL =
    15;  // เพิ่มจาก 10 เป็น 15 ms (หน่วงเวลาต่อสเต็ปนานขึ้น)

  // --- กรณีเดินหน้า ---
  if (a > 900) {
    if (pwmMotor2 < MAX_PWM_OUT && (sysMillis - lastRampTime >= RAMP_INTERVAL)) {
      lastRampTime = sysMillis;
      // --- ลอจิก S-Curve สำหรับสวิตช์ (เดินหน้า) ---
      int step = 2;
      if (pwmMotor2 < 20)
        step = 1;  // ช่วงแรก (0-20) ออกตัวช้ามาก
      else if (pwmMotor2 < 65)
        step = 2;  // ช่วงกลาง (20-65) เร็วขึ้นนิดหน่อย
      else
        step = 4;  // ช่วงปลาย (65-255) เร่งเต็มสปีด

      if ((int)pwmMotor2 + step > MAX_PWM_OUT)
        pwmMotor2 = MAX_PWM_OUT;
      else
        pwmMotor2 += step;
    }
    // 🐛 BUG FIX: แก้ไขให้ทิศทางตรงกับโหมด RC (L = Forward)
    MOTOR2L(pwmMotor2, 1);
  }
  // --- กรณีถอยหลัง ---
  else if (b > 900) {
    if (pwmMotor2 < MAX_PWM_OUT && (sysMillis - lastRampTime >= RAMP_INTERVAL)) {
      lastRampTime = sysMillis;
      // --- ลอจิก S-Curve สำหรับสวิตช์ (ถอยหลัง) ---
      int step = 2;
      if (pwmMotor2 < 20)
        step = 1;
      else if (pwmMotor2 < 65)
        step = 2;
      else
        step = 4;

      if ((int)pwmMotor2 + step > MAX_PWM_OUT)
        pwmMotor2 = MAX_PWM_OUT;
      else
        pwmMotor2 += step;
    }
    // 🐛 BUG FIX: แก้ไขให้ทิศทางตรงกับโหมด RC (R = Reverse)
    MOTOR2R(pwmMotor2, 1);
  }
  // --- กรณีหยุด ---
  else {
    MOTOR2_STOP();
  }
}

// ==========================================

void MOTOR1(int a, int b) {
  // 🚀 REFACTOR: เพิ่ม Timer-based Soft Start เพื่อลดการกระชากไฟ
  static unsigned long lastRampTime = 0;
  const unsigned long RAMP_INTERVAL =
    15;  // เพิ่มจาก 10 เป็น 15 ms (หน่วงเวลาต่อสเต็ปนานขึ้น)

  // === กรณีเดินหน้า ===
  if (a > 900) {
    if (pwmMotor1 < MAX_PWM_OUT && (sysMillis - lastRampTime >= RAMP_INTERVAL)) {
      lastRampTime = sysMillis;
      // --- ลอจิก S-Curve สำหรับสวิตช์ (เดินหน้า) ---
      int step = 2;
      if (pwmMotor1 < 20)
        step = 1;  // ช่วงแรก (0-20) ออกตัวช้ามาก
      else if (pwmMotor1 < 65)
        step = 2;  // ช่วงกลาง (20-65) เร็วขึ้นนิดหน่อย
      else
        step = 4;  // ช่วงปลาย (65-255) เร่งเต็มสปีด

      if ((int)pwmMotor1 + step > MAX_PWM_OUT)
        pwmMotor1 = MAX_PWM_OUT;
      else
        pwmMotor1 += step;
    }
    // 🐛 BUG FIX: แก้ไขให้ทิศทางตรงกับโหมด RC (L = Forward)
    MOTOR1L(pwmMotor1, 1);
  }
  // === กรณีถอยหลัง ===
  else if (b > 900) {
    if (pwmMotor1 < MAX_PWM_OUT && (sysMillis - lastRampTime >= RAMP_INTERVAL)) {
      lastRampTime = sysMillis;
      // --- ลอจิก S-Curve สำหรับสวิตช์ (ถอยหลัง) ---
      int step = 2;
      if (pwmMotor1 < 20)
        step = 1;
      else if (pwmMotor1 < 65)
        step = 2;
      else
        step = 4;

      if ((int)pwmMotor1 + step > MAX_PWM_OUT)
        pwmMotor1 = MAX_PWM_OUT;
      else
        pwmMotor1 += step;
    }
    // 🐛 BUG FIX: แก้ไขให้ทิศทางตรงกับโหมด RC (R = Reverse)
    MOTOR1R(pwmMotor1, 1);
  }
  // === กรณีหยุด ===
  else {
    MOTOR1_STOP();
  }
}
//  MAIN CONTROL FUNCTION
// MOTOR 2 ใช้ตัวแปรขา: AI=9, BI=10, CI=8, DI=11

// ==========================================
//  ฟังก์ชัน MOTOR 2 (Driver A/B: ขา 9, 10, 8, 11)

// ==========================================
// ==========================================
void MOTER_SWITCH(int m1_fwd, int m1_rev, int m2_fwd, int m2_rev) {
  // เช็คแรงดัน Step-up พร้อมทำงาน
  if (voltageBoostActual > voltageBoostActual - 2) {  // <--- ปิดเงื่อนไขนี้ชั่วคราว

    // ควบคุม Motor 2
    MOTOR2(m2_fwd, m2_rev);

    // ควบคุม Motor 1 (ใส่ Logic เช็คกระแสที่ comment ไว้คืนได้ตรงนี้)
    MOTOR1(m1_fwd, m1_rev);
  } else {
    MOTOR1_STOP();
    MOTOR2_STOP();
  }
}

void MOTOR_PWM(int A1, int A2, int A3, int A4) {
  if (voltageBoostActual > voltageBoostActual - 2) {

    // --- 🚀 Soft Start สำหรับจังหวะเลี้ยว (A3, A4) ---
    static int softA3 = 0, softA4 = 0;
    static unsigned long lastTurnRampTime = 0;

    // ถ้ายกจอยสติ๊ก (ไม่เลี้ยว) บังคับให้เป็น 0 ทันที เพื่อให้การเลี้ยวครั้งหน้าเริ่มจาก 0 เสมอ
    if (A3 <= 5)
      softA3 = 0;
    if (A4 <= 5)
      softA4 = 0;

    // ค่อยๆ ไต่ระดับความเร็ว
    if (sysMillis - lastTurnRampTime >= 5) {  // อัปเดตทุกๆ 5ms
      lastTurnRampTime = sysMillis;
      int step = 2;  // ความเร็วในการเร่ง (ปรับค่าน้อย = นุ่มนวลขึ้น, ค่ามาก = เร่งไวขึ้น)

      if (A3 > 5) {
        if (softA3 < A3)
          softA3 = min(softA3 + step, A3);  // ไต่ระดับขึ้น
        else if (softA3 > A3)
          softA3 = A3;  // แต่ถ้าผ่อนจอย ให้ลดความเร็วตามมือทันที
      }

      if (A4 > 5) {
        if (softA4 < A4)
          softA4 = min(softA4 + step, A4);  // ไต่ระดับขึ้น
        else if (softA4 > A4)
          softA4 = A4;  // แต่ถ้าผ่อนจอย ให้ลดความเร็วตามมือทันที
      }
    }

    int nextM1 = 0;
    int nextM2 = 0;
    // --- วิเคราะห์หาทิศทางที่จะไป ---
    if (A1 > 10 && A2 < 10) {  // เดินหน้า
      nextM1 = 2;
      nextM2 = 2;
    } else if (A2 > 10 && A1 < 10) {  // ถอยหลัง
      nextM1 = 1;
      nextM2 = 1;
    } else if (A3 > 5 && A4 <= 5) {  // เลี้ยวทางหนึ่ง (ซ้าย)
      if (sw5 == 1) {                // ตรวจสอบ sw5 (ช่องที่ 2) ว่าเปิดโหมดหมุนทางเดียวกันหรือไม่
        nextM1 = 2;                  // เดินหน้า (L)
        nextM2 = 2;                  // เดินหน้า (L) ไปทางเดียวกัน
      } else {
        nextM1 = 2;
        nextM2 = 1;
      }
    } else if (A4 > 5 && A3 <= 5) {  // เลี้ยวอีกทางหนึ่ง (ขวา)
      if (sw5 == 1) {
        nextM1 = 1;  // ถอยหลัง (R)
        nextM2 = 1;  // ถอยหลัง (R) ไปทางเดียวกัน
      } else {
        nextM1 = 1;
        nextM2 = 2;
      }
    }

    // ถ้าไม่มีการสั่งงาน (หรือคำสั่งขัดแย้งกัน) ให้หยุดมอเตอร์แล้วออกไปเลย
    if (nextM1 == 0 && nextM2 == 0) {
      MOTOR1_STOP();
      MOTOR2_STOP();

      return;
    }

    // --- 🛡️ ส่วนตรวจสอบการป้องกัน (Direction Guard) ---
    bool m1MustStop = (lastDirM1 != 0 && lastDirM1 != nextM1);
    bool m2MustStop = (lastDirM2 != 0 && lastDirM2 != nextM2);

    // 💡 แก้ไข: ถ้ามีตัวใดตัวหนึ่งต้องเปลี่ยนทิศ ให้ "หยุดทั้งคู่" ทันที เพื่อไม่ให้รถเสียอาการ
    if (m1MustStop || m2MustStop) {

      // 🛑 ตรวจสอบก่อนเคลียร์สถานะ: ว่าเป็นการเข้าหรือออกจากโหมดหมุนตัวหรือไม่
      bool isEnteringSpin = (nextM1 != nextM2);  // กำลังจะเริ่มหมุนตัว
      bool isExitingSpin =
        (lastDirM1 != lastDirM2);  // เพิ่งหมุนตัวเสร็จและกำลังจะเดินหน้า/ถอยหลัง

      // 1. 🚀 IMPROVEMENT: สั่งเบรกแบบ Active Braking เพื่อล้างพลังงานก่อนหมุนกลับทาง
      Dual_SmartStop(true, true);

      // 3. เคลียร์สถานะ
      lastDirM1 = 0;
      lastDirM2 = 0;
      // pwmMotor1 และ pwmMotor2 ถูกเคลียร์เป็น 0 ภายใน Dual_SmartStop() แล้ว

      // 🚨 BUG FIX: เคลียร์ค่า Soft Start ของจอยเลี้ยวด้วย!
      softA3 = 0;
      softA4 = 0;
      delay(1000);
      // ตามที่คุณขอมา: เปลี่ยนเข้าเลี้ยว หรือออกจากเลี้ยวไปเดินหน้า/ถอยหลัง ต้องหน่วงเวลา
      if (isEnteringSpin || isExitingSpin) {
        Dual_SmartStop(true, true);
        delay(1000);  // หน่วงเวลาให้รถหยุดนิ่งสนิท (ปรับลด/เพิ่มได้ที่นี่)
      }

      return;  // จบการทำงานรอบนี้ ให้มันเริ่มหมุนทิศใหม่ในรอบหน้า
    }

    // --- สั่งงานจริงเมื่อปลอดภัยแล้ว ---
    // 💡 ใส่ max(0, ค่า) เพื่อป้องกันค่าติดลบไปกวน PWM
    if (nextM1 == 2 && nextM2 == 2) {
      if ((sw5 == 1) && A3 > 5) {
        MOTOR1L(softA3, 1);
        MOTOR2L(softA3, 1);
      } else {
        MOTOR1L(max(0, A1 - flast_TC), 1);
        MOTOR2L(max(0, A1 - flast_TD), 1);
      }
    } else if (nextM1 == 1 && nextM2 == 1) {
      if ((sw5 == 1) && A4 > 5) {
        MOTOR1R(softA4, 1);
        MOTOR2R(softA4, 1);
      } else {
        MOTOR1R(max(0, A2 - flast_TC), 1);
        MOTOR2R(max(0, A2 - flast_TD), 1);
      }
    } else if (nextM1 == 2 && nextM2 == 1) {
      MOTOR1L(softA3, 1);
      MOTOR2R(softA3, 1);
    } else if (nextM1 == 1 && nextM2 == 2) {
      MOTOR1R(softA4, 1);
      MOTOR2L(softA4, 1);
    }

    // อัปเดตสถานะล่าสุด
    lastDirM1 = nextM1;
    lastDirM2 = nextM2;
  }
}
// ========================================================
// 🌡️ ฟังก์ชันชดเชยความเพี้ยนแบบอัตราส่วน (Dynamic Thermal Drift)
// ========================================================
int compensateThermalDrift(long rawAmp, int rawTemp, int AMP_HOT) {
  // 1. ใส่ค่าสอบเทียบ (Calibration Data) ที่ได้จากการรันเทสที่ 20A
  const int TEMP_COLD = 600;
  // const int AMP_COLD = 100; // 💡 ถอดออกเพื่อยุบสมการ
  const int TEMP_HOT = 400;

  // 2. ถ้าเครื่องยังเย็นอยู่ -> ไม่ต้องชดเชย
  if (rawTemp >= TEMP_COLD)
    return (int)rawAmp;

  // 3. ป้องกันค่าอุณหภูมิทะลุขอบเขต
  if (rawTemp < TEMP_HOT)
    rawTemp = TEMP_HOT;

  long deltaTemp = TEMP_COLD - rawTemp;

  // 4. 🚀 FAST MATH OPTIMIZATION: ยุบสมการลดการหาร (Division)
  // สมการเดิม:
  // maxDrift = ((AMP_HOT - 100) * 1000) / 100  --> ยุบเป็น (AMP_HOT - 100) * 10
  // currentDrift = (deltaTemp * maxDrift) / 200 --> (deltaTemp * (AMP_HOT -
  // 100) * 10) / 200 ยุบรวมขั้นสุดท้าย (10/200): (deltaTemp * (AMP_HOT - 100)) / 20
  long currentDriftPercent = (deltaTemp * (AMP_HOT - 100)) / 50;

  // 5. สร้างตัวคูณชดเชย (1000 = 100%)
  long driftMultiplier = 1000 + currentDriftPercent;

  // 6. คำนวณกลับเป็นกระแสจริง
  return (rawAmp * 1000) / driftMultiplier;
}

void MOTOR(int rawAmp1, int rawAmp2, int VCC_last) {
  bool runM1 = false;
  bool runM2 = false;
  int currentDirM1 = 0;
  int currentDirM2 = 0;
  // 🚨 LAYER 1: FAST-TRIP (เช็คกระชากแรง และปรินต์ค่าออกมาดู)

  // ⚡ OPTIMIZATION: ใช้สูตรคูณแทน map (เร็วกว่ามาก ลดเวลาคำนวณจาก 100us -> 20us)
  // Slope M2 = (815-10)/5 = 161 | Slope M1 = (550-50)/5 = 100
  // สูตร: (Input - InMin) * Slope + OutMin
  long diffVCC = (VCC_MAX - 7);
  //  int Amp2_Limit = (diffVCC * 151) + 10; //  635
  //  int Amp1_Limit = (diffVCC * 125) + 50; // 550
  //  int Amp1_Limit = FAST_MAP(VCC_last , diffVCC, VCC_MAX , 550, 900); //500,
  //  900); //
  // int Amp2_Limit = FAST_MAP(VCC_last , diffVCC, VCC_MAX , 350, 635); // 300,
  // 635); //

  int safe_VCC = constrain(VCC_last, diffVCC, VCC_MAX);             // 🛡️ ป้องกันแรงดันตกจนคำนวณค่า Limit ต่ำเกินไป
  int Amp1_Limit = FAST_MAP(safe_VCC, diffVCC, VCC_MAX, 370, 550);  // ปรับลดลงตาม Gain ฮาร์ดแวร์ที่เปลี่ยนไป (24k -> 10k)
  int Amp2_Limit = FAST_MAP(safe_VCC, diffVCC, VCC_MAX, 370, 550);  // ปรับลดลงตาม Gain ฮาร์ดแวร์ที่เปลี่ยนไป
                                                                    // ========================================================

  // ========================================================
  // 🚨 LAYER 0: LOW BATTERY CUTOFF (UVLO) - ป้องกันแบตเตอรี่พัง
  // ========================================================
  static unsigned long lowBatteryStartTime = 0;
  if (VCC_MAX > 10) {  // ให้แน่ใจว่าอ่านค่า VCC_MAX ได้แล้วตอนเปิดเครื่อง
    int cutoff_voltage = (VCC_MAX * BATTERY_CUTOFF_PERCENT) / 100;

    if (VCC_last < cutoff_voltage) {
      if (lowBatteryStartTime == 0)
        lowBatteryStartTime = sysMillis;  // เริ่มจับเวลา

      // ถ้าร่วงต่อเนื่องเกิน 1000ms (1 วินาที) ค่อยตัด เพื่อป้องกันไฟตกชั่วขณะตอนมอเตอร์กระชาก
      // (Voltage Sag)
      if (sysMillis - lowBatteryStartTime > 5000) {
        _triggerEmergencyCutoff(1000UL, rawAmp1, rawAmp2, Amp1_Limit, Amp2_Limit, "Low Battery");
        lowBatteryStartTime = 0;
        return;
      }
    } else {
      lowBatteryStartTime = 0;  // ถ้ายกตัวกลับมาสูงกว่าลิมิตได้ ให้รีเซ็ตเวลา
    }
  }
  // static unsigned long lastPrintTime = 0;
  // if (sysMillis - lastPrintTime >= 100) {  // ปริ้นออกมาดูแค่ทุกๆ 100 มิลลิวินาที
  //   lastPrintTime = sysMillis;
  //   Serial.print("M1_RAW:  ");
  //   Serial.print(rawAmp1);
  //   Serial.print("  M2_RAW:  ");
  //   Serial.println(rawAmp2);
  // }

  // ย้าย SMA ขึ้นมาคำนวณก่อน เพื่อใช้ค่าที่เรียบ (Smooth) ไปเช็ค Fast-Trip
  int amp1 = analogSmoothSMA(rawAmp1, bufferM1, indexM1, sumM1, NUM_SAMPLES);
  int amp2 = analogSmoothSMA(rawAmp2, bufferM2, indexM2, sumM2, NUM_SAMPLES);

  // ========================================================
  // ⚡ LAYER 1: FAST-TRIP (3 Tiers of Protection)
  // ========================================================
  // อ่านค่า PWM ปัจจุบันจาก Hardware Register โดยตรง (แม่นยำ 100% ไม่อิงตัวแปร)
  int hwPwm1 = max(OCR0A, OCR0B);
  int hwPwm2 = max(OCR1A, OCR1B);

  // Tier 1: ตัดแบบ Raw สดๆ เพดานสูง (ทำงานเฉพาะตอน PWM > 240)
  if ((hwPwm1 > 240 && rawAmp1 > 600) || (hwPwm2 > 240 && rawAmp2 > 600)) {
    _triggerEmergencyCutoff(2000UL, rawAmp1, rawAmp2, Amp1_Limit, Amp2_Limit, "Fast Trip (Tier1: RAW)");
    return;
  }

  // Tier 2: ตัดแบบเฉลี่ย 3 ครั้ง เพดานต่ำ (ทำงานเฉพาะช่วง PWM <= 240)
  // ใช้ค่าเริ่มต้น 200 เป็นจุดกระตุ้นให้เริ่มเช็คซ้ำ (เพื่อไม่ให้เสียเวลาถ้ากระแสตลอดช่วงยังต่ำอยู่)
  if ((hwPwm1 <= 240 && rawAmp1 > 200) || (hwPwm2 <= 240 && rawAmp2 > 200)) {
    long sum1 = rawAmp1;
    long sum2 = rawAmp2;
    
    // อ่านเพิ่มอีก 2 ครั้ง (หน่วงครั้งละ 80us ให้ ADC อัปเดตค่า)
    for (int i = 0; i < 2; i++) {
      delayMicroseconds(80);
      sum1 += fastReadADC(0);
      sum2 += fastReadADC(1);
    }
    
    int avg1 = sum1 / 3;
    int avg2 = sum2 / 3;

    // ถ้ายอดเฉลี่ย 3 ครั้งเกินเพดานที่ตั้งไว้ แปลว่าช็อตจริง ไม่ใช่ Spike!
    if ((hwPwm1 <= 240 && avg1 > 400) || (hwPwm2 <= 240 && avg2 > 500)) {
      _triggerEmergencyCutoff(2000UL, avg1, avg2, Amp1_Limit, Amp2_Limit, "Fast Trip (Tier2: AVG3)");
      return;
    }
  }
  // int Aemp_Temp1 = compensateThermalDrift(amp1, motorTemp1, 600);
  // int Aemp_Temp2 = compensateThermalDrift(amp2, motorTemp2, 380);
  // ========================================================
  // 🌊 LAYER 2: SIGNAL PROCESSING & ACTIVE LIMIT
  // ========================================================
  // static unsigned long lastLogTime = 0;
  // if (sysMillis - lastLogTime >= 100) {  // หน่วงเวลาพิมพ์ออกจอ 100ms เพื่อประหยัด
  //                                        // CPU
  //   lastLogTime = sysMillis;

  //   Serial.print(" (SMA:");
  //   Serial.print(amp1);
  //   Serial.print(") ");
  //   Serial.print(" (SMA:");
  //   Serial.print(amp2);
  //   Serial.println(") ");
  // }
  // ถ้ากระแสต่อเนื่องเริ่มสูงเกิน (rawAmp2 = 415 || rawAmp1 = 630) = 33A ถึงตัดทันที
  // (mux2_Data[4] < 200 || mux2_Data[5] < 200 || amp1 > 700 || amp2 > 500)
  if (amp1 > Amp1_Limit || amp2 > Amp2_Limit) {
    // 🚀 REFACTOR: เรียกใช้ฟังก์ชันฉุกเฉินกลาง
    // _triggerEmergencyCutoff(3000UL, amp1, amp2, Amp1_Limit, Amp2_Limit,"Active Limit");
    // Serial.print(" (SMA:");
    // Serial.print(Amp1_Limit);
    // Serial.print(") ");
    // Serial.print(" (SMA:");
    // Serial.print(Amp2_Limit);
    // Serial.println(") ");
    return;
  }
  // 🌟 คำนวณสถานะการจำกัดไฟ
  static float currentMaxPwm = 255;  // ใช้ float เพื่อความนุ่มนวลในการคำนวณ
  bool isLimiting = (sysMillis < limitReleaseTime);

  if (isLimiting) {
    // ถ้ายังติด Limit ให้กดเพดานไว้ที่ค่าปลอดภัย
    currentMaxPwm = SAFE_HOLD_PWM;
  } else {
    // ถ้าพ้นช่วง Limit แล้ว ให้ค่อยๆ เพิ่มเพดานขึ้นไปจนถึง 255
    if (currentMaxPwm < 255) {
      // 🌟 ปรับความเร็วในการ "คืนพลัง" ตรงนี้
      // ถ้าบวก 0.5 และ Loop รันเร็ว รถจะฟื้นตัวในเวลาประมาณ 1-2 วินาที
      currentMaxPwm += 1;

      if (currentMaxPwm > 255)
        currentMaxPwm = 255;
    }
  }

  // ส่งค่าที่คำนวณได้ไปใช้งาน
  MAX_PWM_OUT = (int)currentMaxPwm;

  // 🛡️ ปรับค่าเร่งความเร็ว (Soft Start) ไม่ให้กระโดดข้ามเพดาน
  if (pwmMotor1 > MAX_PWM_OUT)
    pwmMotor1 = MAX_PWM_OUT;
  if (pwmMotor2 > MAX_PWM_OUT)
    pwmMotor2 = MAX_PWM_OUT;

  // ========================================================
  // 3. วิเคราะห์ทิศทาง (เหมือนเดิมของคุณ)
  // ========================================================
  // Convention: 0=Stop, 1=Reverse(R), 2=Forward(L)

  // 🎯 ค่า MUX ถูกอัปเดตอัตโนมัติเบื้องหลังโดย ADC_vect ISR แล้ว
  // 🛡️ ครอบด้วย sysMillis (Software Debounce 50ms) ป้องกันสัญญาณรบกวนสวิตช์
  static int md2_0 = 0, md2_1 = 0, md1_2 = 0, md1_3 = 0;
  static unsigned long lastSwitchRead = 0;

  if (sysMillis - lastSwitchRead >= 500) {
    lastSwitchRead = sysMillis;
    // ป้องกัน 16-bit Tearing ด้วยการอ่านค่ารวดเดียวภายใต้ cli()
    cli();
    md2_0 = mux2_Data[0];
    md2_1 = mux2_Data[1];
    md1_2 = mux1_Data[2];
    md1_3 = mux1_Data[3];
    sei();
  }

  if (md2_0 > 900)
    currentDirM1 = 2;  // M1 Forward (L)
  else if (md2_1 > 900)
    currentDirM1 = 1;  // M1 Reverse (R)
  else
    currentDirM1 = 0;

  if (md1_2 > 900)
    currentDirM2 = 2;  // M2 Forward (L)
  else if (md1_3 > 900)
    currentDirM2 = 1;  // M2 Reverse (R)
  else
    currentDirM2 = 0;

  // --- 🛡️ IMPROVEMENT: เพิ่ม Direction Guard สำหรับโหมดสวิตช์ ---
  // ป้องกันการสลับทิศทางกะทันหัน ซึ่งอาจทำให้ MOSFET เสียหาย
  bool m1MustStop =
    (lastDirM1 != 0 && currentDirM1 != 0 && lastDirM1 != currentDirM1);
  bool m2MustStop =
    (lastDirM2 != 0 && currentDirM2 != 0 && lastDirM2 != currentDirM2);

  if (m1MustStop || m2MustStop) {
    // Serial.println(">> DIRECTION GUARD (Switch): Engaging SmartStop before
    // reversing...");
    Dual_SmartStop(true, true);  // สั่งเบรกทั้งคู่เพื่อความปลอดภัย
    lastDirM1 = 0;               // รีเซ็ตสถานะเพื่อให้เริ่มใหม่ได้ในรอบถัดไป
    lastDirM2 = 0;
    return;  // จบการทำงานรอบนี้ทันที
  }
  // ========================================================
  // 3.5. PYTHON HIL TESTER OVERRIDE
  // ========================================================
  if (telemetryMode) {
    // Override M1
    if (overrideM1 > 0) {
      rcCommand1 = overrideM1;
      rcCommand3 = 0;
    } else if (overrideM1 < 0) {
      rcCommand3 = -overrideM1;
      rcCommand1 = 0;
    } else {
      rcCommand1 = 0;
      rcCommand3 = 0;
    }

    // Override M2
    if (overrideM2 > 0) {
      rcCommand2 = overrideM2;
      rcCommand4 = 0;
    } else if (overrideM2 < 0) {
      rcCommand4 = -overrideM2;
      rcCommand2 = 0;
    } else {
      rcCommand2 = 0;
      rcCommand4 = 0;
    }

    // บังคับเคลียร์คำสั่งสวิตช์ เพื่อให้ระบบไปใช้ rcCommand แทน
    currentDirM1 = 0;
    currentDirM2 = 0;
  }

  // ========================================================
  // 4. การตัดสินใจขับเคลื่อน (EXECUTION)
  // ========================================================
  if (currentDirM1 != 0 || currentDirM2 != 0) {
    runM1 = true;
    runM2 = true;

    // 🌟 เปิด Step-up เฉพาะตอนที่ "ไม่ได้โดนจำกัดไฟ" เท่านั้น
    if (!isLimiting) {
      TCCR2A |= _BV(COM2B1);
      OCR2B = pwmBoostStepUp;
    } else {
      OCR2B = 0;
    }

    MOTER_SWITCH(md2_0, md2_1, md1_2, md1_3);
    lastDirM1 = currentDirM1;
    lastDirM2 = currentDirM2;
  } else if (rcCommand1 > 10 || rcCommand2 > 10 || rcCommand3 > 10 || rcCommand4 > 10) {
    runM1 = true;
    runM2 = true;
    if (!isLimiting) {
      TCCR2A |= _BV(COM2B1);
      OCR2B = pwmBoostStepUp;
    } else {
      OCR2B = 0;
    }
    MOTOR_PWM(rcCommand1, rcCommand2, rcCommand3, rcCommand4);
  } else {
    OCR2B = 0;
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
