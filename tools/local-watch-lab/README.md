# Local Watch Lab (Apostle UI)

Self-contained **simulator + flasher** for the Waveshare ESP32-C5 Touch LCD **1.69** Apostle UI.

## Run

From the repo root (after a watch build exists):

```powershell
python tools/local-watch-lab/serve.py --sync-from build-ws169 --com COM46
```

Opens `http://127.0.0.1:8765/` with:

1. **Simulator** — Apostle 240×280 screens (tap lanes, hold for Settings)
2. **Flasher** — writes `firmware/bootloader.bin`, `partition-table.bin`, `app.bin` via host `esptool`

Re-sync bins after rebuilding:

```powershell
python tools/local-watch-lab/serve.py --sync-from build-ws169 --no-browser
```

## Layout

| Path | Role |
|---|---|
| `index.html` | Apostle sim + flash UI |
| `serve.py` | Static server + `/api/flash` |
| `assets/*-240x280.png` | Screen art |
| `firmware/*.bin` | Images to flash |

## Notes

- Partition table in current Apostle watch builds uses a **3 MiB** `scout` app slot.
- If the watch stays in download mode after flash: release **BOOT**, tap **RST**.
