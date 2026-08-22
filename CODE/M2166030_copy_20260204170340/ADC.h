int fastReadADC(uint8_t pin) {
  // แปลงพิน A0-A7 เป็น Channel 0-7
  uint8_t channel = (pin >= 14) ? pin - 14 : pin;

  // เลือกพินที่จะอ่าน (ADMUX) โดยรักษาค่า Reference เดิมไว้
  ADMUX = (ADMUX & 0xF0) | (channel & 0x0F);
  delayMicroseconds(2);
  // สั่งเริ่มการแปลงสัญญาณ (Start Conversion)
  ADCSRA |= (1 << ADSC);

  // รอจนกว่าจะอ่านเสร็จ (โดยปกติจะใช้เวลา 13us ที่ Prescaler 16)
  while (ADCSRA & (1 << ADSC))
    ;

  // คืนค่าที่อ่านได้ (0-1023)
  return ADC;
}
int readMux2_Channel2_Direct() {
  // 1. ตั้งขา Address ไปที่ช่อง 2 (Binary 010)
  PORTC &= ~_BV(PC2);  // S0 = 0
  PORTB |= _BV(PB4);   // S1 = 1
  PORTB &= ~_BV(PB5);  // S2 = 0

  // 2. รอสัญญาณนิ่ง (Settling Time)
  delayMicroseconds(2);

  // 3. อ่านค่า Analog
  // 💡 เปลี่ยนมาใช้ fastReadADC เพื่อลดเวลาในการอ่านค่า VCC
  int raw = fastReadADC(PIN_MUX2_Z);

  // 4. แปลงค่า (Map) จาก 0-620 เป็น 0-24 โวลต์
  // หมายเหตุ: การใช้ map มาตรฐานจะคืนค่าเป็นจำนวนเต็ม (int)
  return map(raw, 0, 348, 0, 24);
}