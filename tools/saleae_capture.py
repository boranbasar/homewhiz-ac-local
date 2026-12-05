"""Capture AC <-> Wi-Fi module UART with Saleae Logic 8 via Logic 2 automation API.
ch0 = green wire (module -> AC), ch1 = white wire (AC -> module). 9600 8N1.
Usage: python capture.py [seconds] [outdir]
"""
import sys, os, datetime
from saleae import automation

secs = float(sys.argv[1]) if len(sys.argv) > 1 else 300
out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(
    os.path.dirname(os.path.abspath(__file__)),
    "captures", datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
out = os.path.abspath(out)
os.makedirs(out, exist_ok=True)

with automation.Manager.connect(port=10430) as m:
    devs = m.get_devices()
    print("devices:", [(d.device_id, d.device_type) for d in devs])
    dev = next(d for d in devs if not d.is_simulation)
    cfg = automation.LogicDeviceConfiguration(
        enabled_digital_channels=[0, 1],
        digital_sample_rate=2_000_000,  # original Logic 8: fixed threshold
    )
    cap_cfg = automation.CaptureConfiguration(
        capture_mode=automation.TimedCaptureMode(duration_seconds=secs))
    print(f"capturing {secs}s -> {out}", flush=True)
    with m.start_capture(device_id=dev.device_id, device_configuration=cfg,
                         capture_configuration=cap_cfg) as cap:
        cap.wait()
        ans = {}
        for ch, name in [(0, "MOD2AC"), (1, "AC2MOD")]:
            ans[name] = cap.add_analyzer("Async Serial", label=name, settings={
                "Input Channel": ch, "Bit Rate (Bits/s)": 9600,
                "Bits per Frame": "8 Bits per Transfer (Standard)",
                "Stop Bits": "1 Stop Bit (Standard)", "Parity Bit": "No Parity Bit (Standard)",
                "Significant Bit": "Least Significant Bit Sent First (Standard)",
                "Signal inversion": "Non Inverted (Standard)", "Mode": "Normal"})
        cap.export_data_table(filepath=os.path.join(out, "decoded.csv"),
                              analyzers=[automation.DataTableExportConfiguration(
                                  a, automation.RadixType.HEXADECIMAL) for a in ans.values()])
        cap.export_raw_data_csv(directory=out, digital_channels=[0, 1])
        cap.save_capture(filepath=os.path.join(out, "capture.sal"))
    print("done", out)
