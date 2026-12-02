# 🎯 Minimalist Guide - Voyant 25m WebSocket API

## 📡 WebSocket Connection

### Configuration
- **URL** : `ws://<voyant_ip>:80/ws`
- **Port** : 80 (HTTP WebSocket)
- **Endpoint** : `/ws`

---

## 🌐 AP vs STA Modes (important!)

The beacon operates in **2 different WiFi modes**:

### 🎛️ **AP Mode (Access Point)** - Autonomous Access Point
- The beacon **creates its own WiFi network**
- Default SSID: `Voyant_25m_XXXXXX` (XXXXXX = MAC address)
- **Fixed IP**: `192.168.4.1`
- **WebSocket URL**: `ws://192.168.4.1:80/ws`
- ✅ **Used for**: Initial configuration, direct control without infrastructure
- 📱 **To connect**: Find the SSID in available WiFi networks, no password

### 🌐 **STA Mode (Station)** - WiFi Client
- The beacon **connects to an existing WiFi network**
- **Dynamic IP** assigned by the router (e.g. `192.168.1.50`)
- The IP may change on each reboot
- **How to find the IP**:
  - Router web interface (DHCP clients)
  - Beacon discovery page (`http://<ip>/Portail.html`)
  - Network scan: `nmap -sn 192.168.1.0/24` (Linux/Mac)
  - Or check beacon logs
- **WebSocket URL**: `ws://192.168.1.50:80/ws` (example, adapt the IP)
- ✅ **Used for**: Existing network integration, centralization

### 📍 Knowing which mode you're in
The beacon displays its mode and IP on:
- Home page: `http://<ip>/` (accessible once connected)
- Serial console (debug)
- Beacon configuration interface

**Tip**: In AP mode, the IP is always `192.168.4.1` (stable). In STA mode, note the IP at startup.

---

## 🔍 Auto-Discovery (recommended for STA mode)

### UDP Broadcast Discovery
The beacon automatically broadcasts its presence every 5-10 seconds on UDP port 5000.

**How to listen**:
```json
{
  "type": "discover",
  "name": "Voyant_25m_ABCDEF",
  "ip": "192.168.1.50",
  "port": 80,
  "version": "1.0",
  "mac": "AA:BB:CC:DD:EE:FF",
  "hardware": "Voyant25m_v1",
  "status": "available"
}
```

### mDNS/DNS-SD Discovery
The beacon registers itself via mDNS (Multicast DNS) for automatic discovery:
- **Hostname**: `Voyant_25m_XXXXXX.local` (XXXXXX = MAC address)
- **Service**: `_http._tcp.local`
- **Port**: 80

**Available TXT Records** (metadata):
| Record | Value | Example |
|--------|-------|---------|
| `version` | Firmware version | `1.0.0` |
| `hardware` | Hardware type | `EspLed25m` |
| `mac` | MAC address | `AA:BB:CC:DD:EE:FF` |
| `name` | Device name | `Voyant_25m_ABCDEF` |
| `status` | Availability status | `available` or `not_available` |
| `server` | Connected centralizer IP | `192.168.1.100` (if linked) |

**Example queries**:
```bash
avahi-browse _http._tcp -v          # Show all HTTP services with metadata
dns-sd -L "Voyant_25m_ABCDEF" _http._tcp local   # Get specific service details
```

### Quick Discovery Checklist
1. ✅ Check UDP port 5000 for broadcast packets
2. ✅ Use mDNS browser to find `Voyant_*.local`
3. ✅ Fall back to manual IP entry if needed

---

## 💡 Control LEDs (minimal)

### Simple command: `set_led`
```json
{"type":"set_led", "red": <0-255>, "green": <0-255>}
```

**Examples**:
- Turn red on max: `{"type":"set_led", "red": 255, "green": 0}`
- Turn green on max: `{"type":"set_led", "red": 0, "green": 255}`
- Turn both on: `{"type":"set_led", "red": 255, "green": 255}`
- Turn off: `{"type":"set_led", "red": 0, "green": 0}`
- 50% red: `{"type":"set_led", "red": 127}`

---

## 🔧 Connection Examples

### Quick Start
```
ws://192.168.4.1/ws    (AP mode - fixed IP)
ws://192.168.1.50/ws   (STA mode - example, adapt IP)
```

Send: `{"type":"set_led", "red": 255, "green": 0}`

---

## 📊 LED PWM Values

| Value | Intensity |
|-------|-----------|
| 0 | Off |
| 127 | 50% |
| 255 | 100% (max) |

---

## ⚠️ Important Points

- **AP Mode**: IP always `192.168.4.1`, find SSID `Voyant_25m_XXXXXX` in WiFi networks
- **STA Mode**: Dynamic IP, find it via router, mDNS (`Voyant_*.local`), or UDP broadcast (port 5000)
- **Auto-Discovery**: UDP broadcast every 5-10s, or query `_http._tcp.local` with mDNS browser
- **Port**: 80 (standard HTTP)
- **No authentication**: Direct connection on local network
- **JSON format**: Strict (no comments, double quotes)
- **Timeout**: Heartbeat every 2s, keep connection active

---

## 🔴🟢 Quick Commands

- 🔴 Red: `{"type":"set_led", "red": 255, "green": 0}`
- 🟢 Green: `{"type":"set_led", "red": 0, "green": 255}`
- 🟡 Both: `{"type":"set_led", "red": 255, "green": 100}`
- ⚫ Off: `{"type":"set_led", "red": 0, "green": 0}`
