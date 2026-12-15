# app_device

Device adapter for Molecules. `app_device_start()` (once, from `app_main`)
loads settings and fills `app_molecules_hooks_t`:

- `now_ms`: `esp_timer`.
- `poll_back`: AI button single click (button task increments a counter under
  a spinlock; the UI task consumes it).
- `tick`: 12 ms vibration pulse from a low-priority motor task (dropped when busy).
- `read_tilt`: BMI270 accelerometer at 50 Hz in its own task, low-pass
  filtered; x = atan2(-ax, √(ay²+az²)), y = -atan2(ay, az), in units of 30°.
  Axes as mounted (verified by the Attitude app): x right, y up, z out of the screen.
- `save_settings`: NVS namespace `molecules`, key `settings` (versioned blob).

Missing motor, button or IMU only log a warning and leave the hook unset.
