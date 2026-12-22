#pragma once

// Called by each worker of a pass that tries many builds in the background (the Config tab's): it keeps to one core and
// runs at low priority, so the build being edited is worked out first (2026-12-22).
void beginPassThread();
