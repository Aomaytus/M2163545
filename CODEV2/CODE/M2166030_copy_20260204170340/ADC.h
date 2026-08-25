// ตัวแปรสำหรับรับค่าจาก ADC แบบอัตโนมัติ (ประกาศเป็น volatile เพื่อไม่ให้ Compiler ลดทอนโค้ด)
volatile uint16_t adc_currentM1 = 0;
volatile uint16_t adc_currentM2 = 0;
volatile uint16_t adc_voltageBoost = 0;
volatile uint16_t adc_VCC_raw = 0;

volatile uint8_t adc_state = 0;
volatile uint8_t slow_adc_state = 0; // คิวสำหรับเซนเซอร์ตัวอื่นที่ไม่ได้รีบมาก
volatile bool adc_needs_dummy = false; // ตัวแปรสำหรับเช็คสถานะการอ่านทิ้ง (Dummy Read)
volatile bool is_hardware_fault = false; // 🚨 ตัวแปรล็อคสถานะเมื่อเกิดการช็อต

// อ้างอิงตัวแปร Array ของ MUX จากไฟล์ .ino
extern volatile int mux1_Data[8];
extern volatile int mux2_Data[8];
extern volatile uint8_t currentMuxChannel;

// 🚀 Interrupt Service Routine สำหรับ ADC
// ทำงานอัตโนมัติทุกๆ ครั้งที่อ่าน ADC เสร็จ (~13us)
ISR(ADC_vect) {
  uint16_t val = ADC; // อ่านค่าจาก Hardware Register
  
  // 🛡️ ระบบ Non-blocking Dummy Read
  // ถ้าเป็นการอ่านครั้งแรกหลังจากสลับช่อง ให้ทิ้งค่าไปเลย (ให้เวลาวงจรไฟฟ้าตั้งตัว 13us โดยไม่บล็อก CPU)
  if (adc_needs_dummy) {
    adc_needs_dummy = false;
    ADCSRA |= (1 << ADSC); // สั่งอ่านของจริงต่อทันที
    return;                // ออกจาก ISR ให้ CPU ไปทำงานลูปหลักต่อ
  }
  
  // 🛡️ ระบบป้องกันกระแสเกินระดับฮาร์ดแวร์ (Fast Overcurrent Protection)
  // 🛡️ ระบบป้องกันกระแสเกินระดับฮาร์ดแวร์ (Fast Overcurrent Protection)
  bool trigger_fault = false;

  // 🚀 ปราการด่านแรก (Fast Path): เช็คแค่ว่าค่าเกินไหม 
  // ถ้าไม่ช็อต (99.99% ของเวลาทั้งหมด) CPU จะกระโดดข้ามโค้ดส่วนนี้ไปเลย ทำให้เร็วกว่าเดิมมาก!
  if ((adc_state == 0 && val > 300) || (adc_state == 1 && val > 420)) {
      
      // เมื่อพบว่ากระแสสูงผิดปกติ ค่อยมาเช็คต่อว่าจะเป็นแค่ Noise หรือของจริง
      bool use_fast_mode = false;
      if (adc_state == 0 && (OCR0A > 20 || OCR0B > 20)) {
          use_fast_mode = true;
      } else if (adc_state == 1 && (OCR1A > 20 || OCR1B > 20)) {
          use_fast_mode = true;
      }

      if (use_fast_mode) {
          // 🔴 โหมด PWM > 100 (วิ่งเร็ว): ถือว่าเป็นของจริง ตัดไฟทันที! (13us)
          trigger_fault = true;
      } else {
          // 🟡 โหมด PWM <= 100 (กำลังไล่ระดับ): อาจจะเป็น Noise ต้องเช็คค่าจากรอบที่แล้ว (adc_current) ยืนยัน
          if ((adc_state == 0 && adc_currentM1 > 350) || 
              (adc_state == 1 && adc_currentM2 > 420)) {
              trigger_fault = true; // ค่าเกิน 2 ครั้งติดกัน เป็นของจริง ตัดไฟ! (39us)
          }
      }
  }

  if (trigger_fault) {
      // 🚨 ล็อคสถานะ! เพื่อบอกให้ loop() รู้ว่าห้ามสั่งเปิดมอเตอร์อีก
      is_hardware_fault = true; 

      // 1. ปลด Timer ออกจากขาฮาร์ดแวร์ เพื่อป้องกัน "พัลส์ขยะ" จาก Fast PWM
      TCCR0A &= ~(_BV(COM0A1) | _BV(COM0B1)); // ปลด Timer0 (ขา 5, 6)
      TCCR1A &= ~(_BV(COM1A1) | _BV(COM1B1)); // ปลด Timer1 (ขา 9, 10)
      
      // 2. บังคับขาทั้ง 4 ให้เป็น 0V (LOW) แบบสนิท 100% 
      PORTD &= ~(_BV(PD5) | _BV(PD6)); // ขา 5, 6 = LOW
      PORTB &= ~(_BV(PB1) | _BV(PB2)); // ขา 9, 10 = LOW

      // 3. เซ็ตค่า OCR เป็น 0 เผื่อไว้
      OCR0A = 0; 
      OCR0B = 0;
      OCR1A = 0;
      OCR1B = 0;

      // 4. สั่งปิด Enable มอเตอร์ตามหลัง
      PORTD &= ~_BV(PD4); // ปิด PIN_M1_EN_R (ขา 4)
      PORTD &= ~_BV(PD7); // ปิด PIN_M1_EN_L (ขา 7)
      PORTB &= ~_BV(PB0); // ปิด PIN_M2_EN_R (ขา 8)
      PORTB &= ~_BV(PB3); // ปิด PIN_M2_EN_L (ขา 11)
  }

  switch (adc_state) {
    case 0: // พึ่งอ่าน A0 เสร็จ
      adc_currentM1 = val;
      ADMUX = (ADMUX & 0xF0) | 1; // สั่งตั้งช่องต่อไปเป็น A1 (Motor 2)
      adc_state = 1;
      break;
      
    case 1: // พึ่งอ่าน A1 เสร็จ
      adc_currentM2 = val;
      
      // 🔥 ไฮไลท์สำคัญ: แทนที่จะอ่านช่องอื่นยาวๆ เราจะสลับอ่านแค่ 1 ช่อง แล้วกลับไป A0, A1 ใหม่ ทันที!
      if (slow_adc_state == 0) {
        ADMUX = (ADMUX & 0xF0) | 7; // สั่งตั้งช่องต่อไปเป็น A7 (Boost)
        adc_state = 2;
      } 
      else if (slow_adc_state == 1) {
        // ตั้งขา MUX ไปช่อง 2 (VCC) รอล่วงหน้าเลย!
        PORTC &= ~_BV(PC2);  // S0 = 0
        PORTB |= _BV(PB4);   // S1 = 1
        PORTB &= ~_BV(PB5);  // S2 = 0
        ADMUX = (ADMUX & 0xF0) | 6; // สั่งตั้งช่องต่อไปเป็น A6 (MUX 2 Z)
        adc_state = 3;
      } 
      else if (slow_adc_state == 2) {
        // ตั้งขา MUX ไปที่ช่องสแกนตามคิวล่วงหน้าเลย
        if (currentMuxChannel & 1) PORTC |= _BV(PC2); else PORTC &= ~_BV(PC2);
        if (currentMuxChannel & 2) PORTB |= _BV(PB4); else PORTB &= ~_BV(PB4);
        if (currentMuxChannel & 4) PORTB |= _BV(PB5); else PORTB &= ~_BV(PB5);
        ADMUX = (ADMUX & 0xF0) | 6; // สั่งตั้งช่องต่อไปเป็น A6 (MUX 2 Z)
        adc_state = 4;
      } 
      else if (slow_adc_state == 3) {
        // อ่าน MUX1 Z (ขา S0, S1, S2 ตั้งไว้แล้วจาก case ก่อนหน้า)
        ADMUX = (ADMUX & 0xF0) | 3; // สั่งตั้งช่องต่อไปเป็น A3 (MUX 1 Z)
        adc_state = 5;
      }
      break;
      
    case 2: // พึ่งอ่าน A7 เสร็จ
      adc_voltageBoost = val;
      slow_adc_state = 1; // รอบหน้าของช่องรอง ให้ไปอ่าน VCC
      ADMUX = (ADMUX & 0xF0) | 0; // 🚀 วิ่งกลับไปอ่าน A0 (Motor 1) ด่วน!
      adc_state = 0;
      break;
      
    case 3: // พึ่งอ่าน VCC เสร็จ
      adc_VCC_raw = val;
      slow_adc_state = 2; // รอบหน้าของช่องรอง ให้ไปอ่าน MUX2
      ADMUX = (ADMUX & 0xF0) | 0; // 🚀 วิ่งกลับไปอ่าน A0 (Motor 1) ด่วน!
      adc_state = 0;
      break;
      
    case 4: // พึ่งอ่าน MUX2 Z เสร็จ
      mux2_Data[currentMuxChannel] = val;
      slow_adc_state = 3; // รอบหน้าของช่องรอง ให้ไปอ่าน MUX1
      ADMUX = (ADMUX & 0xF0) | 0; // 🚀 วิ่งกลับไปอ่าน A0 (Motor 1) ด่วน!
      adc_state = 0;
      break;
      
    case 5: // พึ่งอ่าน MUX1 Z เสร็จ
      mux1_Data[currentMuxChannel] = val;
      slow_adc_state = 0; // รอบหน้าของช่องรอง วนกลับไปอ่าน A7 ใหม่
      ADMUX = (ADMUX & 0xF0) | 0; // 🚀 วิ่งกลับไปอ่าน A0 (Motor 1) ด่วน!
      adc_state = 0;
      
      // เลื่อนคิว MUX ให้อัตโนมัติ (0 ถึง 7)
      currentMuxChannel = (currentMuxChannel + 1) & 7; 
      break;
  }
  
  // ตั้งแฟล็กให้รอบถัดไปเป็น Dummy Read เพราะเราเพิ่งสลับช่อง (ADMUX หรือ MUX ภายนอก) ไปใน Switch case
  // วิธีนี้ให้เวลาสายสัญญาณนิ่ง 13us (รอฮาร์ดแวร์ ADC ทำงาน) โดยไม่ต้องใช้ delayMicroseconds() แช่แข็ง CPU เลย!
  adc_needs_dummy = true; 

  // สั่งเริ่มการอ่านครั้งต่อไป (รอบหน้าจะโดนอ่านทิ้ง, รอบถัดไปจะเก็บค่าจริง)
  ADCSRA |= (1 << ADSC);
}

// 🚀 ฟังก์ชันเพื่อจำลองให้โค้ดเก่าไม่พัง (แทนที่ fastReadADC แบบ Polling)
// ตอนนี้แทบใช้เวลา 0us เพราะแค่ดึงค่าตัวแปรที่ ISR อ่านมาให้ตลอดเวลา
int fastReadADC(uint8_t pin) {
  uint16_t val = 0;
  cli(); // 🛡️ ป้องกัน 16-bit Tearing (Interrupt แทรกกลางคันตอนกำลังอ่าน byte สูง/ต่ำ)
  if (pin == 0) val = adc_currentM1;
  else if (pin == 1) val = adc_currentM2;
  else if (pin == A7 || pin == 7) val = adc_voltageBoost;
  sei();
  return val;
}

// 🚀 ฟังก์ชันจำลองเพื่อแทนที่ตัวเก่า
int readMux2_Channel2_Direct() {
  uint16_t raw;
  cli(); // 🛡️ ป้องกัน 16-bit Tearing
  raw = adc_VCC_raw;
  sei();
  
  if (raw <= 20) return 0;
  long diff = (long)raw - 20;
  return (diff * 24) / (344 - 20); // (MAX_ADC = 344)
}