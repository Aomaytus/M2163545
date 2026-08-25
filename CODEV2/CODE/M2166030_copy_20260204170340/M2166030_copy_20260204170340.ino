const int MAX_VIGBT = 65;     // ค่าสูงสุดของแรงดัน Step-up (ค่า Map)
const int MAX_PWM = 50;       // ค่า PWM สูงสุดที่ยอมให้วงจร Step-up ทำงาน
const int MAX_ADC = 344;      // ค่า ADC สูงสุดสำหรับการคำนวณ (Calibration)
int voltageBoostTarget = 0;   // (เดิม VSET_IGBTC) แรงดันเป้าหมายที่ต้องการให้ Step-up ผลิต
int PIN_BOOST_FEEDBACK = A7;  // (เดิม VIGBT_READ) ขาอ่านแรงดันย้อนกลับจาก Step-up
int voltageBoostActual = 0;   // (เดิม VIGBT) แรงดันจริงที่อ่านได้จาก Step-up (ผ่านการ Map แล้ว)
int VCC = 0;                  // แรงดันแบตเตอรี่ปัจจุบัน
int VCC_MAX = 0;              // แรงดันแบตเตอรี่สูงสุดที่ตรวจพบ (ใช้เป็นค่าอ้างอิง)
uint8_t pwmBoostStepUp = 0;   // (เดิม PWM_FLAST) ค่า PWM ปัจจุบันที่จ่ายให้วงจร Step-up
////////////
const int Fan = 1;    // ขาควบคุมพัดลมระบายความร้อน
const int ERROR = 2;  // ขาไฟ LED แสดงสถานะ Error
// ==========================================
//  PIN DEFINITIONS & MAPPING
// ==========================================
// 🕒 GLOBAL TIME MANAGEMENT
// ==========================================
unsigned long sysMillis = 0;  // ตัวแปรเก็บเวลาของระบบ อัปเดตครั้งเดียวต่อลูปเพื่อความรวดเร็ว

int time_pl = 1;
// --- MOTOR 1 (Driver ตัวที่ 1) ---
const int PIN_M2_PWM_R = 9;   // (AI) PWM ขวา (Timer1) -> ควบคุมด้วย OCR1A
const int PIN_M2_PWM_L = 10;  // (BI) PWM ซ้าย (Timer1) -> ควบคุมด้วย OCR1B
const int PIN_M2_EN_R = 8;    // (CI) Enable ขวา (Digital PORTB, Bit 0)
const int PIN_M2_EN_L = 11;   // (DI) Enable ซ้าย (Digital PORTB, Bit 3)

// --- MOTOR 2 (Driver ตัวที่ 2) ---
const int PIN_M1_PWM_L = 5;  // (EI) PWM ซ้าย (Timer0) -> ควบคุมด้วย OCR0B
const int PIN_M1_PWM_R = 6;  // (FI) PWM ขวา (Timer0) -> ควบคุมด้วย OCR0A
const int PIN_M1_EN_R = 4;   // (GI) Enable ขวา (Digital PORTD, Bit 4)
const int PIN_M1_EN_L = 7;   // (HI) Enable ซ้าย (Digital PORTD, Bit 7)

int rcSmoothStateA = 0;  // (เดิม avgA) ตัวแปรเก็บค่าเฉลี่ยสำหรับการ Smooth ช่อง A
int rcSmoothStateB = 0;  // (เดิม avgB) ตัวแปรเก็บค่าเฉลี่ยสำหรับการ Smooth ช่อง B
int rcSmoothStateC = 0;  // (เดิม avgC) ตัวแปรเก็บค่าเฉลี่ยสำหรับการ Smooth ช่อง C
int rcSmoothStateD = 0;  // (เดิม avgD) ตัวแปรเก็บค่าเฉลี่ยสำหรับการ Smooth ช่อง D
// ตัวแปลเก็บค่าการเลี้ยวแบบเร็ว ลดข้างเดียว
int flast_TC = 0;
int flast_TD = 0;
// ตัวแปรรับผลลัพธ์คำสั่งควบคุม (RC Command)
int rcCommand1 = 0, rcCommand2 = 0, rcCommand3 = 0, rcCommand4 = 0;  // (เดิม Av1-Av4)

int motorTemp1 = 0;  // (เดิม Temp1) อุณหภูมิมอเตอร์ 1
int motorTemp2 = 0;  // (เดิม Temp2) อุณหภูมิมอเตอร์ 2

// 🛡️ Watchdog Timer (WDT): ระบบรักษาความปลอดภัยระดับ Hardware
// หากบอร์ดค้าง ช็อต หรือลูปค้างเกิน 2 วินาที ฮาร์ดแวร์จะบังคับรีเซ็ตบอร์ดใหม่ทันที
#include <avr/wdt.h>

#define IR2103_MAX_DUTY 255
float pwm_defalue = IR2103_MAX_DUTY;  //defalue 250

const int NUM_SAMPLES = 30;              // จำนวนตัวอย่างสำหรับหาค่าเฉลี่ยกระแส (SMA) 30 ตอนเทส ทำงานได้ดี มีกระตุก 1 ครั้ง
int Mode = 0;                            // โหมดการทำงาน (อ่านจาก Switch)
int sw4 = 0, sw5 = 0, sw6 = 0, sw7 = 0;  // สถานะสวิตช์แยกช่อง
// --- ตัวแปรสำหรับ Motor 1 ---
int bufferM1[NUM_SAMPLES];  // กล่องเก็บข้อมูล 30 ช่อง
int indexM1 = 0;            // ตัวชี้ตำแหน่งช่องปัจจุบัน
long sumM1 = 0;             // ผลรวมปัจจุบัน

// --- ตัวแปรสำหรับ Motor 2 ---
int bufferM2[NUM_SAMPLES];
int indexM2 = 0;
long sumM2 = 0;

void MOTOR2R(int a, int b);
void MOTOR2L(int a, int b);
void MOTOR1R(int a, int b);
void MOTOR1L(int a, int b);
void MOTOR1_STOP();
void MOTOR2_STOP();
void AverMode(int A, int B, int C, int D);
void ProcessPwmInput();  // Replaces ReadPwmDirect
void setup_RC_PWM_Interrupts();
void Fan_Status(int a, int b);
int analogSmooth(int pin, int &lastValue, int weight = 10);
int analogSmoothSMA(int pin, int *bufferArray, int &index, long &sum, int samples);
int fastReadADC(uint8_t pin);
static int readMuxDirect(int channel, int mux_pin_adc);
int readMux2_Channel2_Direct();
const int PIN_CURRENT_M1 = A0;  // (เดิม Aemp1) ขาอ่านกระแสมอเตอร์ 1
const int PIN_CURRENT_M2 = A1;  // (เดิม Aemp2) ขาอ่านกระแสมอเตอร์ 2
// --- กำหนดขาควบคุม (Control Pins) ---
const int PIN_S0 = A2;  // ขาเลือก Mux S0 (PC2)
const int PIN_S1 = 12;  // ขาเลือก Mux S1 (PB4)
const int PIN_S2 = 13;  // ขาเลือก Mux S2 (PB5)
int PWM_START = 0;      // สถานะเริ่มต้น PWM (1=Start, 0=Stop)
// --- กำหนดขาอ่านสัญญาณ (Analog Pins) ---
const int PIN_MUX1_Z = A3;  // ขาอ่านสัญญาณจาก Mux ตัวที่ 1 (PC3)
const int PIN_MUX2_Z = A6;  // ขาอ่านสัญญาณจาก Mux ตัวที่ 2 (ADC6)

// ตัวแปรเก็บค่า (Array)
volatile int mux1_Data[8];  // (เดิม mux1_Values) เก็บค่าจาก Mux 1 (8 ช่อง)
volatile int mux2_Data[8];  // (เดิม mux2_Values) เก็บค่าจาก Mux 2 (8 ช่อง)
/////////////////////////////////////
uint8_t pwmMotor1 = 0;  // (เดิม COUT_MOTOR1) ค่า PWM สุทธิของมอเตอร์ 1
uint8_t pwmMotor2 = 0;  // (เดิม COUT_MOTOR2) ค่า PWM สุทธิของมอเตอร์ 2

// 🟢 CONFIG: เปิด-ปิดโหมดจำลองสถานการณ์ (Uncomment บรรทัดนี้เพื่อเปิดโหมดเทส)
// #define ENABLE_SIMULATION

// 📡 Python HIL Tester Variables
bool telemetryMode = false;
int overrideM1 = 0;  // 0 = No override, 1 to 255 = FWD, -1 to -255 = REV
int overrideM2 = 0;
#ifdef ENABLE_SIMULATION
unsigned long tripSimStart = 0;  // ⏱️ ตัวแปรจับเวลาเริ่ม Trip (เฉพาะโหมดเทส)
#endif

#include "SoftDelay.h"
#include "motor.h"
#include "READ_PWM.h"
#include "Mux4051.h"

#include "IGBTC.h"
#include "debug.h"
#include "i2c.h"
#include "led.h"
#include "ADC.h"
#include "abus.h"
#define cbi(sfr, bit) (_SFR_BYTE(sfr) &= ~_BV(bit))
#define sbi(sfr, bit) (_SFR_BYTE(sfr) |= _BV(bit))
void setup() {
  Serial.begin(115200);  // 🔇 ปิดการพิมพ์ทั้งหมดตามที่ผู้ใช้ร้องขอ

  // 🛡️ ตั้งค่า Analog Reference เป็น VCC (Default 5V)
  // จำเป็นมาก! เพราะถ้าไม่มี analogRead ปกติ fastReadADC จะไม่มีค่าอ้างอิงและอ่านค่าผิดเพี้ยน
  analogReference(DEFAULT);
  analogRead(A0);  // อ่านทิ้ง 1 ครั้งเพื่อให้ Register ถูกตั้งค่าทันที
  analogRead(A1);
  // fan  / ERROR/
  pinMode(Fan, OUTPUT);
  pinMode(ERROR, OUTPUT);
  // --- 1. กำหนดขา Mux ---
  pinMode(PIN_S0, OUTPUT);
  pinMode(PIN_S1, OUTPUT);
  pinMode(PIN_S2, OUTPUT);

  // --- 2. กำหนดขา Motor (ลบตัวซ้ำให้แล้วครับ) ---
  // Motor 1 (Driver E/F)
  pinMode(PIN_M1_PWM_L, OUTPUT);
  pinMode(PIN_M1_PWM_R, OUTPUT);
  pinMode(PIN_M1_EN_R, OUTPUT);
  pinMode(PIN_M1_EN_L, OUTPUT);
  digitalWrite(PIN_M1_PWM_L, LOW);
  digitalWrite(PIN_M1_PWM_R, LOW);
  digitalWrite(PIN_M1_EN_R, LOW);
  digitalWrite(PIN_M1_EN_L, LOW);

  // Motor 2 (Driver A/B)
  pinMode(PIN_M2_PWM_R, OUTPUT);
  pinMode(PIN_M2_PWM_L, OUTPUT);
  pinMode(PIN_M2_EN_R, OUTPUT);
  pinMode(PIN_M2_EN_L, OUTPUT);
  digitalWrite(PIN_M2_PWM_R, LOW);
  digitalWrite(PIN_M2_PWM_L, LOW);
  digitalWrite(PIN_M2_EN_R, LOW);
  digitalWrite(PIN_M2_EN_L, LOW);
  
  delay(2000); // ต้องใช้ 8000 เพราะ Timer0 เร็วขึ้น 8 เท่า (8000/8 = หน่วงจริง 1 วินาที)
  // หากเกิดการช็อตแล้วกลับมาทำงาน มันจะต้องรอ 1 วินาทีตรงนี้เพื่อเป็นการยืนยันว่าบอร์ดรีเซ็ตตัวเอง

  // ==========================================================
  // ==========================================================
  // 3. ตั้งค่า TIMER 0 (ขา 5, 6 - มอเตอร์ 1) -> เพิ่มความเร็วเป็น ~7.8 kHz
  // ==========================================================
  TCCR0A = 0;
  TCCR0B = 0;
  TCCR0A = _BV(COM0A1) | _BV(COM0B1) | _BV(WGM01) | _BV(WGM00);  // Fast PWM 8-bit

  // เปลี่ยนจาก หาร 64 (_BV(CS01) | _BV(CS00)) -> เป็น หาร 8 (_BV(CS01))
  // คำนวณ: 16MHz / (8 * 256) = 7,812.5 Hz (7.8 kHz)
  TCCR0B = _BV(CS01);

  // ==========================================================
  // 4. ตั้งค่า TIMER 1 (ขา 9, 10 - มอเตอร์ 2) -> เพิ่มความเร็วเป็น ~7.8 kHz
  // ==========================================================
  TCCR1A = 0;
  TCCR1B = 0;
  TCCR1A = _BV(COM1A1) | _BV(COM1B1) | _BV(WGM10);  // Fast PWM 8-bit

  // เปลี่ยนจาก หาร 64 (_BV(WGM12) | _BV(CS11) | _BV(CS10)) -> เป็น หาร 8 (_BV(WGM12) | _BV(CS11))
  // คำนวณ: 16MHz / (8 * 256) = 7,812.5 Hz (7.8 kHz)
  TCCR1B = _BV(WGM12) | _BV(CS11);

  // ==========================================================
  // 5. ตั้งค่า TIMER 2 (ขา 3 Step-up) -> 62.5 kHz (คงเดิมตามวงจรเดิมของคุณ)
  // ==========================================================

  pinMode(3, OUTPUT);
  TCCR2A = 0;
  TCCR2B = 0;
  TCCR2A = _BV(COM2B1) | _BV(WGM21) | _BV(WGM20);
  TCCR2B = _BV(CS20);  // Prescaler 1
  OCR2B = 0;           // เริ่มต้นปิด PWM
  sbi(ADCSRA, ADPS2);  // bit 2 = 1
  cbi(ADCSRA, ADPS1);  // bit 1 = 0
  cbi(ADCSRA, ADPS0);  // bit 0 = 0

  // เร่ง ADC เป็น Prescaler 16 (ADPS2=1, ADPS1=0, ADPS0=0)
  ADCSRA &= ~((1 << ADPS1) | (1 << ADPS0));
  ADCSRA |= (1 << ADPS2);

  // === เปิดใช้งาน ADC Interrupt (Free-Running State Machine) ===
  ADMUX = (ADMUX & 0xF0) | 0;  // เล็งไปที่ A0 (เริ่มต้น State 0)
  ADCSRA |= (1 << ADIE);       // Enable ADC Interrupt
  ADCSRA |= (1 << ADSC);       // Start First Conversion!

  // ==========================================================
  // 6. ตั้งค่า RC PWM Interrupts (Non-blocking)
  // ==========================================================
  setup_RC_PWM_Interrupts();
  // Serial.println("---                                        System Started (7.8kHz Balanced Mode) ---");

  MOTOR1_STOP();
  MOTOR2_STOP();
  PORTD &= ~_BV(PD1);  // digitalWrite(Fan, 0); ปิดพัดลมด้วย Direct Port เร็วกว่า 60 เท่า
pwmMotor1 = 0;
          pwmMotor2 = 0;
          rcCommand1 = 0;
          rcCommand2 = 0;
          rcCommand3 = 0;
          rcCommand4 = 0;
  // 🛡️ เริ่มต้นระบบ Watchdog Timer (ตั้งเวลาตัดจบที่ 2 วินาที)
  // หากลูปหลักไม่เรียก wdt_reset() ภายใน 2 วินาที บอร์ดจะถูกฮาร์ดแวร์รีเซ็ตทันที
  wdt_enable(WDTO_2S);
}



extern volatile bool is_hardware_fault; // ดึงมาจาก ADC.h

void loop() {
  // 🕒 อัปเดตเวลาส่วนกลางรอบเดียว เพื่อลดภาระการเรียก millis() ซ้ำซ้อน
  // หาร 8 เพื่อชดเชยเวลาที่เดินเร็วขึ้นจากการปรับ Prescaler ของ Timer 0
  sysMillis = millis() / 8;
  // sysMillis = millis() ;

  // 🚨 ตรวจสอบสถานะช็อตฉุกเฉิน (Auto-Recovery / Hiccup Mode) 🚨
  // ถ้าโดน ISR สั่งตัดมา ตัวแปรนี้จะเป็น true เราจะแช่แข็งระบบไว้ชั่วคราว
  static unsigned long faultStartTime = 0;
  if (is_hardware_fault) {
      if (faultStartTime == 0) {
          faultStartTime = sysMillis; // บันทึกเวลาเริ่มต้นที่เกิดการช็อต
          // Serial.println("DEBUG: loop() -> is_hardware_fault detected (PWM Cut by ISR)");
      }
      
      // กระพริบไฟ ERROR รัวๆ เพื่อเตือนผู้ใช้ 
      
      // หยุดพัก 2 วินาที (sysMillis ตอนนี้คือมิลลิวินาทีของจริงแล้ว 1 วิ = 1000, 2 วิ = 2000)
      if (sysMillis - faultStartTime > 2000) { 
          is_hardware_fault = false; // เคลียร์สถานะ ลองเริ่มใหม่!
          faultStartTime = 0;
          digitalWrite(ERROR, HIGH); // ดับไฟ ERROR
          
          // 🔥 สำคัญ: ดึงตัวแปรควบคุมความเร็วกลับเป็น 0 
          // เพื่อบังคับให้ฟังก์ชัน MOTOR() เริ่มต้นใหม่จาก 0 และเข้าสู่โหมด Soft Start (ค่อยๆ ไต่ระดับ)
          // Serial.println("DEBUG: loop() -> Auto-Recovery PWM Reset");
          pwmMotor1 = 0;
          pwmMotor2 = 0;
          rcCommand1 = 0;
          rcCommand2 = 0;
          rcCommand3 = 0;
          rcCommand4 = 0;
      } else {
          wdt_reset(); // เตะ Watchdog ไม่ให้รีเซ็ตตัวเอง 
          return; // 🛑 เด้งออกจาก loop() ทันที! รอจนกว่าจะครบ 2 วินาที
      }
  }

  // ⚡ NORMAL MODE: อ่านค่าจริงจาก Sensor
  int currentM1 = fastReadADC(0);  // อ่านกระแสมอเตอร์ 1 (A0)
  int currentM2 = fastReadADC(1);  // อ่านกระแสมอเตอร์ 2 (A1)



  MOTOR(currentM1, currentM2, VCC);
  int voltageFeedback = fastReadADC(PIN_BOOST_FEEDBACK);
  PWMIGBTC(voltageFeedback);

  static bool isVCCSet = false;

  // 1. อ่านค่าทั้งหมดเก็บลง Array ก่อน
  static unsigned long lastI2CCheck = 0;
  if (sysMillis - lastI2CCheck >= 5) {
    lastI2CCheck = sysMillis;
  }

  static unsigned long ModeCheck = 0;
  if (sysMillis - ModeCheck >= 100) {
    ModeCheck = sysMillis;
    readAllMuxChannels();  // Read_I2C();  // ตรวจสอบข้อมูลจาก ESP32
    ProcessAnalogSwitches();
    if (sw4 == 1) {  // sw4 (ช่องที่ 1) เป็น 1
      abus();
    } else {  // sw4 เป็น 0
      ProcessPwmInput();
    }
    // printOneLineStatus();
    // Mode =0;
    Fan_Status(currentM1, currentM2);
  }

  if (!isVCCSet && VCC > 1) {
    // ทำงานเฉพาะครั้งแรกครั้งเดียว
    VCC_MAX = VCC;

    // Serial.print(F("Nominal VCC Detected: "));
    // Serial.println(VCC_MAX);

    isVCCSet = true;  // ล็อคไว้ไม่ให้กลับมาทำอีก
  }
  // 🛡️ เตะสุนัขเฝ้าบ้าน (Reset Watchdog Timer)
  // ยืนยันว่าโปรแกรมยังทำงานปกติ ไม่ได้ค้างจากไฟกระชากหรือบั๊ก
  wdt_reset();
}
