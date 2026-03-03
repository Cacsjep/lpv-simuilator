# LPV Simulator

An ACAP application that simulates AXIS License Plate Verifier (ALPV) events for testing purposes.

## Features

- **Manual Event Sending**: Send ALPV.Update or ALPV.Lost events with custom plate, direction, and vehicle data
- **Auto Mode**: Automatically generate random plate events at configurable intervals
- **Web UI**: User-friendly interface accessible via the camera's reverse proxy
- **Full ALPV Event Support**: Emits events matching the real ALPV topic structure

## Event Topics

The simulator emits events on these topics (same as real AXIS LPV):

- `tnsaxis:CameraApplicationPlatform/ALPV.Update` - Vehicle detected/tracked
- `tnsaxis:CameraApplicationPlatform/ALPV.Lost` - Vehicle left view

## Event Data Fields

| Field | Type | Description |
|-------|------|-------------|
| text | string | License plate number |
| lpConfidence | double | Detection confidence (0.0-1.0) |
| carMoveDirection | string | "in", "out", or "unknown" |
| vehicleColor | string | Vehicle color (BLACK, WHITE, etc.) |
| vehicleType | string | CAR, TRUCK, MOTORCYCLE, VAN |
| roiID | int | Region of Interest ID |
| carID | int | Unique vehicle identifier |
| carState | string | "tracked" or "lost" |

## Building

### Prerequisites

- Docker installed
- Internet access to pull ACAP SDK image

### Build for aarch64 (default)

```bash
./build.sh
# or
./build.sh aarch64
```

### Build for armv7hf

```bash
./build.sh armv7hf
```

### Using Docker Compose

```bash
# Build for aarch64
docker-compose up lpv-simulator-aarch64

# Build for armv7hf
docker-compose up lpv-simulator-armv7hf
```

The built `.eap` file will be in the `./build/` directory.

## Installation

1. Build the application
2. Upload the `.eap` file to your AXIS camera via:
   - Web interface: Apps → Add app
   - VAPIX API
3. Start the application

## Usage

### Accessing the Web UI

After installation, access the UI at:

```
https://<camera-ip>/local/lpvsim/
```

(Requires admin authentication)

### Manual Event Sending

1. Enter a license plate number
2. Select direction: In, Out, or Unknown
3. Select event type: ALPV.Update or ALPV.Lost
4. Optionally set confidence, vehicle color, and type
5. Click "Send Event"

### Auto Mode

1. Click "Start Auto Mode"
2. Events will be sent every 5 seconds (configurable)
3. Random plates from the sample list are used
4. Random direction and event type per event
5. Click "Stop Auto Mode" to stop

### API Endpoints

**Send Event**
```
GET /local/lpvsim/api/send?plate=ABC123&direction=in&event_type=update&confidence=0.95
```

**Auto Mode Control**
```
GET /local/lpvsim/api/auto?enabled=true&interval=5000
```

**Get Status**
```
GET /local/lpvsim/api/status
```

## Sample Plates

The following plates are used in auto mode:

- ABC123, XYZ789, TEST001, DEMO456, CAR2024
- AXIS888, PARK100, VIP0001, GUEST99, STAFF42

## Integration with Parking Management

This simulator is designed to test the Parking Management feature:

1. Install LPV Simulator on the same camera
2. Configure a parking zone with a camera pointing to this device
3. Use the simulator to generate entry/exit events
4. Verify events are received and processed correctly

## Troubleshooting

### Events not appearing

- Check the application log: `journalctl -u lpv_simulator`
- Verify the event declaration succeeded (check syslog)
- Ensure your subscriber is listening to the correct topics

### Web UI not accessible

- Verify the application is running
- Check reverse proxy configuration in manifest.json
- Try accessing `http://localhost:8090` directly from camera shell

## License

MIT License
