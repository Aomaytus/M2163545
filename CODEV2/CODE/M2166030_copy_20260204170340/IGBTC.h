void PWMIGBTC(int i) {
  // 1. แปลงค่า Input (i) เป็นค่าเป้าหมาย (Target)
  // ลดการใช้ map() ที่ช้า เปลี่ยนเป็นสมการคณิตศาสตร์ที่เร็วกว่า
  voltageBoostActual = (i * 24) / 647; 
  VCC = readMux2_Channel2_Direct();
  voltageBoostTarget = VCC + 14;

  // 3. เปรียบเทียบ: แรงดันเป้าหมาย (voltageBoostTarget) vs แรงดันจริง (voltageBoostActual)

  // ถ้า "แรงดันจริง" น้อยกว่า "เป้าหมาย" -> เร่ง PWM ขึ้น
  if (voltageBoostTarget > voltageBoostActual) {
    if (pwmBoostStepUp < MAX_PWM) {
      pwmBoostStepUp += 5;
    }
  }
  // ถ้า "แรงดันจริง" มากกว่า "เป้าหมาย" -> ผ่อน PWM ลง
  else if (voltageBoostTarget < voltageBoostActual) {
    if (pwmBoostStepUp > 0) {
      pwmBoostStepUp--;
    }
  }
}
