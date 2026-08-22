const int MAX_VIGBT = 65;     // ค่าสูงสุดของแรงดัน Step-up (ค่า Map)
const int MAX_PWM = 90;       // ค่า PWM สูงสุดที่ยอมให้วงจร Step-up ทำงาน
const int MAX_ADC = 511;      // ค่า ADC สูงสุดสำหรับการคำนวณ (Calibration)
int voltageBoostTarget = 0;   // (เดิม VSET_IGBTC) แรงดันเป้าหมายที่ต้องการให้ Step-up ผลิต
int PIN_BOOST_FEEDBACK = A7;  // (เดิม VIGBT_READ) ขาอ่านแรงดันย้อนกลับจาก Step-up
int voltageBoostActual = 0;   // (เดิม VIGBT) แรงดันจริงที่อ่านได้จาก Step-up (ผ่านการ Map แล้ว)
int VCC = 0;                  // แรงดันแบตเตอรี่ปัจจุบัน
int VCC_MAX = 0;              // แรงดันแบตเตอรี่สูงสุดที่ตรวจพบ (ใช้เป็นค่าอ้างอิง)
int pwmBoostStepUp = 0;       // (เดิม PWM_FLAST) ค่า PWM ปัจจุบันที่จ่ายให้วงจร Step-up
////////////
const int Fan = 1;    // ขาควบคุมพัดลมระบายความร้อน
const int ERROR = 2;  // ขาไฟ LED แสดงสถานะ Error
// ==========================================
//  PIN DEFINITIONS & MAPPING
// ==========================================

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
// #define WDT_TIMEOUT WDTO_2S  // 4 วินาที

// const float Temp_max = 80.0;  //set max
// int Auto_Delay = 100;
// int Max_Amp = 30;  //600  15
#define IR2103_MAX_DUTY 255
float pwm_defalue = IR2103_MAX_DUTY;  //defalue 250

const int NUM_SAMPLES = 30;  // จำนวนตัวอย่างสำหรับหาค่าเฉลี่ยกระแส (SMA) 30 ตอนเทส ทำงานได้ดี มีกระตุก 1 ครั้ง
int Mode = 0;                // โหมดการทำงาน (อ่านจาก Switch)
// --- ตัวแปรสำหรับ Motor 1 ---
int bufferM1[NUM_SAMPLES];  // กล่องเก็บข้อมูล 30 ช่อง
int indexM1 = 0;            // ตัวชี้ตำแหน่งช่องปัจจุบัน
long sumM1 = 0;             // ผลรวมปัจจุบัน

// --- ตัวแปรสำหรับ Motor 2 ---
int bufferM2[NUM_SAMPLES];
int indexM2 = 0;
long sumM2 = 0;

// void MotorPwm(int A, int B);
// int analogSmooth(int pin, int samples = 10);
// void Stop_FreeRun();
void MOTOR2R(int a, int b);
void MOTOR2L(int a, int b);
void MOTOR1R(int a, int b);
void MOTOR1L(int a, int b);
void MOTOR1_STOP();
void MOTOR2_STOP();
void AverMode(int A, int B, int C, int D);
// void MOTOR1_SmartStop(bool isStop);
// void MOTOR2_SmartStop(bool isStop);
void ReadPwmMode(int A1, int A2);
void Fan_Status(int a, int b);
int analogSmooth(int pin, int &lastValue, int weight = 10);
int analogSmoothSMA(int pin, int *bufferArray, int &index, long &sum, int samples);
int fastReadADC(uint8_t pin);
int readMux2_Channel2_Direct();
// int Read_Amp = 0, Read_Amp2 = 0;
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
int mux1_Data[8];  // (เดิม mux1_Values) เก็บค่าจาก Mux 1 (8 ช่อง)
int mux2_Data[8];  // (เดิม mux2_Values) เก็บค่าจาก Mux 2 (8 ช่อง)
/////////////////////////////////////
int pwmMotor1 = 0;  // (เดิม COUT_MOTOR1) ค่า PWM สุทธิของมอเตอร์ 1
int pwmMotor2 = 0;  // (เดิม COUT_MOTOR2) ค่า PWM สุทธิของมอเตอร์ 2

// 🟢 CONFIG: เปิด-ปิดโหมดจำลองสถานการณ์ (Uncomment บรรทัดนี้เพื่อเปิดโหมดเทส)
// #define ENABLE_SIMULATION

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
  Serial.begin(115200);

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

  // Motor 2 (Driver A/B)
  pinMode(PIN_M2_PWM_R, OUTPUT);
  pinMode(PIN_M2_PWM_L, OUTPUT);
  pinMode(PIN_M2_EN_R, OUTPUT);
  pinMode(PIN_M2_EN_L, OUTPUT);

  // --- กำหนดขา A4 และ A5 เป็น INPUT สำหรับอ่าน PWM ---
  pinMode(A4, INPUT_PULLUP);
  pinMode(A5, INPUT_PULLUP);

  // ==========================================================
  // 3. ตั้งค่า TIMER 0 (ขา 5, 6 - มอเตอร์ 1) -> ลดเหลือ ~1 kHz (976 Hz)
  // ==========================================================
  // เคลียร์ค่าเก่า
  TCCR0A = 0;
  TCCR0B = 0;
  TCCR0A = _BV(COM0A1) | _BV(COM0B1) | _BV(WGM01) | _BV(WGM00);  // Fast PWM 8-bit

  // เปลี่ยนจาก _BV(CS01) (หาร 8 -> 7.8 kHz)
  // เป็น _BV(CS01) | _BV(CS00) (หาร 64) -> 16MHz / (64 * 256) = 976 Hz
  TCCR0B = _BV(CS01) | _BV(CS00);

  // ==========================================================
  // 4. ตั้งค่า TIMER 1 (ขา 9, 10 - มอเตอร์ 2) -> ลดเหลือ ~1 kHz (976 Hz)
  // ==========================================================
  TCCR1A = 0;
  TCCR1B = 0;
  TCCR1A = _BV(COM1A1) | _BV(COM1B1) | _BV(WGM10);  // Fast PWM 8-bit

  // เปลี่ยนจาก _BV(WGM12) | _BV(CS11) (หาร 8 -> 7.8 kHz)
  // เป็น _BV(WGM12) | _BV(CS11) | _BV(CS10) (หาร 64) -> 16MHz / (64 * 256) = 976 Hz
  TCCR1B = _BV(WGM12) | _BV(CS11) | _BV(CS10);

  // ==========================================================
  // 5. ตั้งค่า TIMER 2 (ขา 3 Step-up) -> 62.5 kHz (คงเดิมเพื่อประสิทธิภาพ Step-up)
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

  Serial.println("---                                        System Started (7.8kHz Balanced Mode) ---");

  MOTOR1_STOP();
  MOTOR2_STOP();
  digitalWrite(Fan, 0);
  // setup_I2C();
}



void loop() {
#ifdef ENABLE_SIMULATION
  // 🧪 SIMULATION MODE: ใช้ตัวแปร Static เพื่อจำค่าจากรอบที่แล้ว (Worst Case Test)
  static int currentM1 = 0;
  static int currentM2 = 0;
  VCC = 24;  // จำลองไฟแบตเต็ม
#else
  // ⚡ NORMAL MODE: อ่านค่าจริงจาก Sensor
  int currentM1 = fastReadADC(0);  // อ่านกระแสมอเตอร์ 1 (A0)
  int currentM2 = fastReadADC(1);  // อ่านกระแสมอเตอร์ 2 (A7)
  VCC = readMux2_Channel2_Direct();
  //  printOneLineStatus(currentM1, currentM2);
  UpdateVIGBTFeedbackOnly();
  // PWMIGBTC();
#endif

  MOTOR(currentM1, currentM2, VCC);
#ifdef ENABLE_SIMULATION
  // รัน Simulation หลังจาก MOTOR เพื่อทดสอบ Latency รอบถัดไป (Worst Case)
  runSimulationMode(currentM1, currentM2);

  // Force Load: บังคับให้ฟังก์ชันอื่นทำงานด้วยในรอบนี้ เพื่อดู Worst Case ของจริง
  if (currentM1 > 800) {
    readAllMuxChannels();
    Read_I2C();
  }
#endif

  static bool isVCCSet = false;
  // 2. ตรวจสอบเงื่อนไข
  if (!isVCCSet && VCC > 1) {
    // ทำงานเฉพาะครั้งแรกครั้งเดียว
    VCC_MAX = VCC;

    Serial.print(F("Nominal VCC Detected: "));
    Serial.println(VCC_MAX);

    isVCCSet = true;  // ล็อคไว้ไม่ให้กลับมาทำอีก
  }

  // 💡 ปรับปรุง: ไม่จำเป็นต้องอ่าน Mux ทุกรอบ Loop เพราะ analogRead กินเวลา
  // ให้ทำทุกๆ 2ms ก็เพียงพอ (เพื่อให้ MOTOR ได้ทำงานถี่ที่สุด)
  // static unsigned long lastMuxTime = 0;
  // ปรับเป็น 4ms (4*8) เพื่อลดภาระ CPU ลงอีกนิด
  static unsigned long lastCheck = 0;
  if (millis() - lastCheck >= 10) {
    lastCheck = millis();
    readAllMuxChannels();
    Mode = ProcessAnalogSwitches();

    //  เช็ค โหมดการทำงานที่นี้จุดเดียว
    // Mode =0;
    if (Mode == 0) {

      // ต้องอ่าน Mux ก่อนประมวลผลสวิตช์
    }  // หน่วงเวลาเล็กน้อยเพื่อให้อ่านทัน (ปรับได้ตามต้องการ)
    // Read_I2C();  // ตรวจสอบข้อมูลจาก ESP32
    else if (Mode == 1) {
      abus();
    }
    // หาก Mode == 2 ให้สลับมาอ่าน PWM ขา A4, A5 สายตรง
    // (ตรวจสอบให้แน่ใจว่าไม่ได้กำหนด Mode 2 ไว้ทำอย่างอื่น)
    else if (Mode == 2) {
      ReadPwmDirect();
      // Serial debug: แสดงค่าพัลส์ที่อ่านได้ (ไมโครวินาที)
      static unsigned long lastPwmPrint = 0;
      if (millis() - lastPwmPrint >= 150) {
        lastPwmPrint = millis();
        // Serial.print("CH1_PWM: ");
        // Serial.print(ch1_value);
        // Serial.print(" us    |");
        // Serial.print(" CH2_PWM: ");
        // Serial.print(ch2_value);
        // Serial.println(" us");
      }
    }
    Fan_Status(currentM1, currentM2);
  }
  static bool hasTestedLED = false;  // <--- เพิ่มบรรทัดนี้กลับเข้าไป
  if (!hasTestedLED) {
    blinkTestLED(ERROR, 5, 50);  // กระพริบขา ERROR, 5 ครั้ง, ความเร็ว 100ms
    hasTestedLED = true;         // ตั้งค่าว่าเทสเสร็จแล้ว จะไม่ทำอีก
  }

  // --- 📊 ปิดตัววัดความเร็ว Loop (Hz) ---
  // static unsigned long loopCount = 0;
  // static unsigned long lastHzTime = 0;
  // loopCount++;

  // // 1000ms * 8 = 1 วินาทีจริง (เนื่องจาก Timer0 ถูกเร่งความเร็ว)
  // if (millis() - lastHzTime >= 1000 * 8) {
  //   lastHzTime = millis();
  //   Serial.print(F(">>> Loop Frequency: "));
  //   Serial.print(loopCount);
  //   Serial.println(F(" Hz"));
  //   loopCount = 0;
  // }
}

#ifdef ENABLE_SIMULATION
// ============================================================
// 🧪 ฟังก์ชันจำลองสถานการณ์ (Simulation Mode)
// ============================================================
void runSimulationMode(int &currentM1, int &currentM2) {
  // 1. หลอกค่าพื้นฐานเพื่อให้ระบบยอมทำงาน
  voltageBoostActual = 40;  // หลอกว่า Step-up ทำงานแล้ว

  // ค่าเริ่มต้นกระแสปกติ (100 = ~2-3A)
  currentM1 = 100;
  currentM2 = 100;

  // 2. เคลียร์ค่า Input อื่นๆ
  mux2_Data[0] = 0;
  mux2_Data[1] = 0;
  mux1_Data[2] = 0;
  mux1_Data[3] = 0;
  rcCommand1 = 0;
  rcCommand2 = 0;

  // 3. สร้าง Pattern การทดสอบตามเวลา
  unsigned long t = millis();  // (หน่วยเป็น ticks ซึ่งเร็วกว่าปกติ 8 เท่า)
  static bool tripTestActive = false;

  // --- ช่วงที่ 1: เดินหน้า (วินาทีที่ 5-8) ---
  if (t > 5000UL * 8 && t < 8000UL) {
    rcCommand1 = 150;
  }
  // --- ช่วงที่ 2: ถอยหลัง (วินาทีที่ 9-12) ---
  else if (t > 9000UL * 8 && t < 12000UL) {
    rcCommand2 = 150;
  }
  // --- ช่วงที่ 3: 🚨 ทดสอบระบบตัดไฟ (Trip Test) (วินาทีที่ 14-16) ---
  else if (t > 14000UL * 8 && t < 16000UL) {
    rcCommand1 = 150;  // สั่งวิ่ง

    // เริ่มจับเวลาทันทีที่เริ่มจำลองเหตุการณ์ (ทำครั้งเดียวในรอบนี้)
    if (!tripTestActive) {
      Serial.println(F(">>> ⚠️ SIMULATION: INJECTING HIGH CURRENT (900) NOW! <<<"));
      tripSimStart = micros();
      tripTestActive = true;
    }

    // ยัดเยียดค่ากระแสสูงๆ (900 ADC เกินเกณฑ์ 550 แน่นอน)
    currentM1 = 900;
  } else {
    // รีเซ็ตสถานะเมื่อพ้นช่วงเทส
    tripTestActive = false;
  }
  // นอกเหนือจากเวลานี้ ระบบจะหยุด (rcCommand = 0)
}
#endif
