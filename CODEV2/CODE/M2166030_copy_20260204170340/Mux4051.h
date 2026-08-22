// --- ประกาศตัวแปร Global ไว้ด้านบนสุด ---
volatile uint8_t currentMuxChannel = 0;
// (readMuxDirect ถูกถอดออก เพราะ ADC ISR จัดการอ่าน Mux ให้อัตโนมัติแบบ Non-blocking แล้ว)
// --- ฟังก์ชันอ่าน Mux ทั้งหมด ---
void readAllMuxChannels() {
  // ไม่ต้องสั่งคุม MUX และสั่ง ADC เองแล้ว เพราะ ADC_vect ISR ทำให้อยู่เบื้องหลังตลอดเวลา
  // แค่ดึงค่าที่ ISR เก็บไว้ใน Array มาใช้งานได้เลย
  
  if (sysMillis > 2000) {
    cli(); // 🛡️ ป้องกัน 16-bit Tearing
    motorTemp1 = mux2_Data[4]; // 🎯 อ่าน MUX2 CH4 สำหรับ Temp 1
    motorTemp2 = mux2_Data[5]; // 🎯 อ่าน MUX2 CH5 สำหรับ Temp 2
    sei();
  }
}
void ProcessAnalogSwitches() {
  static int last_sw4 = -1, last_sw5 = -1, last_sw6 = -1, last_sw7 = -1;

  // 1. อ่านค่าสวิตช์โดยตรงจากตัวแปร MUX ที่ถูกอัปเดตอัตโนมัติเบื้องหลัง
  int m4, m5, m6, m7;
  cli(); // 🛡️ ป้องกัน 16-bit Tearing
  m4 = mux1_Data[4];
  m5 = mux1_Data[5];
  m6 = mux1_Data[6];
  m7 = mux1_Data[7];
  sei();

  // อัปเดตตัวแปร Global
  sw4 = (m4 > 512) ? 1 : 0;
  sw5 = (m5 > 512) ? 1 : 0;
  sw6 = (m6 > 512) ? 1 : 0;
  sw7 = (m7 > 512) ? 1 : 0;

  // 2. Print เฉพาะเมื่อมีการเปลี่ยนแปลงการกด เพื่อให้ Serial ไม่อ่านยาก
  if (sw4 != last_sw4 || sw5 != last_sw5 || sw6 != last_sw6 || sw7 != last_sw7) {
    // Serial.print(F("SW State [7654]: "));
    // Serial.print(sw7);
    // Serial.print(sw6);
    // Serial.print(sw5);
    // Serial.println(sw4);

    last_sw4 = sw4;
    last_sw5 = sw5;
    last_sw6 = sw6;
    last_sw7 = sw7;
  }
}
