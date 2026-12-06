# 7. Local control of a stock module (no flashing)

You do not have to flash the module to get local control. The **stock** HomeWhiz air conditioner Wi-Fi module
runs a small JSON server on your local network. It is plain TCP, with no TLS and no password, and it speaks
the same messages the HomeWhiz cloud uses. With it you can read and change the AC from your LAN while the
module keeps its original firmware.

Tested on a stock module (homewhiz-ac firmware v0.0.18 / v0.0.21) in an Arcelik 9000 BTU indoor unit. A
setpoint change sent over the LAN socket was applied by the AC and showed up in the HomeWhiz app.

## Finding it

```
nmap -p 1903,1905,1906 <module-ip>
```

On the AC module, ports **1905** and **1906** are open. Port **1906** pushes state to any client that connects.
The firmware names the service `HOMEWHIZ_TCP_SERVER`.

Washing machine and dryer HomeWhiz modules that were tested do **not** open any TCP port, even with remote
control enabled on the appliance. They are cloud or Bluetooth only.

## Messages

Every message is one JSON object. There is no delimiter or newline between messages. A client must split
back-to-back objects and handle one object arriving in two TCP segments (`json.JSONDecoder.raw_decode` in a
loop works).

| Direction | Message | Meaning |
|---|---|---|
| device -> client | `{"type":"statereported","wfa":[...]}` | Full state, pushed in bursts (gaps up to ~30 s) and after each change |
| client -> device | `{"type":"fread"}` | Force a `statereported` now |
| client -> device | `{"type":"write","prm":"[<index>,<value>]"}` | Write one value. `prm` is a **string** that holds a JSON array |
| client -> device | `{"type":"bwrite",...}` | Bulk write (several index/value pairs) |
| client -> device | `{"type":"ping"}` | Answered with `{"type":"pong"}` |
| device -> client | `{"rsp":"err","type":"invalidcommand"}` | Unknown or malformed command |

`connect`, `newport` and `proxtoken` also exist in the firmware. They belong to the cloud proxy / token path,
and on port 1906 `connect` makes the module close the socket. You do not need them.

## Index spaces

The `write` index is the appliance **config index**. The pushed `wfa` array starts at config index 26
(`wfaStartOffset`), so:

```
wfa position = config index - 26
```

For example, the target temperature is config index 35, which is `wfa[9]`.

## Air conditioner map

All values are integers. "x 0.5" means the raw value is twice the real value.

| Function | Config index (write) | Values |
|---|---|---|
| Power | write **44**, read 43 | 10 on, 20 off |
| Mode | 34 | 0 cool, 1 dry, 2 fan, 4 heat, 6 auto |
| Target temperature | 35 | x 0.5, 16-30 °C (25 °C = 50) |
| Fan | 36 | 2-6, 8 = natural ("chaos swing") |
| Jet / turbo | 37 | 0 off, 1 on |
| Vertical vane | 38 | 0 off, 6..1 = positions 1-6, 100 auto |
| Soft air | 46 | 0 off, 1 up, 6 down |
| Room temperature (read) | 40 | x 0.5 °C |
| Instant consumption (read) | 45 | |
| Sleep timer hour / minute | 48 / 49 | hour 0-7 |
| Auto-on hour / minute | 50 / 51 | |
| Auto-off hour / minute | 52 / 53 | |

Dry and fan modes ignore the target temperature and jet. Auto ignores jet.

This map comes from the per-model HomeWhiz appliance configuration, which the HomeWhiz app downloads from
Arcelik's cloud. It was identical on five units of the same AC model. Other models can use other indices:
check with the tool below before writing.

## Try it

[`tools/hw_local.py`](../tools/hw_local.py) (Python 3, standard library only):

```
python tools/hw_local.py <module-ip>                 # watch state, decoded
python tools/hw_local.py <module-ip> --write 35 50   # set 25 °C
python tools/hw_local.py <module-ip> --write 44 20   # power off
```

## Home Assistant

A local Wi-Fi option for the [HomeWhiz integration](https://github.com/home-assistant-HomeWhiz/home-assistant-HomeWhiz)
reuses its existing per-model controls and only swaps the cloud transport for this socket.

## Notes

- Give the module a fixed IP (DHCP reservation).
- The module keeps talking to the HomeWhiz cloud as well, so the app keeps working.
- Anyone on your LAN can control the AC through this port. Put IoT devices on their own network if that
  matters to you.
