void PWMIGBTC() {
  // อ่านค่ากลับจากขา feedback เอง เพื่อให้เรียกใช้งานจากที่อื่นได้สะดวก
  int i = fastReadADC(PIN_BOOST_FEEDBACK);
  int prevPwm = pwmBoostStepUp;

  // 1. แปลงค่า Input (i) เป็นค่าเป้าหมาย (Target)
  voltageBoostActual = map(i, 0, 654, 0, 24);
  // voltageBoostActual = i;
  // VCC = readMux2_Channel2_Direct();
  voltageBoostTarget = VCC + 14;

  // ถ้า "แรงดันจริง" น้อยกว่า "เป้าหมาย" -> เร่ง PWM ขึ้น
  if (voltageBoostActual < voltageBoostTarget) {  ///  ( 10+14   10)
    if (pwmBoostStepUp < MAX_PWM) {
      pwmBoostStepUp += 1;
    }
  }
  // ถ้า "แรงดันจริง" มากกว่า "เป้าหมาย" -> ผ่อน PWM ลง
  else if (voltageBoostActual > voltageBoostTarget) {
    if (pwmBoostStepUp > 0) {
      pwmBoostStepUp--;
    }
  }

  // Safety clamp
  if (pwmBoostStepUp < 0) pwmBoostStepUp = 0;
  if (pwmBoostStepUp > MAX_PWM) pwmBoostStepUp = MAX_PWM;

  // Debug: ปรินต์เฉพาะเมื่อมีการเปลี่ยนแปลง ป้องกัน Serial มอนิเตอร์ค้างเมื่อรันตลอดเวลา
  
    //  Serial.print("IGBTC i="); Serial.print(i);
    // Serial.print("  VCC"); Serial.print(VCC);
    // Serial.print(" VIGBT="); Serial.print(voltageBoostActual);
    // Serial.print(" VSET="); Serial.print(voltageBoostTarget);
    // Serial.print(" PWM_LIMIT="); Serial.print(MAX_PWM);
    // Serial.print(" CurrentPWM="); Serial.println(pwmBoostStepUp);
  
}
void UpdateVIGBTFeedbackOnly() {
  int i = fastReadADC(PIN_BOOST_FEEDBACK);
  voltageBoostActual = map(i, 0, 654, 0, 24);
  voltageBoostTarget = VCC + 14;
}