// =================================================================
// 🚀 RC PWM Reading via Pin Change Interrupts (PCINT)
// This method is non-blocking and significantly faster than pulseIn().
// It reads the duration of the LOW pulse, matching the previous logic.
// =================================================================

const int max_ppw = 2020;
const int min_ppw = 1020;
const int max_start_ppw = 1560;
const int min_start_ppw = 1500;

// --- Pin Definitions ---
const int CH1_PIN = A4;
const int CH2_PIN = A5;

// --- Volatile variables shared with ISR ---
// These variables are updated by the interrupt and read by the main loop.
volatile int ch1_pulse_width = 0;
volatile int ch2_pulse_width = 0;
volatile unsigned long ch1_start_time = 0;
volatile unsigned long ch2_start_time = 0;
volatile unsigned long last_ch1_update = 0;
volatile unsigned long last_ch2_update = 0;
volatile uint8_t last_PINC = 0xFF;  // ตัวแปรเก็บสถานะล่าสุดของพอร์ต

// --- Interrupt Service Routine for PCINT1 (Handles A0-A5) ---
ISR(PCINT1_vect) {
  uint8_t current_PINC = PINC;
  uint8_t changed_pins = current_PINC ^ last_PINC;  // เช็คว่ามีขาไหนเปลี่ยนบ้าง
  unsigned long now = micros();

  // --- Channel 1 (A4 / PC4) ---
  if (changed_pins & _BV(PC4)) {
    //  กลับมาจับเวลาพัลส์ช่วง LOW (Falling Edge) เพราะพัลส์คอนโทรลซ่อนอยู่ที่นี่
    if (!(current_PINC & _BV(PC4))) {  // Pin is now LOW (เริ่มจับเวลา)
      ch1_start_time = now;
    } else {  // Pin is now HIGH (หยุดจับเวลา)
      if (ch1_start_time != 0) {
        ch1_pulse_width = now - ch1_start_time;
        last_ch1_update = now;
        ch1_start_time = 0;  // Reset for next pulse
      }
    }
  }

  // --- Channel 2 (A5 / PC5) ---
  if (changed_pins & _BV(PC5)) {
    if (!(current_PINC & _BV(PC5))) {  // Pin is now LOW (เริ่มจับเวลา)
      ch2_start_time = now;
    } else {  // Pin is now HIGH (หยุดจับเวลา)
      if (ch2_start_time != 0) {
        ch2_pulse_width = now - ch2_start_time;
        last_ch2_update = now;
        ch2_start_time = 0;  // Reset for next pulse
      }
    }
  }

  last_PINC = current_PINC;  // บันทึกสถานะเพื่อใช้เปรียบเทียบในรอบถัดไป
}

// --- Setup function to be called in main setup() ---
void setup_RC_PWM_Interrupts() {
  pinMode(CH1_PIN, INPUT);
  pinMode(CH2_PIN, INPUT);

  last_PINC = PINC;  // กำหนดค่าเริ่มต้นของสถานะพอร์ต

  // 1. Enable Pin Change Interrupt group 1 (PCIE1) for pins A0-A5
  PCICR |= _BV(PCIE1);

  // 2. Enable interrupts specifically for A4 (PCINT12) and A5 (PCINT13)
  PCMSK1 |= _BV(PCINT12) | _BV(PCINT13);
}

// ฟังก์ชันช่วยตัดสินใจทิศทาง
void ReadPwmMode(int A1, int A2) {
  int out_a1 = 0, out_a2 = 0;
  if (A1 > 0) {  // A1 is already filtered, just check if it's valid
    out_a1 = map(A1, min_start_ppw, min_ppw + 50, 0, pwm_defalue);
    out_a1 = constrain(out_a1, 0, pwm_defalue);
    out_a2 = map(A1, max_start_ppw, max_ppw, 0, pwm_defalue);
    out_a2 = constrain(out_a2, 0, pwm_defalue);
  }
  int out_b1 = 0, out_b2 = 0;
  if (A2 > 0) {  // A2 is already filtered
    out_b1 = map(A2, min_start_ppw, min_ppw + 50, 0, pwm_defalue);
    out_b1 = constrain(out_b1, 0, pwm_defalue);
    out_b2 = map(A2, max_start_ppw, max_ppw, 0, pwm_defalue);
    out_b2 = constrain(out_b2, 0, pwm_defalue);
  }
  if (out_a1 > 5 || out_a2 > 5 || out_b1 > 5 || out_b2 > 5) {
    PWM_START = 1;
  } else {
    PWM_START = 0;
  }
  AverMode(out_a1, out_a2, out_b2, out_b1);
}

// --- Main processing function to be called in loop() when Mode == 2 ---
void ProcessPwmInput() {
  int local_ch1, local_ch2;
  unsigned long now = micros();
  unsigned long safe_last_ch1, safe_last_ch2;

  // 1. คัดลอกค่าดิบจาก ISR แบบปลอดภัยที่สุด
  noInterrupts();
  // 💡 เลื่อนบิตไปทางขวา 3 ครั้ง (>> 3) มีค่าเท่ากับการหาร 8 แต่ทำงานเร็วกว่า 50 เท่า!
  local_ch1 = ch1_pulse_width >> 3;
  local_ch2 = ch2_pulse_width >> 3;
  safe_last_ch1 = last_ch1_update;
  safe_last_ch2 = last_ch2_update;
  interrupts();

  // 2. 📝 ส่วนแสดงผล (พิมพ์ค่าดิบล้วนๆ กรอง 0 และไม่พิมพ์ข้อมูลซ้ำ)
  static int last_print_ch1 = 0;
  static int last_print_ch2 = 0;



  // 3. 🛡️ ระบบ Failsafe: ป้องกันปัญหาบั๊กเวลาติดลบ และตัดมอเตอร์เมื่อรีโมทหลุด
  // หาร 8 เพื่อให้เวลาตรงกับหน่วยไมโครวินาทีปกติ (เวลาบนโลกแห่งความเป็นจริง)
  unsigned long ch1_age = ((now >= safe_last_ch1) ? (now - safe_last_ch1) : 0) >> 3;
  unsigned long ch2_age = ((now >= safe_last_ch2) ? (now - safe_last_ch2) : 0) >> 3;

  // 🚨 Failsafe: กลับมาตัดสัญญาณเป็น 0 ทันทีเมื่อสัญญาณหายเกิน 0.2 วินาที (200000 us)
  if (ch1_age > 200000UL) local_ch1 = 0;
  if (ch2_age > 200000UL) local_ch2 = 0;
 
      // พิมพ์เฉพาะตอนที่ค่าเปลี่ยนเกิน 50us เท่านั้น เพื่อไม่ให้รกหน้าจอ
      // Serial.print(">> RAW_ISR CH1: ");
      // Serial.print(local_ch1);
      // Serial.print("\t|| RAW_ISR CH2: ");
      // Serial.println(local_ch2);

      last_print_ch1 = local_ch1;
      last_print_ch2 = local_ch2;
    
  
  // 4. ⚙️ แปลงค่าและส่งคำสั่งให้มอเตอร์ (ทำงานเงียบๆ อยู่เบื้องหลัง)
  int a1 = (local_ch1 >= 900 && local_ch1 <= 2200) ? local_ch1 : 0;
  int a2 = (local_ch2 >= 900 && local_ch2 <= 2200) ? local_ch2 : 0;

  ReadPwmMode(a1, a2); // 🚀 เปิดการทำงานส่งค่าให้มอเตอร์ขับเคลื่อนจริง!
}
