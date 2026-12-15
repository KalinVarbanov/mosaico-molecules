# main: device composition root

Initializes NVS, starts Recovery, starts the device adapters (`app_device`),
loads the UI bundle, prepares the display, starts GSP and screen mirroring and
creates the `app_molecules` controller, in that order. It contains no input
handling, animation or drawing and exports no headers.

Private dependencies: `app_display`, `app_molecules`, `app_device`, Iris,
Recovery, bundle loading, screen mirroring, NVS and logging. Central dependency
pins/overrides live in `idf_component.yml`.

Bundle, display or controller initialization failure logs and returns, so
Recovery stays reachable. `MOL_BENCHMARK` (0 by default) logs frames per second
and render times every 2 s.
