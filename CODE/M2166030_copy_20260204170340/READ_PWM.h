// PWM reading / mapping limits
const int max_ppw = 2000;
const int min_ppw = 1100;
const int max_start_ppw = 1560;
const int min_start_ppw = 1500;
// swt for 8KHz
// const int max_ppw = 1890;
// const int min_ppw = 940;
// const int min_start_ppw = 1300;
// const int max_start_ppw = 1500;
// --- RC PWM capture (A4/A5) using Pin Change Interrupts ---
// กำหนดขาใช้งานบน Arduino Nano ตามวงจรของคุณ
const int CH1_PIN = A4;
const int CH2_PIN = A5;

// ตัวแปรเก็บความกว้างพัลส์ (หน่วยไมโครวินาที)
int ch1_value = 0;
int ch2_value = 0;

// ฟังก์ชันช่วยตัดสินใจทิศทาง
void ReadPwmMode( int A1, int A2) {

  int out_a1 = 0, out_a2 = 0;
  if (A1 > 900 && A1 < 2200) {
    // อ่านสัญญาณ PWM จากพินที่กำหนด
    // A1 = pulseIn(A_read, HIGH, pwmReadingDuration);

    out_a1 = map(A1, min_start_ppw, min_ppw + 50, 0, pwm_defalue);
    if (out_a1 > pwm_defalue) { out_a1 = pwm_defalue; }
    if (out_a1 < 0) { out_a1 = 0; }
    out_a2 = map(A1, max_start_ppw, max_ppw, 0, pwm_defalue);
    if (out_a2 > pwm_defalue) { out_a2 = pwm_defalue; }
    if (out_a2 < 0) { out_a2 = 0; }
  } else {
    out_a1 = 0;
    out_a2 = 0;
  }
  int out_b1 = 0, out_b2 = 0;
  if (A2 > 900 && A2 < 2200) {
    // A2 = pulseIn(B_read, HIGH, pwmReadingDuration);
    out_b1 = map(A2, min_start_ppw, min_ppw + 50, 0, pwm_defalue);
    if (out_b1 > pwm_defalue) { out_b1 = pwm_defalue; }
    if (out_b1 < 0) { out_b1 = 0; }
    out_b2 = map(A2, max_start_ppw, max_ppw, 0, pwm_defalue);
    if (out_b2 > pwm_defalue) { out_b2 = pwm_defalue; }
    if (out_b2 < 0) { out_b2 = 0; }

  } else {
    out_b1 = 0;
    out_b2 = 0;
  }
  // ปริ้นทุกค่าในบรรทัดเดียวกัน
  // Serial.print(" [ A1: ");
  // Serial.print(A1);
  // Serial.print(" | A2: ");
  // Serial.println(A2);
  // หากมีสัญญาณใดๆ ให้อนุญาตเริ่ม PWM (PWM_START=1)
  if (out_a1 > 1 || out_a2 > 1 || out_b1 > 1 || out_b2 > 1) {
    PWM_START = 1;
  } else {
    PWM_START = 0;
    // pwmMotor1 = 0; // ลบออก: ปล่อยให้ฟังก์ชัน MOTOR() ใน motor.h เป็นตัวจัดการเคลียร์ค่าเมื่อไม่มีสัญญาณเอง
    // pwmMotor2 = 0; // ป้องกันปัญหาบั๊กไปรีเซ็ตค่าของโหมดสวิตช์ทิ้ง
  }
  AverMode( out_a1, out_a2, out_b2, out_b1);
}

// อ่านค่า PWM แบบหน่วงเวลา (Polling) แล้วส่งเข้า ReadPwmMode
void ReadPwmDirect() {
  // อ่านค่าผ่าน pulseIn เฉพาะตอนเรียกใช้งาน (Mode == 2)
  ch1_value = pulseIn(CH1_PIN, LOW, 30000);
  ch2_value = pulseIn(CH2_PIN, LOW, 30000);

  int a1 = ch1_value;
  int a2 = ch2_value;

  // ถ้าไม่มีสัญญาณ ให้ส่งค่า 0 เพื่อหยุด
  if (a1 < 900) a1 = 0;
  if (a2 < 900) a2 = 0;
  ReadPwmMode(a1, a2);
}
