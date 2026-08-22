// ay'=yhogml
void blinkTestLED(int pin, int counts, int duration) {
  for (int i = 0; i < counts; i++) {
    digitalWrite(pin, HIGH);
    delay(duration);
    digitalWrite(pin, LOW);
    delay(duration);
  }
  // หลังจากกระพริบเสร็จ อยากให้จบแบบไหนเลือกได้เลยครับ
  digitalWrite(pin, HIGH);  // ให้ติดค้างไว้เพื่อบอกว่า Test Pass
}