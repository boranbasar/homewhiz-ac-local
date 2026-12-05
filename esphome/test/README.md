# Host test with a simulated AC

Runs the component on your PC (ESPHome `host` platform, Linux/macOS) against a fake indoor unit on a
pseudo-terminal that answers like the real AC (heartbeat, handshake, ACKs, state reports, a simulated
IR-remote change after 25 s).

```
cp -r ../components .
sudo python3 acsim.py /tmp/acsim.log 60 &      # creates /dev/ttyACTEST (needs write access to /dev)
esphome run hosttest.yaml &
pip install aioesphomeapi && python3 drive.py   # sends cool 24, fan low, swing, boost on/off, dry, off
cat /tmp/acsim.log
```
