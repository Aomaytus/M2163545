void PWMIGBTC(int i) {
  // 1. แปลงค่า Input (i) เป็นค่าเป้าหมาย (Target)
  // ลดการใช้ map() ที่ช้า เปลี่ยนเป็นสมการคณิตศาสตร์ที่เร็วกว่า
  voltageBoostActual = (i * 24) / 647; 
  
  // --- ทำค่าเฉลี่ย VCC (Exponential Moving Average) เพื่อลดความแกว่ง ---
  static long vcc_sum = -1;
  int raw_vcc = readMux2_Channel2_Direct();
  if (vcc_sum == -1) {
    vcc_sum = raw_vcc * 100L; // คูณ 100 ไว้เพื่อเก็บทศนิยมจำลอง (แก้ปัญหาหารเลขจำนวนเต็มแล้วค่าค้าง)
  } else {
    // ให้น้ำหนักค่าเก่า 90% ค่าใหม่ 10% (ยิ่งปรับเลข 9 เป็นเลขเยอะขึ้น ค่ายิ่งหนืดและสมูทขึ้น)
    vcc_sum = (vcc_sum * 9 + raw_vcc * 100L) / 10; 
  }
  VCC = vcc_sum / 100L;
  
  voltageBoostTarget = VCC + 14;

  // 3. เปรียบเทียบ: แรงดันเป้าหมาย (voltageBoostTarget) vs แรงดันจริง (voltageBoostActual)

  // ถ้า "แรงดันจริง" น้อยกว่า "เป้าหมาย" -> เร่ง PWM ขึ้น
  if (voltageBoostTarget > voltageBoostActual) {
    if (pwmBoostStepUp < MAX_PWM) {
      pwmBoostStepUp += 1;
    }
  }
  // ถ้า "แรงดันจริง" มากกว่า "เป้าหมาย" -> ผ่อน PWM ลง
  // else if (voltageBoostTarget < voltageBoostActual) {
  //   if (pwmBoostStepUp > 0) {
  //     pwmBoostStepUp-= 1;
  //   }
  // }

  // --- 📝 แสดงค่าผ่าน Serial Monitor (อัปเดตทุก 100ms เพื่อไม่ให้จอลาย) ---
  // static unsigned long lastPrintTimeIGBT = 0;
  // if (sysMillis - lastPrintTimeIGBT >= 100) {
  //     lastPrintTimeIGBT = sysMillis;
  //     Serial.print("DEBUG: PWMIGBTC | VCC:"); 
  //     Serial.print(VCC);
  //     Serial.print(" | Target:"); 
  //     Serial.print(voltageBoostTarget);
  //     Serial.print(" | Actual:"); 
  //     Serial.print(voltageBoostActual);
  //     Serial.print(" | pwmBoost:"); 
  //     Serial.println(pwmBoostStepUp);
  // }
}
