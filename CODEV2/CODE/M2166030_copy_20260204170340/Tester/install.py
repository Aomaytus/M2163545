import subprocess
import sys

def install_dependencies():
    print("========================================")
    print(f"กำลังติดตั้งไลบรารีสำหรับ Python ที่คุณกำลังใช้งานอยู่:\n{sys.executable}")
    print("========================================")
    
    packages = ["pyserial", "matplotlib", "pandas", "numpy"]
    
    try:
        subprocess.check_call([sys.executable, "-m", "pip", "install"] + packages)
        print("\n✅ ติดตั้งไลบรารีเสร็จสมบูรณ์!")
        print("🎉 ตอนนี้คุณสามารถกลับไปที่ไฟล์ tester_gui.py แล้วกดปุ่ม Run (▶️) ได้เลยครับ")
    except Exception as e:
        print(f"\n❌ เกิดข้อผิดพลาด: {e}")

if __name__ == '__main__':
    install_dependencies()
