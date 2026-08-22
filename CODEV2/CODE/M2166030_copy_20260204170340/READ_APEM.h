
int analogSmoothSMA(int instantValue, int* bufferArray, int &index, long &sum, int samples) {
  sum -= bufferArray[index];  
  bufferArray[index] = instantValue; // รับค่าดิบมายัดลง Array โดยตรงเลย
  sum += bufferArray[index];  
  
  index++;
  if (index >= samples) index = 0;
  
  // ปรับปรุง: เพิ่มการปัดเศษ (Rounding) เพื่อความแม่นยำ
  // ตัวอย่าง: ถ้า sum=19, samples=10 -> (19 + 5) / 10 = 2 (ถูกต้องกว่า 1)
  return (sum + (samples / 2)) / samples;
}

// ทางเลือก: EMA (Exponential Moving Average) ใช้แรมน้อยกว่า ปรับความหน่วงด้วย weight
// weight: ยิ่งมาก ยิ่งหน่วง (เช่น 20, 50, 100) โดยไม่ต้องประกาศ Array เพิ่ม
int analogSmoothEMA(int instantValue, int &lastValue, int weight) {
  // สูตร: (ค่าเก่า * (weight-1) + ค่าใหม่) / weight
  lastValue = ((long)lastValue * (weight - 1) + instantValue) / weight;
  return lastValue;
}
