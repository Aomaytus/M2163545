import serial
import serial.tools.list_ports
import matplotlib.pyplot as plt
import matplotlib.animation as animation
from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg
import threading
import time
from datetime import datetime
import tkinter as tk
from tkinter import ttk, messagebox
import numpy as np

# ================= Configuration =================
BAUD_RATE = 115200
HISTORY_LEN = 200
CSV_FILENAME = f"telemetry_{datetime.now().strftime('%Y%m%d_%H%M%S')}.csv"

# ================= Global Variables =================
ser = None
is_running = True
telemetry_active = False
is_recording = False
csv_file = None

# Filter settings
SMA_WINDOW = 10
adc_offset = 0.0
adc_sensitivity = 0.1  # A per ADC step (example: 10 ADC = 1A)

data = {
    'time': [],
    'amp1': [],
    'amp2': [],
    'vcc': [],
    'temp1': [],
    'temp2': []
}

all_time_peaks = {
    'amp1_max': -9999, 'amp1_min': 9999,
    'amp2_max': -9999, 'amp2_min': 9999,
    'vcc_max': -9999, 'vcc_min': 9999,
    'temp1_max': -9999, 'temp1_min': 9999,
    'temp2_max': -9999, 'temp2_min': 9999
}

def reset_peaks():
    global all_time_peaks
    all_time_peaks = {
        'amp1_max': -9999, 'amp1_min': 9999,
        'amp2_max': -9999, 'amp2_min': 9999,
        'vcc_max': -9999, 'vcc_min': 9999,
        'temp1_max': -9999, 'temp1_min': 9999,
        'temp2_max': -9999, 'temp2_min': 9999
    }

raw_buffers = {'amp1': [], 'amp2': []}
raw_lines_queue = []

# ================= Serial Thread =================
def serial_reader():
    global is_running, data, adc_offset, adc_sensitivity, is_recording, csv_file
    
    while is_running:
        if ser and ser.in_waiting:
            try:
                line = ser.readline().decode('utf-8', errors='ignore').strip()
                    
                if line:
                    raw_lines_queue.append(line)
                    if len(raw_lines_queue) > 50:
                        raw_lines_queue.pop(0)

                if line.startswith('T,'):
                    parts = line.split(',')
                    if len(parts) >= 4:
                        t_ms = time.time()
                        
                        # Read raw ADC
                        raw1 = int(parts[1])
                        raw2 = int(parts[2])
                        vcc = float(parts[3])
                        temp1 = int(parts[4]) if len(parts) > 4 else 0
                        temp2 = int(parts[5]) if len(parts) > 5 else 0
                        
                        # Update SMA Buffers
                        raw_buffers['amp1'].append(raw1)
                        raw_buffers['amp2'].append(raw2)
                        if len(raw_buffers['amp1']) > SMA_WINDOW:
                            raw_buffers['amp1'].pop(0)
                            raw_buffers['amp2'].pop(0)
                            
                        # Calculate SMA
                        sma1 = sum(raw_buffers['amp1']) / len(raw_buffers['amp1'])
                        sma2 = sum(raw_buffers['amp2']) / len(raw_buffers['amp2'])
                        
                        # Convert to Amperes
                        amp1_a = (sma1 - adc_offset) * adc_sensitivity
                        amp2_a = (sma2 - adc_offset) * adc_sensitivity
                        
                        # Prevent negative floating noise if near 0
                        if abs(amp1_a) < 0.5: amp1_a = 0
                        if abs(amp2_a) < 0.5: amp2_a = 0
                        
                        data['time'].append(t_ms)
                        data['amp1'].append(amp1_a)
                        data['amp2'].append(amp2_a)
                        data['vcc'].append(vcc)
                        data['temp1'].append(temp1)
                        data['temp2'].append(temp2)
                        
                        # Update all-time peaks
                        global all_time_peaks
                        if amp1_a > all_time_peaks['amp1_max']: all_time_peaks['amp1_max'] = amp1_a
                        if amp1_a < all_time_peaks['amp1_min']: all_time_peaks['amp1_min'] = amp1_a
                        if amp2_a > all_time_peaks['amp2_max']: all_time_peaks['amp2_max'] = amp2_a
                        if amp2_a < all_time_peaks['amp2_min']: all_time_peaks['amp2_min'] = amp2_a
                        if vcc > all_time_peaks['vcc_max']: all_time_peaks['vcc_max'] = vcc
                        if vcc < all_time_peaks['vcc_min']: all_time_peaks['vcc_min'] = vcc
                        if temp1 > 0:
                            if temp1 > all_time_peaks['temp1_max']: all_time_peaks['temp1_max'] = temp1
                            if temp1 < all_time_peaks['temp1_min']: all_time_peaks['temp1_min'] = temp1
                        if temp2 > 0:
                            if temp2 > all_time_peaks['temp2_max']: all_time_peaks['temp2_max'] = temp2
                            if temp2 < all_time_peaks['temp2_min']: all_time_peaks['temp2_min'] = temp2
                        
                        if len(data['time']) > HISTORY_LEN:
                            for key in data: data[key].pop(0)
                                
                        if is_recording and csv_file:
                            csv_file.write(f"{datetime.now().strftime('%H:%M:%S.%f')},{amp1_a:.2f},{amp2_a:.2f},{vcc},{raw1},{raw2},{temp1},{temp2}\n")
                            csv_file.flush()
            except Exception as e:
                pass
        else:
            time.sleep(0.001)

def send_command(cmd):
    if ser:
        print(f"📡 Sending: {cmd}")
        ser.write((cmd + '\n').encode('utf-8'))

# ================= Main GUI Class =================
class SuperXTesterApp:
    def __init__(self, root):
        self.root = root
        self.root.title("SuperX Hardware-in-the-Loop Tester 🚀")
        self.root.state('zoomed') # ขยายเต็มจออัตโนมัติตามขนาดจอของผู้ใช้
        self.root.configure(bg="#1e1e2e")
        
        # Style
        style = ttk.Style()
        style.theme_use('clam')
        style.configure("TFrame", background="#1e1e2e")
        style.configure("TLabel", background="#1e1e2e", foreground="#cdd6f4", font=("Segoe UI", 10, "bold"))
        style.configure("Header.TLabel", background="#1e1e2e", foreground="#f9e2af", font=("Segoe UI", 12, "bold"))
        style.configure("TButton", background="#89b4fa", foreground="#11111b", font=("Segoe UI", 10, "bold"), borderwidth=0, padding=5)
        style.map("TButton", background=[("active", "#b4befe")])
        style.configure("Danger.TButton", background="#f38ba8", foreground="#11111b")
        style.map("Danger.TButton", background=[("active", "#eba0ac")])
        style.configure("Success.TButton", background="#a6e3a1", foreground="#11111b")
        style.map("Success.TButton", background=[("active", "#94e2d5")])
        style.configure("TLabelframe", background="#1e1e2e", foreground="#cdd6f4", borderwidth=1)
        style.configure("TLabelframe.Label", background="#1e1e2e", foreground="#cdd6f4", font=("Segoe UI", 10, "bold"))

        # --- Top Connection & Calibration Frame ---
        top_frame = ttk.Frame(root)
        top_frame.pack(fill=tk.X, pady=10, padx=20)
        
        # Connect
        conn_frame = ttk.Frame(top_frame)
        conn_frame.pack(side=tk.LEFT)
        ttk.Label(conn_frame, text="COM Port:").pack(side=tk.LEFT, padx=5)
        self.combo_port = ttk.Combobox(conn_frame, width=20, state="readonly")
        self.combo_port.pack(side=tk.LEFT, padx=5)
        self.refresh_ports()
        ttk.Button(conn_frame, text="🔄", command=self.refresh_ports, width=3).pack(side=tk.LEFT, padx=5)
        self.btn_connect = ttk.Button(conn_frame, text="🔌 Connect", command=self.connect_serial, style="Success.TButton")
        self.btn_connect.pack(side=tk.LEFT, padx=5)
        
        # Calibration
        calib_frame = ttk.Frame(top_frame)
        calib_frame.pack(side=tk.LEFT, padx=20)
        ttk.Label(calib_frame, text="Zero Offset:").pack(side=tk.LEFT)
        self.var_offset = tk.DoubleVar(value=adc_offset)
        ttk.Entry(calib_frame, textvariable=self.var_offset, width=6).pack(side=tk.LEFT, padx=5)
        ttk.Label(calib_frame, text="Sensitivity (A/ADC):").pack(side=tk.LEFT)
        self.var_sens = tk.DoubleVar(value=adc_sensitivity)
        ttk.Entry(calib_frame, textvariable=self.var_sens, width=6).pack(side=tk.LEFT, padx=5)
        ttk.Button(calib_frame, text="Set Calib", command=self.update_calibration).pack(side=tk.LEFT, padx=5)
        
        self.btn_telemetry = ttk.Button(top_frame, text="▶️ Start Telemetry", command=self.toggle_telemetry, state=tk.DISABLED)
        self.btn_telemetry.pack(side=tk.RIGHT, padx=5)

        # --- Graph Settings Frame ---
        settings_frame = ttk.Frame(root)
        settings_frame.pack(fill=tk.X, pady=0, padx=20)
        
        ttk.Label(settings_frame, text="Amps Y-Min:").pack(side=tk.LEFT)
        self.var_amp_min = tk.DoubleVar(value=-5)
        ttk.Entry(settings_frame, textvariable=self.var_amp_min, width=5).pack(side=tk.LEFT, padx=5)
        
        ttk.Label(settings_frame, text="Amps Y-Max:").pack(side=tk.LEFT)
        self.var_amp_max = tk.DoubleVar(value=50)
        ttk.Entry(settings_frame, textvariable=self.var_amp_max, width=5).pack(side=tk.LEFT, padx=5)
        
        ttk.Label(settings_frame, text="  |  Volts Y-Min:").pack(side=tk.LEFT)
        self.var_volt_min = tk.DoubleVar(value=0)
        ttk.Entry(settings_frame, textvariable=self.var_volt_min, width=5).pack(side=tk.LEFT, padx=5)
        
        ttk.Label(settings_frame, text="Volts Y-Max:").pack(side=tk.LEFT)
        self.var_volt_max = tk.DoubleVar(value=30)
        ttk.Entry(settings_frame, textvariable=self.var_volt_max, width=5).pack(side=tk.LEFT, padx=5)

        ttk.Label(settings_frame, text="  |  Temp Y-Top (Hot):").pack(side=tk.LEFT)
        self.var_temp_top = tk.DoubleVar(value=0)
        ttk.Entry(settings_frame, textvariable=self.var_temp_top, width=5).pack(side=tk.LEFT, padx=5)
        
        ttk.Label(settings_frame, text="Temp Y-Bot (Cold):").pack(side=tk.LEFT)
        self.var_temp_bot = tk.DoubleVar(value=1023)
        ttk.Entry(settings_frame, textvariable=self.var_temp_bot, width=5).pack(side=tk.LEFT, padx=5)

        # --- Middle Area: Graphs & Stats ---
        middle_frame = tk.Frame(root, bg="#11111b")
        middle_frame.pack(fill=tk.BOTH, expand=True, padx=20, pady=5)
        
        # --- Peak Frame (Left) ---
        peak_frame = tk.Frame(middle_frame, bg="#1e1e2e", width=120)
        peak_frame.pack(side=tk.LEFT, fill=tk.Y, padx=(0, 10))
        
        ttk.Button(peak_frame, text="🔄 Reset Peaks", command=reset_peaks).pack(pady=(10, 10), padx=5)
        
        ttk.Label(peak_frame, text="⚡ PEAK AMPS", foreground="#f9e2af", font=("Segoe UI", 11, "bold")).pack(pady=(0, 2))
        self.lbl_peak_amp1 = ttk.Label(peak_frame, text="M1:\nMax: --\nMin: --", font=("Consolas", 10), foreground="#f9e2af")
        self.lbl_peak_amp1.pack(anchor=tk.W, padx=5, pady=2)
        self.lbl_peak_amp2 = ttk.Label(peak_frame, text="M2:\nMax: --\nMin: --", font=("Consolas", 10), foreground="#fab387")
        self.lbl_peak_amp2.pack(anchor=tk.W, padx=5, pady=2)
        
        ttk.Label(peak_frame, text="🔋 PEAK VOLTS", foreground="#a6e3a1", font=("Segoe UI", 11, "bold")).pack(pady=(20, 2))
        self.lbl_peak_vcc = ttk.Label(peak_frame, text="VCC:\nMax: --\nMin: --", font=("Consolas", 10), foreground="#a6e3a1")
        self.lbl_peak_vcc.pack(anchor=tk.W, padx=5, pady=2)
        
        ttk.Label(peak_frame, text="🌡️ PEAK TEMP", foreground="#f38ba8", font=("Segoe UI", 11, "bold")).pack(pady=(20, 2))
        self.lbl_peak_temp1 = ttk.Label(peak_frame, text="T1:\nMax: --\nMin: --", font=("Consolas", 10), foreground="#f38ba8")
        self.lbl_peak_temp1.pack(anchor=tk.W, padx=5, pady=2)
        self.lbl_peak_temp2 = ttk.Label(peak_frame, text="T2:\nMax: --\nMin: --", font=("Consolas", 10), foreground="#cba6f7")
        self.lbl_peak_temp2.pack(anchor=tk.W, padx=5, pady=2)
        
        # --- Matplotlib Graph Frame (Center) ---
        graph_frame = tk.Frame(middle_frame, bg="#11111b")
        graph_frame.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        
        # --- Stats Frame ---
        stats_frame = tk.Frame(middle_frame, bg="#1e1e2e", width=120)
        stats_frame.pack(side=tk.RIGHT, fill=tk.Y, padx=(10, 0))
        
        # Amps Stats
        ttk.Label(stats_frame, text="⚡ AMPS", foreground="#f9e2af", font=("Segoe UI", 11, "bold")).pack(pady=(10, 2))
        self.lbl_stat_amp1 = ttk.Label(stats_frame, text="M1:\nMax: 0.0\nMin: 0.0\nAvg: 0.0", font=("Consolas", 10), foreground="#f9e2af")
        self.lbl_stat_amp1.pack(anchor=tk.W, padx=5, pady=2)
        self.lbl_stat_amp2 = ttk.Label(stats_frame, text="M2:\nMax: 0.0\nMin: 0.0\nAvg: 0.0", font=("Consolas", 10), foreground="#fab387")
        self.lbl_stat_amp2.pack(anchor=tk.W, padx=5, pady=2)
        
        # Volts Stats
        ttk.Label(stats_frame, text="🔋 VOLTS", foreground="#a6e3a1", font=("Segoe UI", 11, "bold")).pack(pady=(20, 2))
        self.lbl_stat_vcc = ttk.Label(stats_frame, text="VCC:\nMax: 0.0\nMin: 0.0\nAvg: 0.0", font=("Consolas", 10), foreground="#a6e3a1")
        self.lbl_stat_vcc.pack(anchor=tk.W, padx=5, pady=2)
        
        # Temp Stats
        ttk.Label(stats_frame, text="🌡️ TEMP", foreground="#f38ba8", font=("Segoe UI", 11, "bold")).pack(pady=(20, 2))
        self.lbl_stat_temp1 = ttk.Label(stats_frame, text="T1:\nMax: 0\nMin: 0\nAvg: 0", font=("Consolas", 10), foreground="#f38ba8")
        self.lbl_stat_temp1.pack(anchor=tk.W, padx=5, pady=2)
        self.lbl_stat_temp2 = ttk.Label(stats_frame, text="T2:\nMax: 0\nMin: 0\nAvg: 0", font=("Consolas", 10), foreground="#cba6f7")
        self.lbl_stat_temp2.pack(anchor=tk.W, padx=5, pady=2)
        
        plt.style.use('dark_background')
        # ตั้งค่ากราฟตั้งต้นให้เล็กหน่อย (figsize 8x4) เพื่อให้ระบบจัดการ Layout (expand=True) ของ Tkinter ยืดขยายกราฟให้พอดีกับจอเอง
        self.fig, (self.ax1, self.ax2, self.ax3) = plt.subplots(3, 1, figsize=(8, 4))
        self.fig.subplots_adjust(hspace=0.4) # ปรับให้ห่างกันหน่อย
        self.fig.patch.set_facecolor('#1e1e2e')
        self.ax1.set_facecolor('#11111b')
        self.ax2.set_facecolor('#11111b')
        self.ax3.set_facecolor('#11111b')
        
        self.ax1.set_title("Motor Current (Amperes)", color="#cdd6f4")
        self.line_amp1, = self.ax1.plot([], [], label='M1 Current (A)', color='#f9e2af', linewidth=2)
        self.line_amp2, = self.ax1.plot([], [], label='M2 Current (A)', color='#fab387', linewidth=2)
        self.ax1.legend(loc='upper right', facecolor='#181825', edgecolor='none')
        self.ax1.set_ylim(-5, 50) # Auto scaled later
        self.ax1.grid(color='#313244', linestyle='--', alpha=0.5)
        self.ax1.set_ylabel("Amps (A)")
        
        self.ax2.set_title("Battery Voltage (VCC)", color="#cdd6f4")
        self.line_vcc, = self.ax2.plot([], [], label='VCC (V)', color='#a6e3a1', linewidth=2)
        self.ax2.legend(loc='upper right', facecolor='#181825', edgecolor='none')
        self.ax2.set_ylim(0, 30)
        self.ax2.grid(color='#313244', linestyle='--', alpha=0.5)
        self.ax2.set_ylabel("Volts (V)")
        
        self.ax3.set_title("Temperature Sensors (Raw)", color="#cdd6f4")
        self.line_temp1, = self.ax3.plot([], [], label='Temp 1', color='#f38ba8', linewidth=2)
        self.line_temp2, = self.ax3.plot([], [], label='Temp 2', color='#cba6f7', linewidth=2)
        self.ax3.legend(loc='upper right', facecolor='#181825', edgecolor='none')
        self.ax3.set_ylim(0, 1023)
        self.ax3.grid(color='#313244', linestyle='--', alpha=0.5)
        self.ax3.set_ylabel("ADC")
        
        self.canvas = FigureCanvasTkAgg(self.fig, master=graph_frame)
        self.canvas.get_tk_widget().pack(fill=tk.BOTH, expand=True)
        
        # --- Control Panel ---
        ctrl_frame = ttk.Frame(root)
        ctrl_frame.pack(fill=tk.X, pady=10, padx=20)
        
        # Motor 1 Controls
        m1_frame = ttk.LabelFrame(ctrl_frame, text=" Motor 1 (Left) ")
        m1_frame.pack(side=tk.LEFT, fill=tk.BOTH, expand=True, padx=5)
        
        self.m1_val = tk.IntVar(value=0)
        self.lbl_m1 = ttk.Label(m1_frame, text="PWM: 0", style="Header.TLabel")
        self.lbl_m1.pack(pady=5)
        
        self.lbl_m1_temp = ttk.Label(m1_frame, text="Temp 1: --", foreground="#fab387", font=("Segoe UI", 10))
        self.lbl_m1_temp.pack(pady=0)
        
        # Custom Scale
        self.scale_m1 = tk.Scale(m1_frame, from_=-255, to=255, orient=tk.HORIZONTAL, variable=self.m1_val, 
                                 command=self.on_m1_change, bg="#1e1e2e", fg="#cdd6f4", highlightthickness=0,
                                 troughcolor="#313244", activebackground="#89b4fa")
        self.scale_m1.pack(fill=tk.X, padx=20, pady=5)
        self.scale_m1.bind("<ButtonRelease-1>", self.send_m1_command)
        
        ttk.Button(m1_frame, text="🛑 STOP M1", command=lambda: [self.m1_val.set(0), self.send_m1_command(None)], style="Danger.TButton").pack(pady=5)

        # Motor 2 Controls
        m2_frame = ttk.LabelFrame(ctrl_frame, text=" Motor 2 (Right) ")
        m2_frame.pack(side=tk.LEFT, fill=tk.BOTH, expand=True, padx=5)
        
        self.m2_val = tk.IntVar(value=0)
        self.lbl_m2 = ttk.Label(m2_frame, text="PWM: 0", style="Header.TLabel")
        self.lbl_m2.pack(pady=5)
        
        self.lbl_m2_temp = ttk.Label(m2_frame, text="Temp 2: --", foreground="#fab387", font=("Segoe UI", 10))
        self.lbl_m2_temp.pack(pady=0)
        
        self.scale_m2 = tk.Scale(m2_frame, from_=-255, to=255, orient=tk.HORIZONTAL, variable=self.m2_val, 
                                 command=self.on_m2_change, bg="#1e1e2e", fg="#cdd6f4", highlightthickness=0,
                                 troughcolor="#313244", activebackground="#89b4fa")
        self.scale_m2.pack(fill=tk.X, padx=20, pady=5)
        self.scale_m2.bind("<ButtonRelease-1>", self.send_m2_command)
        
        ttk.Button(m2_frame, text="🛑 STOP M2", command=lambda: [self.m2_val.set(0), self.send_m2_command(None)], style="Danger.TButton").pack(pady=5)
        
        # Master Stop
        master_stop_frame = ttk.Frame(ctrl_frame)
        master_stop_frame.pack(side=tk.RIGHT, fill=tk.Y, padx=10)
        
        self.btn_record = ttk.Button(master_stop_frame, text="⏺️ Start Recording CSV", command=self.toggle_recording, style="Success.TButton")
        self.btn_record.pack(fill=tk.X, pady=(0, 5), ipadx=5, ipady=5)
        
        ttk.Button(master_stop_frame, text="🚨 ALL STOP 🚨", command=self.master_stop, style="Danger.TButton").pack(expand=True, fill=tk.BOTH, ipadx=10, ipady=10)

        # Automated Tests
        test_frame = ttk.Frame(root)
        test_frame.pack(fill=tk.X, pady=5, padx=20)
        ttk.Button(test_frame, text="⚡ Test: Startup Spike (M1 0->100%)", command=self.test_startup).pack(side=tk.LEFT, padx=5)
        ttk.Button(test_frame, text="💥 Test: ABS Braking (M1 100% -> -100%)", command=self.test_abs).pack(side=tk.LEFT, padx=5)

        # --- Raw Serial Terminal ---
        terminal_frame = ttk.LabelFrame(root, text=" Raw Serial Output ")
        terminal_frame.pack(fill=tk.BOTH, expand=True, padx=20, pady=5)
        
        self.txt_terminal = tk.Text(terminal_frame, height=5, bg="#11111b", fg="#a6e3a1", font=("Consolas", 9), borderwidth=0)
        self.txt_terminal.pack(fill=tk.BOTH, expand=True, padx=5, pady=5)

        # Handle Resize Debounce
        self.is_resizing = False
        self.resize_timer_id = None
        self.root.bind("<Configure>", self.on_resize)

        # Start Custom Animation Loop (Fixes resize freeze)
        self.update_gui()
        
        # Start Thread
        self.t = threading.Thread(target=serial_reader, daemon=True)
        self.t.start()

    def on_resize(self, event):
        self.is_resizing = True
        if self.resize_timer_id is not None:
            self.root.after_cancel(self.resize_timer_id)
        self.resize_timer_id = self.root.after(300, self.end_resize)

    def end_resize(self):
        self.is_resizing = False

    def update_gui(self):
        if not is_running:
            return
        
        # 🛡️ ถ้าย่อขยายจออยู่ ให้หยุดวาดกราฟชั่วคราว
        if getattr(self, 'is_resizing', False):
            self.root.after(200, self.update_gui)
            return
        
        # 🛡️ ลองอัปเดต ถ้าจอโดนย่อ/ขยายอยู่ จะจับ Error ไว้
        try:
            self.animate_graph(0)
            self.canvas.draw_idle()
        except Exception:
            pass
            
        self.root.after(200, self.update_gui) # วาดที่ 5 FPS ก็ลื่นพอแล้ว ลดภาระเครื่อง

    def update_calibration(self):
        global adc_offset, adc_sensitivity
        try:
            adc_offset = float(self.var_offset.get())
            adc_sensitivity = float(self.var_sens.get())
            messagebox.showinfo("Calibrated", f"Offset: {adc_offset}\nSensitivity: {adc_sensitivity} A/ADC")
        except ValueError:
            messagebox.showerror("Error", "Invalid calibration values")

    def on_m1_change(self, val):
        self.lbl_m1.config(text=f"PWM: {val}")
        
    def on_m2_change(self, val):
        self.lbl_m2.config(text=f"PWM: {val}")

    def send_m1_command(self, event):
        val = self.m1_val.get()
        send_command(f"M1:{val}")

    def send_m2_command(self, event):
        val = self.m2_val.get()
        send_command(f"M2:{val}")
        
    def master_stop(self):
        self.m1_val.set(0)
        self.m2_val.set(0)
        self.on_m1_change(0)
        self.on_m2_change(0)
        send_command("STOP")

    def refresh_ports(self):
        ports = serial.tools.list_ports.comports()
        self.combo_port['values'] = [f"{p.device} - {p.description}" for p in ports]
        if ports:
            self.combo_port.current(0)
            
    def connect_serial(self):
        global ser
        
        # If already connected, disconnect it
        if ser is not None:
            try:
                global telemetry_active
                if telemetry_active:
                    self.toggle_telemetry()
                
                ser.close()
                ser = None
                self.btn_connect.config(text="🔌 Connect", style="Success.TButton", state=tk.NORMAL)
                self.combo_port.config(state="readonly")
                self.btn_telemetry.config(state=tk.DISABLED)
                messagebox.showinfo("Disconnected", "Disconnected from serial port.")
            except Exception as e:
                messagebox.showerror("Disconnect Error", str(e))
            return

        selection = self.combo_port.get()
        if not selection:
            messagebox.showerror("Error", "Please select a COM port first!")
            return
            
        port = selection.split(' ')[0]
        try:
            ser = serial.Serial(port, BAUD_RATE, timeout=0.1)
            self.btn_connect.config(text="❌ Disconnect", style="Danger.TButton", state=tk.NORMAL)
            self.combo_port.config(state=tk.DISABLED)
            self.btn_telemetry.config(state=tk.NORMAL)
            messagebox.showinfo("Success", f"Connected to {port}\nArduino is rebooting...")
        except Exception as e:
            messagebox.showerror("Connection Error", str(e))

    def toggle_telemetry(self):
        global telemetry_active
        telemetry_active = not telemetry_active
        if telemetry_active:
            send_command("START_TELEMETRY")
            self.btn_telemetry.config(text="⏸️ Stop Telemetry", style="Danger.TButton")
        else:
            send_command("STOP_TELEMETRY")
            self.btn_telemetry.config(text="▶️ Start Telemetry", style="TButton")
            
    def toggle_recording(self):
        global is_recording, csv_file
        is_recording = not is_recording
        if is_recording:
            filename = f"telemetry_{datetime.now().strftime('%Y%m%d_%H%M%S')}.csv"
            csv_file = open(filename, 'w')
            csv_file.write("Time,Amp1_A,Amp2_A,VCC,Raw1,Raw2,Temp1,Temp2\n")
            self.btn_record.config(text="⏹️ Stop Recording CSV", style="Danger.TButton")
            messagebox.showinfo("Recording Started", f"Now saving real-time data to:\n{filename}")
        else:
            if csv_file:
                csv_file.close()
                csv_file = None
            self.btn_record.config(text="⏺️ Start Recording CSV", style="Success.TButton")
            messagebox.showinfo("Recording Stopped", "CSV file saved successfully!")

    def test_startup(self):
        send_command("M1:255")
        self.root.after(500, lambda: send_command("STOP"))
        
    def test_abs(self):
        send_command("M1:255")
        self.root.after(2000, lambda: send_command("M1:-255"))
        self.root.after(4000, lambda: send_command("STOP"))

    def animate_graph(self, i):
        try:
            global raw_lines_queue
            
            # Update Terminal
            if raw_lines_queue:
                # Make a copy to avoid thread race condition
                queue_copy = list(raw_lines_queue)
                raw_lines_queue.clear()
                
                lines_to_print = "\n".join(queue_copy) + "\n"
                self.txt_terminal.insert(tk.END, lines_to_print)
                self.txt_terminal.see(tk.END)
                
                num_lines = int(float(self.txt_terminal.index('end-1c').split('.')[0]))
                if num_lines > 50:
                    self.txt_terminal.delete("1.0", f"{num_lines - 50 + 1}.0")

            if len(data['time']) > 0:
                x = list(range(len(data['time'])))
                
                self.line_amp1.set_data(x, data['amp1'])
                self.line_amp2.set_data(x, data['amp2'])
                self.ax1.set_xlim(0, HISTORY_LEN)
                
                # Use user-defined Y limits for Amps
                try:
                    self.ax1.set_ylim(self.var_amp_min.get(), self.var_amp_max.get())
                except:
                    pass # Fallback if user deletes text
                
                self.line_vcc.set_data(x, data['vcc'])
                self.ax2.set_xlim(0, HISTORY_LEN)
                
                # Use user-defined Y limits for Volts
                try:
                    self.ax2.set_ylim(self.var_volt_min.get(), self.var_volt_max.get())
                except:
                    pass
                
                
                if len(data['temp1']) > 0:
                    self.lbl_m1_temp.config(text=f"Temp 1: {data['temp1'][-1]}")
                    self.lbl_m2_temp.config(text=f"Temp 2: {data['temp2'][-1]}")
                    
                    self.line_temp1.set_data(x, data['temp1'])
                    self.line_temp2.set_data(x, data['temp2'])
                    self.ax3.set_xlim(0, HISTORY_LEN)
                    
                    try:
                        self.ax3.set_ylim(self.var_temp_bot.get(), self.var_temp_top.get())
                    except:
                        pass
                        
                # Update Stats Side Panel
                if len(data['amp1']) > 0:
                    a1 = data['amp1']
                    self.lbl_stat_amp1.config(text=f"M1:\nMax: {max(a1):.1f}\nMin: {min(a1):.1f}\nAvg: {sum(a1)/len(a1):.1f}")
                    a2 = data['amp2']
                    self.lbl_stat_amp2.config(text=f"M2:\nMax: {max(a2):.1f}\nMin: {min(a2):.1f}\nAvg: {sum(a2)/len(a2):.1f}")
                    v = data['vcc']
                    self.lbl_stat_vcc.config(text=f"VCC:\nMax: {max(v):.1f}\nMin: {min(v):.1f}\nAvg: {sum(v)/len(v):.1f}")
                    
                    t1 = data['temp1']
                    if t1: self.lbl_stat_temp1.config(text=f"T1:\nMax: {max(t1)}\nMin: {min(t1)}\nAvg: {sum(t1)/len(t1):.0f}")
                    t2 = data['temp2']
                    if t2: self.lbl_stat_temp2.config(text=f"T2:\nMax: {max(t2)}\nMin: {min(t2)}\nAvg: {sum(t2)/len(t2):.0f}")
                    
                    # Update All-Time Peaks Display
                    if all_time_peaks['amp1_max'] != -9999:
                        self.lbl_peak_amp1.config(text=f"M1:\nMax: {all_time_peaks['amp1_max']:.1f}\nMin: {all_time_peaks['amp1_min']:.1f}")
                        self.lbl_peak_amp2.config(text=f"M2:\nMax: {all_time_peaks['amp2_max']:.1f}\nMin: {all_time_peaks['amp2_min']:.1f}")
                        self.lbl_peak_vcc.config(text=f"VCC:\nMax: {all_time_peaks['vcc_max']:.1f}\nMin: {all_time_peaks['vcc_min']:.1f}")
                        
                        if all_time_peaks['temp1_max'] != -9999:
                            self.lbl_peak_temp1.config(text=f"T1:\nMax: {all_time_peaks['temp1_max']}\nMin: {all_time_peaks['temp1_min']}")
                        if all_time_peaks['temp2_max'] != -9999:
                            self.lbl_peak_temp2.config(text=f"T2:\nMax: {all_time_peaks['temp2_max']}\nMin: {all_time_peaks['temp2_min']}")
                            
            return self.line_amp1, self.line_amp2, self.line_vcc, self.line_temp1, self.line_temp2
            
        except Exception as e:
            print(f"⚠️ UI Update Error (Ignored): {e}")
            return self.line_amp1, self.line_amp2, self.line_vcc, self.line_temp1, self.line_temp2

if __name__ == "__main__":
    root = tk.Tk()
    app = SuperXTesterApp(root)
    
    def on_closing():
        global is_running, ser
        is_running = False
        if ser: ser.close()
        root.destroy()
        
    root.protocol("WM_DELETE_WINDOW", on_closing)
    root.mainloop()
