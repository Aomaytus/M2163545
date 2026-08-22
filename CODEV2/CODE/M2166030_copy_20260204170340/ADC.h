// ตัวแปรสำหรับรับค่าจาก ADC แบบอัตโนมัติ (ประกาศเป็น volatile เพื่อไม่ให้ Compiler ลดทอนโค้ด)
volatile uint16_t adc_currentM1 = 0;
volatile uint16_t adc_currentM2 = 0;
volatile uint16_t adc_voltageBoost = 0;
volatile uint16_t adc_VCC_raw = 0;

volatile uint8_t adc_state = 0;
volatile bool adc_needs_dummy = false; // ตัวแปรสำหรับเช็คสถานะการอ่านทิ้ง (Dummy Read)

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
  
  switch (adc_state) {
    case 0: // พึ่งอ่าน A0 เสร็จ
      adc_currentM1 = val;
      ADMUX = (ADMUX & 0xF0) | 1; // สั่งตั้งช่องต่อไปเป็น A1 (Motor 2)
      adc_state = 1;
      break;
      
    case 1: // พึ่งอ่าน A1 เสร็จ
      adc_currentM2 = val;
      ADMUX = (ADMUX & 0xF0) | 7; // สั่งตั้งช่องต่อไปเป็น A7 (Boost)
      adc_state = 2;
      break;
      
    case 2: // พึ่งอ่าน A7 เสร็จ
      adc_voltageBoost = val;
      // ตั้งขา MUX ข้ามไปช่อง 2 (VCC) รอล่วงหน้าเลย!
      PORTC &= ~_BV(PC2);  // S0 = 0
      PORTB |= _BV(PB4);   // S1 = 1
      PORTB &= ~_BV(PB5);  // S2 = 0
      ADMUX = (ADMUX & 0xF0) | 6; // สั่งตั้งช่องต่อไปเป็น A6 (MUX 2 Z)
      adc_state = 3;
      break;
      
    case 3: // พึ่งอ่าน VCC เสร็จ
      adc_VCC_raw = val;
      // ตั้งขา MUX ไปที่ช่องสแกนตามคิวล่วงหน้าเลย
      if (currentMuxChannel & 1) PORTC |= _BV(PC2); else PORTC &= ~_BV(PC2);
      if (currentMuxChannel & 2) PORTB |= _BV(PB4); else PORTB &= ~_BV(PB4);
      if (currentMuxChannel & 4) PORTB |= _BV(PB5); else PORTB &= ~_BV(PB5);
      ADMUX = (ADMUX & 0xF0) | 6; // สั่งตั้งช่องต่อไปเป็น A6 (MUX 2 Z) สแกนค่าอื่น
      adc_state = 4;
      break;
      
    case 4: // พึ่งอ่าน MUX2 Z (ช่องตามคิว) เสร็จ
      mux2_Data[currentMuxChannel] = val;
      ADMUX = (ADMUX & 0xF0) | 3; // สั่งตั้งช่องต่อไปเป็น A3 (MUX 1 Z) สำหรับอ่าน MUX1
      adc_state = 5;
      break;
      
    case 5: // พึ่งอ่าน MUX1 Z (ช่องตามคิว) เสร็จ
      mux1_Data[currentMuxChannel] = val;
      ADMUX = (ADMUX & 0xF0) | 0; // สั่งกลับไปตั้งต้นที่ A0 ใหม่ (Motor 1)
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