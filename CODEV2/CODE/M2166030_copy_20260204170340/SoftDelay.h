// --- การตั้งค่าตัวแปร Global ---
// int RISE_SPEED_defalue = 4;
// #define SMOOTHNESS 10
int RISE_SPEED = 4;
int count_av = 1;
#define MAX_STEP 30  // จำกัดเฉพาะตอนขึ้น

// --- ฟังก์ชันคำนวณ (ใช้ร่วมกันได้ทุกตัว) ---
// สังเกตเครื่องหมาย & หน้า avg (float &avg) คือการส่งค่าแบบอ้างอิง
// เพื่อให้ฟังก์ชันสามารถอัปเดตค่า avg ตัวนอกได้
int updateSmooth(int input, int &avg) {

  float diff = input - avg;

  // 1. จำกัด MAX_STEP เฉพาะตอน "เพิ่มขึ้น"
  if (diff > MAX_STEP) {
    input = avg + MAX_STEP;
    diff = input - avg;
  }

  // 2. ถ้า input เป็น 0 รีเซตทันที
  if (input == 0) {
    avg = 0;
  } else {
    int rise;

    // --- ส่วนที่แก้ไข: เพิ่มความหน่วงช่วง 0-10 ---
    if (avg < 15) {
      // ช่วง 0-10 ให้หน่วงมากเป็นพิเศษ (ใช้ตัวหารสูงๆ เช่น 15 หรือ 20)
      // ยิ่งค่ามาก ยิ่งขึ้นช้า
      rise = RISE_SPEED * 3;
    } else if (avg > 15 && avg < 60) {
      // ช่วงถัดมาให้เร็วขึ้นนิดนึง
      rise = RISE_SPEED * 2;
    } else {
      // ความเร็วปกติ
      rise = RISE_SPEED;
    }
    // ---------------------------------------

    if (diff > 0) {
      // ขึ้นแบบ Smooth
      // Note: ถ้าต้องการให้หน่วง "พิเศษ" จริงๆ อาจจะเอา max(count_av, ...) ออก
      // เพื่อให้มันขึ้นทีละน้อยกว่า count_av ได้ในช่วงแรก
      int step = diff / rise;
      avg += max(count_av, step);
    } else if (diff < 0) {
      // ลดทันที
      avg = input;
    }
  }

  return (int)avg;
}

void AverMode(int A, int B, int C, int D) {
  flast_TC = C;
  flast_TD = D;
  // 1. คำนวณค่า Smooth เก็บลง Av1 - Av4
  if (A >= 0) rcCommand1 = updateSmooth(A, rcSmoothStateA);
  if (B >= 0) rcCommand2 = updateSmooth(B, rcSmoothStateB);
  if (C >= 0) rcCommand3 = updateSmooth(C, rcSmoothStateC);
  if (D >= 0) rcCommand4 = updateSmooth(D, rcSmoothStateD);
}
