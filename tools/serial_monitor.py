import argparse
import sys
import time

try:
    import serial
except ImportError:
    print("[LOI] Thieu thu vien pyserial! Dang cai dat...", flush=True)
    import subprocess
    subprocess.check_call([sys.executable, "-m", "pip", "install", "pyserial"])
    import serial


def main():
    parser = argparse.ArgumentParser(description="ESP32-C3 Serial Monitor")
    parser.add_argument("-p", "--port", required=True, help="COM port (e.g. COM10)")
    parser.add_argument("-b", "--baud", type=int, default=115200, help="Baud rate")
    parser.add_argument("-t", "--seconds", type=float, default=0, help="Stop after N seconds (0 = infinite)")
    args = parser.parse_args()

    if hasattr(sys.stdout, "reconfigure"):
        try:
            sys.stdout.reconfigure(encoding="utf-8", errors="replace")
        except Exception:
            pass

    print(f"[MONITOR] Dang ket noi {args.port} @ {args.baud} baud (Bam Ctrl+C de thoat)...", flush=True)
    start_time = time.time()
    ser = None

    try:
        while True:
            if args.seconds > 0 and (time.time() - start_time) >= args.seconds:
                break

            if ser is None:
                try:
                    ser = serial.Serial(
                        port=args.port,
                        baudrate=args.baud,
                        timeout=0.2,
                        dsrdtr=False,
                        rtscts=False,
                    )
                    ser.dtr = False
                    ser.rts = False
                    print(f"[MONITOR] Da ket noi thanh cong toi {args.port}!\n", flush=True)
                except serial.SerialException as e:
                    print(f"[CHO] Khong mo duoc {args.port}: {e}. Thu lai sau 1s...", flush=True)
                    time.sleep(1.0)
                    continue

            try:
                data = ser.read(ser.in_waiting or 1)
                if data:
                    text = data.decode("utf-8", errors="replace")
                    sys.stdout.write(text)
                    sys.stdout.flush()
            except (serial.SerialException, OSError):
                print("\n[MONITOR] Mat ket noi USB (ESP32 dang reset?). Dang tu dong ket noi lai...", flush=True)
                try:
                    ser.close()
                except Exception:
                    pass
                ser = None
                time.sleep(0.8)
    except KeyboardInterrupt:
        print("\n[MONITOR] Da dung Serial Monitor.", flush=True)
    finally:
        if ser is not None:
            try:
                ser.close()
            except Exception:
                pass


if __name__ == "__main__":
    main()
